#include "rf_dongle.h"
#include "dongle_config.h"
#include <string.h>

#if ((defined(DONGLE_RF_ENABLE) && (DONGLE_RF_ENABLE != 0)) || \
     (defined(BOARD_RF_ENABLE) && (BOARD_RF_ENABLE != 0))) && defined(BOARD_HAS_BLE_HAL_RTC) && !defined(HOST_TEST)
#define RF_DONGLE_HW_ACTIVE 1
#else
#define RF_DONGLE_HW_ACTIVE 0
#endif

/* WCH wchrf.h DMA gereksinimi: 4-bayt hizali descriptor + >= 264 B RX tamponu */
#define RF_DONGLE_DMA_TX_NUM        4u
#define RF_DONGLE_DMA_RX_NUM        8u
#define RF_DONGLE_DMA_BUF_SIZE      264u
#define RF_DONGLE_RX_QUEUE_CAP      8u

#define RF_DONGLE_ACCESS_ADDR       0x71764129u
#define RF_DONGLE_CRC_INIT          0x555555u
#define RF_DONGLE_CONN_TIMEOUT_MS   100u

typedef struct {
    uint8_t data[RF_LINK_CTRL_MAX_FRAME];
    uint8_t len;
    uint8_t dev_id;
    bool    is_ctrl;
    uint32_t received_ms;
} rf_dongle_rx_item_t;

static rf_link_rx_t            s_rx;
static rf_link_tx_t            s_ctrl_tx; /* Yalnizca kontrol TX kuyrugu icin */
static rf_link_keymap_t        s_keymap;
static rf_pairing_t            s_pair;
static rf_dongle_radio_stats_t s_stats;
static rf_link_ctrl_rx_cb_t    s_ctrl_rx_cb  = NULL;
static void                   *s_ctrl_rx_ctx = NULL;
static bool                    s_initialized = false;

static uint8_t s_prev_kbd[PROTO_HID_KEYBOARD_SIZE];
static uint8_t s_prev_con[PROTO_HID_CONSUMER_SIZE];
static uint8_t s_prev_gp[PROTO_HID_GAMEPAD_SIZE];
static bool    s_hid_primed = false;

#if RF_DONGLE_HW_ACTIVE

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wstrict-prototypes"
#include "CH58x_common.h"
#include "HAL.h"
#include "wchrf.h"
#include "dongle_boot.h"
#pragma GCC diagnostic pop

/* Baska bir modul tanimlamadiysa BLE/RF yigin bellegi */
__attribute__((weak, aligned(4))) uint32_t MEM_BUF[BLE_MEMHEAP_SIZE / 4];

/* 4-bayt hizali WCH RF DMA tanimlayicilari ve tamponlari (>= 264 B) */
__attribute__((aligned(4))) static RF_DMADESCTypeDef s_tx_desc[RF_DONGLE_DMA_TX_NUM];
__attribute__((aligned(4))) static RF_DMADESCTypeDef s_rx_desc[RF_DONGLE_DMA_RX_NUM];
__attribute__((aligned(4))) static uint8_t s_tx_buf[RF_DONGLE_DMA_TX_NUM][RF_DONGLE_DMA_BUF_SIZE];
__attribute__((aligned(4))) static uint8_t s_rx_buf[RF_DONGLE_DMA_RX_NUM][RF_DONGLE_DMA_BUF_SIZE];

static volatile uint8_t s_tx_idx = 0u;
static volatile uint8_t s_rx_idx = 0u;

/* wchrf.h geregi global kalmasi gereken eslestirme/baglanti listeleri */
static uint32_t s_bound_freqs[3] = { 2402000u, 2426000u, 2480000u };
static rfHostBoundFre_t s_bound_freq_list = { 3u, s_bound_freqs };
static rfRoleList_t  s_role_list[1];
static rfRoleSpeed_t s_role_speed = { 1u, s_role_list };

/* Tek bir istek yolda oldugu icin kayip ACK, ayni ID ile yeniden uretilir. */
static uint8_t s_reply[PROTO_CONTROL_HEADER_SIZE + 1u];
static size_t s_reply_len;

/* ISR -> ana dongu kuyruklari */
static volatile bool    s_bound_evt_pending = false;
static volatile uint8_t s_bound_evt_status;
static volatile uint8_t s_bound_evt_dev_id  = RF_PAIR_DEV_ID_INVALID;
static uint8_t          s_bound_evt_peer[RF_PAIR_ADDR_LEN];

static rf_dongle_rx_item_t s_rx_q[RF_DONGLE_RX_QUEUE_CAP];
static volatile uint8_t    s_rx_q_head = 0u;
static volatile uint8_t    s_rx_q_tail = 0u;

static void init_dma_rings(void)
{
    unsigned i;

    memset(s_tx_desc, 0, sizeof(s_tx_desc));
    memset(s_rx_desc, 0, sizeof(s_rx_desc));
    memset(s_tx_buf, 0, sizeof(s_tx_buf));
    memset(s_rx_buf, 0, sizeof(s_rx_buf));

    for (i = 0u; i < RF_DONGLE_DMA_TX_NUM; i++) {
        s_tx_desc[i].Status       = 0u;
        s_tx_desc[i].BufferSize   = RF_DONGLE_DMA_BUF_SIZE;
        s_tx_desc[i].BufferAddr   = (uint32_t)(uintptr_t)s_tx_buf[i];
        s_tx_desc[i].NextDescAddr = (uint32_t)(uintptr_t)&s_tx_desc[(i + 1u) % RF_DONGLE_DMA_TX_NUM];
    }

    for (i = 0u; i < RF_DONGLE_DMA_RX_NUM; i++) {
        s_rx_desc[i].Status       = STA_DMA_ENABLE;
        s_rx_desc[i].BufferSize   = RF_DONGLE_DMA_BUF_SIZE;
        s_rx_desc[i].BufferAddr   = (uint32_t)(uintptr_t)s_rx_buf[i];
        s_rx_desc[i].NextDescAddr = (uint32_t)(uintptr_t)&s_rx_desc[(i + 1u) % RF_DONGLE_DMA_RX_NUM];
    }

    s_tx_idx = 0u;
    s_rx_idx = 0u;
}

__HIGH_CODE
static void rf_dongle_process_cb(rfRole_States_t status, uint8_t id)
{

    if ((status & RF_STATE_RX) != 0u) {
        unsigned guard = RF_DONGLE_DMA_RX_NUM;
        s_stats.last_rssi = RFIP_ReadRssi();

        while (guard-- > 0u) {
            volatile RF_DMADESCTypeDef *d = &s_rx_desc[s_rx_idx];
            if ((d->Status & STA_DMA_ENABLE) != 0u) {
                break;
            }
            {
                const uint8_t *buf = (const uint8_t *)(uintptr_t)d->BufferAddr;
                const uint8_t *payload;
                uint8_t plen;
                bool is_ctrl;
                if (rf_link_dma_unpack(buf, d->Status & STA_LEN_MASK, &payload, &plen, &is_ctrl)) {
                    uint8_t next_tail = (uint8_t)((s_rx_q_tail + 1u) % RF_DONGLE_RX_QUEUE_CAP);
                    if (next_tail != s_rx_q_head) {
                        s_rx_q[s_rx_q_tail].dev_id = id;
                        memcpy(s_rx_q[s_rx_q_tail].data, payload, plen);
                        s_rx_q[s_rx_q_tail].len     = plen;
                        s_rx_q[s_rx_q_tail].is_ctrl = is_ctrl;
                        s_rx_q[s_rx_q_tail].received_ms = dongle_time_ms();
                        __asm__ volatile ("" ::: "memory");
                        s_rx_q_tail = next_tail;
                    } else {
                        s_stats.rx_queue_drops++;
                    }
                }
                s_stats.rx_irq_packets++;
            }
            __asm__ volatile ("" ::: "memory");
            d->Status = STA_DMA_ENABLE;
            s_rx_idx = (uint8_t)((s_rx_idx + 1u) % RF_DONGLE_DMA_RX_NUM);
        }
    }

    if ((status & RF_STATE_RX_CRCERR) != 0u) {
        s_stats.rx_crc_errors++;
    }
    if ((status & RF_STATE_RBU) != 0u) {
        s_stats.rx_rbu_events++;
    }
    if ((status & RF_STATE_TIMEOUT) != 0u) {
        s_stats.rx_timeouts++;
    }
}

__HIGH_CODE
static void rf_dongle_bound_cb(staBound_t *sta)
{
    if (!sta) {
        return;
    }

    if (sta->status == BOUND_STA_INVALIDPARM) {
        return;
    }
    s_bound_evt_status = sta->status;
    if (sta->status == BOUND_STA_SUCCESS) {
        s_bound_evt_dev_id = sta->devId;
        memcpy(s_bound_evt_peer, sta->PeerInfo, RF_PAIR_ADDR_LEN);
    } else {
        s_bound_evt_dev_id = RF_PAIR_DEV_ID_INVALID;
    }
    s_bound_evt_pending = true;
}

static bool rf_dongle_hw_submit_tx(const uint8_t *payload, size_t len)
{
    volatile RF_DMADESCTypeDef *d;
    uint8_t *buf;
    size_t total;

    if (!payload || len == 0u || (PKT_HEAD_LEN + len) > RF_DONGLE_DMA_BUF_SIZE) {
        return false;
    }

    d = &s_tx_desc[s_tx_idx];
    if ((d->Status & STA_DMA_ENABLE) != 0u) {
        s_stats.tx_dma_busy_drops++;
        return false;
    }

    buf = (uint8_t *)(uintptr_t)d->BufferAddr;
    total = rf_link_dma_pack(buf, RF_DONGLE_DMA_BUF_SIZE, s_pair.bond.dev_id,
                             true, payload, len);
    if (!total) {
        return false;
    }
    __asm__ volatile ("" ::: "memory");
    d->Status = STA_DMA_ENABLE | (uint32_t)total;
    s_tx_idx  = (uint8_t)((s_tx_idx + 1u) % RF_DONGLE_DMA_TX_NUM);
    s_stats.tx_dma_submitted++;
    return true;
}

static bool rf_dongle_hw_start_8k(bool pairing_mode)
{
    rfBoundHost_t host;

    memset(s_role_list, 0, sizeof(s_role_list));
    if (!pairing_mode && rf_pairing_has_bond(&s_pair)) {
        s_role_list[0].deviceId = s_pair.bond.dev_id;
        memcpy(s_role_list[0].peerInfo, s_pair.bond.peer_addr, RF_PAIR_ADDR_LEN);
    } else {
        s_role_list[0].deviceId = RF_ROLE_BOUND_ID; /* 7 = eslestirme */
        s_role_list[0].rssi     = 0;                /* sinirsiz */
        s_role_list[0].devType  = 0u;
    }
    s_role_speed.number = 1u;
    s_role_speed.pList  = s_role_list;

    memset(&host, 0, sizeof(host));
    host.hop        = RF_HOP_BLECS2_MODE;
    host.periTime   = 8u; /* wchrf.h: Fixed value 8 */
    host.timeout    = RF_DONGLE_CONN_TIMEOUT_MS;
    host.rfBoundCB  = rf_dongle_bound_cb;
    host.ChannelMap = (s_pair.bond.channel_map != 0u)
                          ? s_pair.bond.channel_map
                          : RF_PAIR_DEFAULT_CH_MAP;
    memcpy(host.OwnInfo, s_pair.bond.own_addr, RF_PAIR_ADDR_LEN);

    if (s_stats.radio_active && RFBound_Stop() != SUCCESS) {
        return false;
    }
    s_stats.radio_active = false;
    s_bound_evt_pending = false;
    s_reply_len = 0u;
    s_rx_q_head = s_rx_q_tail;
    init_dma_rings();

    if (RFBound_SetSpeedType(&s_role_speed) != SUCCESS || RFBound_Start8kHost(&host) != SUCCESS) {
        return false;
    }

    s_stats.radio_active = true;
    return true;
}

#endif /* RF_DONGLE_HW_ACTIVE */

static bool handle_rx_frame(const uint8_t *data, size_t len, bool is_ctrl, uint32_t now_ms)
{
    if (!is_ctrl) {
        return rf_link_rx_feed_fast(&s_rx, data, len, now_ms);
    }

    {
        uint8_t rsp[PROTO_CONTROL_HEADER_SIZE + 1u];
        size_t rsp_len = 0u;
        bool is_ack = false;
        uint16_t tx_id = 0u;
        uint8_t status = RF_CTRL_STATUS_OK;

        if (rf_link_rx_feed_ctrl(&s_rx, data, len,
                                 s_ctrl_rx_cb, s_ctrl_rx_ctx,
                                 rsp, sizeof(rsp), &rsp_len,
                                 &is_ack, &tx_id, &status)) {
            if (is_ack) {
                (void)rf_link_tx_ctrl_on_ack(&s_ctrl_tx, tx_id, status);
            } else if (rsp_len > 0u) {
#if RF_DONGLE_HW_ACTIVE
                memcpy(s_reply, rsp, rsp_len);
                s_reply_len = rsp_len;
#endif
            }
            return true;
        }
    }
    return false;
}

bool rf_dongle_init(const rf_pair_bond_t *saved_bond, bool init_ble_stack)
{
    uint8_t own_addr[RF_PAIR_ADDR_LEN];

    if (s_initialized) {
        return false;
    }
    memset(&s_stats, 0, sizeof(s_stats));
    memset(own_addr, 0, sizeof(own_addr));
    memset(s_prev_kbd, 0, sizeof(s_prev_kbd));
    memset(s_prev_con, 0, sizeof(s_prev_con));
    memset(s_prev_gp, 0, sizeof(s_prev_gp));
    s_hid_primed = false;

    rf_link_rx_init(&s_rx, RF_LINK_DEFAULT_TIMEOUT_MS);
    rf_link_tx_init(&s_ctrl_tx);
    rf_link_keymap_init_default(&s_keymap);

#if RF_DONGLE_HW_ACTIVE
    GetMACAddress(own_addr);
    rf_pairing_init(&s_pair, RF_PAIR_ROLE_HOST, own_addr, saved_bond);

    if (init_ble_stack) {
#if defined(RF_8K) && (RF_8K != 0)
        /* Dongle CLK_OSC32K=1 (LSI): HAL_TimeInit LSI'yi acik tutup Lib_Calibration_LSI
         * calistirir; LSE kilidi kontrolu yapilmaz. */

        /* RF_8K=1: HAL/RTC.c SysTick->CNT'yi serbest 32-bit sayac olarak okur. CH58x_BLEInit()
         * SysTick'i __SysTick_Config(MAX) ile yeniden kurar; 1 ms CMP/CTLR geri yuklemesi
         * 8 kHz RF zamanlayicisini bozar -> serbest sayaci ve ms/us muhasebesini yeniden senkronla. */
        CH58x_BLEInit();
        dongle_boot_systick_resync();
#else
        uint32_t saved_cmp;
        uint32_t saved_ctlr;

        /* Dongle CLK_OSC32K=1 (LSI): HAL_TimeInit LSI'yi acik tutup Lib_Calibration_LSI
         * calistirir; LSE kilidi kontrolu yapilmaz. */

        saved_cmp  = SysTick->CMP;
        saved_ctlr = SysTick->CTLR;

        /* CH58x_BLEInit() __SysTick_Config(MAX) ile sys_boot'un 1 ms SysTick'ini bozar.
         * RF_8K=1'de HAL/RTC.c SysTick->CNT'yi serbest sayac (Clock1) olarak okur;
         * bu yuzden sayac calismaya devam etmeli, yalniz CMP/CTLR/kesme geri yuklenir. */
        CH58x_BLEInit();

        SysTick->CTLR = 0u;
        SysTick->CNTL = 0u;
        SysTick->SR   = 0u;
        SysTick->CMP  = saved_cmp;
        SysTick->CTLR = saved_ctlr;
        if ((saved_ctlr & SysTick_CTLR_STIE) != 0u) {
            PFIC_ClearPendingIRQ(SysTick_IRQn);
            PFIC_EnableIRQ(SysTick_IRQn);
        }
#endif

        HAL_Init();
#if defined(RF_8K) && (RF_8K != 0)
        dongle_boot_systick_resync();
#endif

        /* HAL_TimeInit LSI'yi kapatmis olabilir; IWDG icin tekrar ac. */
        LClk32K_Cfg(Clk32K_LSI, ENABLE);

        /* BLE_CALIBRATION_ENABLE (varsayilan TRUE) HAL_Init() ile HAL_REG_INIT_EVENT'i
         * 500 ms sonra baslatir ve her BLE_CALIBRATION_PERIOD (120 s) tekrarlar. MCU.c'de
         * BLE_RegInit() yalniz `#ifndef RF_8K` altindadir; RF_8K=1
         * (Makefile) tanimli oldugundan BLE_RegInit() HIC cagrilmaz (RF'yi kapatip
         * register'lari degistiren cagri atlanir). Yalniz Lib_Calibration_LSI() calisir (CLK_OSC32K=1), RF'ye dokunmaz.
         * Donanimda 120 s'lik baglanti kopmasi gozlemlenmedi/dogrulanmadi. */
    }

    init_dma_rings();
    s_bound_evt_pending = false;
    s_rx_q_head = 0u;
    s_rx_q_tail = 0u;

    {
        rfRoleConfig_t conf;
        rfRoleParam_t param;

        memset(&conf, 0, sizeof(conf));
        conf.TxPower     = LL_TX_POWEER_4_DBM;
        conf.pTx         = s_tx_desc;
        conf.pRx         = s_rx_desc;
        conf.rfProcessCB = rf_dongle_process_cb;
        conf.processMask = RF_STATE_RX | RF_STATE_RX_CRCERR | RF_STATE_TIMEOUT | RF_STATE_RBU;
        if (RFRole_FastInit(&conf) != SUCCESS) {
            return false;
        }

        memset(&param, 0, sizeof(param));
        param.accessAddress = RF_DONGLE_ACCESS_ADDR;
        param.crcInit       = RF_DONGLE_CRC_INIT;
        param.frequency     = s_bound_freqs[0];
        param.properties    = LLE_MODE_PHY_2M;
        param.rxMaxLen      = RF_MAX_DATA_LEN;
        param.sendInterval  = 1999u * 2u;
        param.sendTime      = 20u * 2u;
        param.mapCheckCount = 2u;
        if (RFRole_SetParam(&param) != SUCCESS ||
            RFBound_SetFrequencyList(&s_bound_freq_list) != SUCCESS) {
            (void)RFRole_Shut();
            return false;
        }
    }

    PFIC_EnableIRQ(BLEB_IRQn);
    PFIC_EnableIRQ(BLEL_IRQn);

    if (rf_pairing_has_bond(&s_pair) && !rf_dongle_hw_start_8k(false)) {
        (void)RFRole_Shut();
        return false;
    }
#else
    (void)init_ble_stack;
    own_addr[0] = 0x44u; /* 'D' */
    own_addr[1] = 0x4Eu; /* 'N' */
    own_addr[2] = 0x47u; /* 'G' */
    own_addr[5] = 0x01u;
    rf_pairing_init(&s_pair, RF_PAIR_ROLE_HOST, own_addr, saved_bond);
#endif

    s_initialized = true;
    return true;
}

void rf_dongle_deinit(void)
{
    if (!s_initialized) {
        return;
    }
#if RF_DONGLE_HW_ACTIVE
    (void)RFBound_Stop();
    (void)RFRole_Shut();
#endif
    rf_link_rx_reset_state(&s_rx);
    s_stats.radio_active = false;
    s_initialized = false;
    rf_link_tx_cancel_pending(&s_ctrl_tx);
}

bool rf_dongle_start_pairing(uint32_t now_ms, uint32_t timeout_ms)
{
    if (!s_initialized) {
        return false;
    }
    if (!rf_pairing_start(&s_pair, now_ms, timeout_ms)) {
        return false;
    }
    rf_link_tx_cancel_pending(&s_ctrl_tx);
    rf_link_rx_reset_state(&s_rx);
#if RF_DONGLE_HW_ACTIVE
    if (!rf_dongle_hw_start_8k(true)) {
        rf_pairing_stop(&s_pair);
        return false;
    }
#endif
    return true;
}

void rf_dongle_stop_pairing(void)
{
    if (!s_initialized) {
        return;
    }
    if (!rf_pairing_is_active_window(&s_pair)) {
        return;
    }
    rf_pairing_stop(&s_pair);
#if RF_DONGLE_HW_ACTIVE
    if (rf_pairing_has_bond(&s_pair)) {
        (void)rf_dongle_hw_start_8k(false);
    } else {
        (void)RFBound_Stop();
        s_stats.radio_active = false;
    }
#endif
}

void rf_dongle_clear_bond(void)
{
    if (!s_initialized) {
        return;
    }
    rf_pairing_clear_bond(&s_pair);
    rf_link_tx_cancel_pending(&s_ctrl_tx);
    rf_link_rx_init(&s_rx, RF_LINK_DEFAULT_TIMEOUT_MS);
#if RF_DONGLE_HW_ACTIVE
    (void)RFBound_Stop();
    s_stats.radio_active = false;
#endif
}

bool rf_dongle_inject_rx_frame(const uint8_t *data, size_t len, bool is_ctrl, uint32_t now_ms)
{
    if (!s_initialized || !data || len == 0u || len > RF_LINK_CTRL_MAX_FRAME) {
        return false;
    }
    return handle_rx_frame(data, len, is_ctrl, now_ms);
}

void rf_dongle_poll(uint32_t now_ms, rf_dongle_hid_out_t *out_hid)
{
    bool link_just_lost;
    int16_t enc_delta;

    if (!s_initialized) {
        if (out_hid) {
            memset(out_hid, 0, sizeof(*out_hid));
        }
        return;
    }

    /* Eslestirme penceresi zaman asimi */
    if (rf_pairing_step(&s_pair, now_ms)) {
#if RF_DONGLE_HW_ACTIVE
        if (rf_pairing_has_bond(&s_pair)) {
            (void)rf_dongle_hw_start_8k(false);
        } else {
            (void)RFBound_Stop();
            s_stats.radio_active = false;
        }
#endif
    }
#if RF_DONGLE_HW_ACTIVE
    bool downlink_due = false;
    TMOS_SystemProcess();

    /* ISR'dan gelen bag/kopma olayini isle */
    if (s_bound_evt_pending) {
        uint32_t irq_state;
        uint8_t event_status;
        uint8_t dev_id;
        uint8_t peer[RF_PAIR_ADDR_LEN];

        SYS_DisableAllIrq(&irq_state);
        event_status = s_bound_evt_status;
        dev_id = s_bound_evt_dev_id;
        memcpy(peer, s_bound_evt_peer, RF_PAIR_ADDR_LEN);
        s_bound_evt_pending = false;
        SYS_RecoverIrq(irq_state);

        bool ok = event_status == BOUND_STA_SUCCESS;
        bool new_peer = ok && memcmp(peer, s_pair.bond.peer_addr, sizeof(peer)) != 0;
        bool changed = rf_pairing_on_bound_event(&s_pair, ok, dev_id, peer,
                                                 s_pair.bond.channel_map, now_ms);
        if (changed && new_peer) {
            rf_link_rx_init(&s_rx, RF_LINK_DEFAULT_TIMEOUT_MS);
        }
        if (!ok && changed) {
            rf_link_tx_cancel_pending(&s_ctrl_tx);
            rf_link_rx_reset_state(&s_rx);
            if (rf_pairing_has_bond(&s_pair) && !rf_pairing_is_active_window(&s_pair)) {
                (void)rf_dongle_hw_start_8k(false);
            }
        }
    }

    /* ISR RX kuyrugunu tuket */
    if (s_pair.state != PAIR_BOUND) {
        s_rx_q_head = s_rx_q_tail;
        s_reply_len = 0u;
    }
    uint8_t tail = s_rx_q_tail;
    while (s_pair.state == PAIR_BOUND && s_rx_q_head != tail) {
        __asm__ volatile ("" ::: "memory");
        const rf_dongle_rx_item_t *item = &s_rx_q[s_rx_q_head];
        if (item->dev_id != s_pair.bond.dev_id) {
            s_stats.rx_queue_drops++;
        } else if (item->is_ctrl) {
            handle_rx_frame(item->data, item->len, true, item->received_ms);
        } else if (rf_link_rx_feed_fast(&s_rx, item->data, item->len, item->received_ms)) {
            downlink_due = (s_rx.last_seq % RF_LINK_CTRL_DEFAULT_PERIOD ==
                            RF_LINK_CTRL_DEFAULT_PERIOD / 2u - 1u);
        }
        __asm__ volatile ("" ::: "memory");
        s_rx_q_head = (uint8_t)((s_rx_q_head + 1u) % RF_DONGLE_RX_QUEUE_CAP);
    }

    /* Bekleyen kontrol TX cercevesi hazirsa gonder */
    if (downlink_due && s_reply_len) {
        if (rf_dongle_hw_submit_tx(s_reply, s_reply_len)) {
            s_reply_len = 0u;
        }
    } else if (downlink_due && rf_link_tx_ctrl_pending(&s_ctrl_tx) > 0u) {
        uint8_t ctrl_pkt[RF_LINK_CTRL_MAX_FRAME];
        size_t ctrl_len = 0u;
        if (rf_link_tx_ctrl_poll(&s_ctrl_tx, now_ms, ctrl_pkt, sizeof(ctrl_pkt), &ctrl_len)) {
            (void)rf_dongle_hw_submit_tx(ctrl_pkt, ctrl_len);
        }
    }
#endif

    /* Fail-safe kopma zaman asimi (100 ms -> all-zero) */
#if RF_DONGLE_HW_ACTIVE
    now_ms = dongle_time_ms(); /* RX kesmesi dongu basindaki saatten yeni olabilir. */
#endif
    link_just_lost = rf_link_rx_check_timeout(&s_rx, now_ms);
    if (link_just_lost) {
        rf_link_tx_cancel_pending(&s_ctrl_tx);
    }

    if (out_hid) {
        memset(out_hid, 0, sizeof(*out_hid));
        out_hid->link_lost_zero = link_just_lost;
        enc_delta = rf_link_rx_consume_encoder_delta(&s_rx);
        (void)rf_link_map_to_hid(&s_keymap, &s_rx, enc_delta,
                                 out_hid->kbd, out_hid->con, out_hid->gp);

        if (!s_hid_primed || link_just_lost ||
            memcmp(s_prev_kbd, out_hid->kbd, PROTO_HID_KEYBOARD_SIZE) != 0) {
            out_hid->kbd_changed = true;
            memcpy(s_prev_kbd, out_hid->kbd, PROTO_HID_KEYBOARD_SIZE);
        }
        if (!s_hid_primed || link_just_lost ||
            memcmp(s_prev_con, out_hid->con, PROTO_HID_CONSUMER_SIZE) != 0) {
            out_hid->con_changed = true;
            memcpy(s_prev_con, out_hid->con, PROTO_HID_CONSUMER_SIZE);
        }
        if (!s_hid_primed || link_just_lost ||
            memcmp(s_prev_gp, out_hid->gp, PROTO_HID_GAMEPAD_SIZE) != 0) {
            out_hid->gp_changed = true;
            memcpy(s_prev_gp, out_hid->gp, PROTO_HID_GAMEPAD_SIZE);
        }
        s_hid_primed = true;
    }
}

dongle_conn_state_t rf_dongle_get_conn_state(void)
{
    if (s_initialized && rf_pairing_is_active_window(&s_pair)) {
        return DONGLE_STATE_PAIRING;
    }
    if (s_initialized && s_rx.link_alive) {
        return DONGLE_STATE_CONNECTED;
    }
    return DONGLE_STATE_DISCONNECTED;
}

bool rf_dongle_send_set_layer(uint8_t layer)
{
    if (!s_initialized || layer >= HALL_LAYERS) {
        return false;
    }
    if (s_pair.state == PAIR_BOUND) {
        if (!rf_link_tx_ctrl_enqueue(&s_ctrl_tx, RF_CTRL_TYPE_ACTIVE_LAYER, &layer, 1u, NULL)) {
            return false;
        }
    }
    return rf_link_keymap_set_layer(&s_keymap, layer);
}

bool rf_dongle_set_local_layer(uint8_t layer)
{
    if (!s_initialized || layer >= HALL_LAYERS) {
        return false;
    }
    return rf_link_keymap_set_layer(&s_keymap, layer);
}

bool rf_dongle_send_ctrl(uint8_t type,
                         const uint8_t *data,
                         uint8_t data_len,
                         uint16_t *out_tx_id)
{
    return s_initialized && s_pair.state == PAIR_BOUND &&
           rf_link_tx_ctrl_enqueue(&s_ctrl_tx, type, data, data_len, out_tx_id);
}

bool rf_dongle_load_profile(const uint8_t profile[HALL_PROFILE_SIZE])
{
    return rf_link_keymap_load_hall_profile(&s_keymap, profile);
}

void rf_dongle_set_ctrl_done_cb(rf_link_ctrl_done_cb_t cb, void *ctx)
{
    s_ctrl_tx.ctrl_done_cb = cb;
    s_ctrl_tx.ctrl_done_ctx = ctx;
}

void rf_dongle_set_ctrl_rx_cb(rf_link_ctrl_rx_cb_t cb, void *ctx)
{
    s_ctrl_rx_cb  = cb;
    s_ctrl_rx_ctx = ctx;
}

const rf_link_rx_t *rf_dongle_get_rx(void)
{
    return &s_rx;
}

const rf_link_keymap_t *rf_dongle_get_keymap(void)
{
    return &s_keymap;
}

bool rf_dongle_get_bond(rf_pair_bond_t *out_bond)
{
    if (!out_bond || !rf_pairing_has_bond(&s_pair)) {
        return false;
    }
    *out_bond = s_pair.bond;
    return true;
}

bool rf_dongle_consume_bond_dirty(void)
{
    return rf_pairing_consume_bond_dirty(&s_pair);
}

void rf_dongle_get_stats(rf_dongle_radio_stats_t *out_stats)
{
    if (out_stats) {
        *out_stats = s_stats;
    }
}

bool rf_dongle_has_pending_events(void)
{
#if RF_DONGLE_HW_ACTIVE
    return (s_rx_q_head != s_rx_q_tail) || s_bound_evt_pending;
#else
    return false;
#endif
}
