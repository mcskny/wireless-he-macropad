#include "rf_kbd.h"
#include "board_config.h"
#include <string.h>

#if defined(BOARD_RF_ENABLE) && (BOARD_RF_ENABLE != 0) && defined(BOARD_HAS_BLE_HAL_RTC) && !defined(HOST_TEST)
#define RF_KBD_HW_ACTIVE 1
#else
#define RF_KBD_HW_ACTIVE 0
#endif

/* WCH wchrf.h DMA gereksinimi: 4-bayt hizali descriptor + >= 264 B RX tamponu */
#define RF_KBD_DMA_TX_NUM       4u
#define RF_KBD_DMA_RX_NUM       4u
#define RF_KBD_DMA_BUF_SIZE     264u
#define RF_KBD_RX_QUEUE_CAP     4u

/* Varsayilan PHY / erisim adresi (WCH RF_PHY ornegi ile uyumlu; donanimda dogrulanmadi) */
#define RF_KBD_ACCESS_ADDR      0x71764129u
#define RF_KBD_CRC_INIT         0x555555u
#define RF_KBD_DEV_TYPE_MACROPAD 0x01u
#define RF_KBD_CONN_TIMEOUT_MS  100u

typedef struct {
    uint8_t data[RF_LINK_CTRL_MAX_FRAME];
    uint8_t len;
    uint8_t dev_id;
} rf_kbd_rx_item_t;

static rf_link_tx_t         s_tx;
static rf_link_rx_t         s_ctrl_rx; /* Yalnizca kontrol RX dedup onbellegi icin */
static rf_pairing_t         s_pair;
static rf_kbd_radio_stats_t s_stats;
static rf_link_ctrl_rx_cb_t s_ctrl_rx_cb = NULL;
static void                *s_ctrl_rx_ctx = NULL;
static bool                 s_initialized = false;

#if RF_KBD_HW_ACTIVE

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wstrict-prototypes"
#include "CH58x_common.h"
#include "HAL.h"
#include "wchrf.h"
#include "sys_boot.h"
#pragma GCC diagnostic pop

/* Baska bir modul (orn. ble_hid.c veya main.c) tanimlamadiysa BLE/RF yigin belleği */
__attribute__((weak, aligned(4))) uint32_t MEM_BUF[BLE_MEMHEAP_SIZE / 4];

/* 4-bayt hizali WCH RF DMA tanimlayicilari ve tamponlari (>= 264 B) */
__attribute__((aligned(4))) static RF_DMADESCTypeDef s_tx_desc[RF_KBD_DMA_TX_NUM];
__attribute__((aligned(4))) static RF_DMADESCTypeDef s_rx_desc[RF_KBD_DMA_RX_NUM];
__attribute__((aligned(4))) static uint8_t s_tx_buf[RF_KBD_DMA_TX_NUM][RF_KBD_DMA_BUF_SIZE];
__attribute__((aligned(4))) static uint8_t s_rx_buf[RF_KBD_DMA_RX_NUM][RF_KBD_DMA_BUF_SIZE];

static volatile uint8_t s_tx_idx = 0u;
static volatile uint8_t s_rx_idx = 0u;

/* wchrf.h geregi global kalmasi gereken eslestirme frekans listesi (dogrulanmadi) */
static uint32_t s_bound_freqs[3] = { 2402000u, 2426000u, 2480000u };
static rfHostBoundFre_t s_bound_freq_list = { 3u, s_bound_freqs };

/* Tek bir istek yolda oldugu icin kayip ACK, ayni ID ile yeniden uretilir. */
static uint8_t s_reply[PROTO_CONTROL_HEADER_SIZE + 1u];
static size_t s_reply_len;

/* ISR -> ana dongu kuyruklari */
static volatile bool    s_bound_evt_pending = false;
static volatile uint8_t s_bound_evt_status;
static volatile uint8_t s_bound_evt_dev_id  = RF_PAIR_DEV_ID_INVALID;
static uint8_t          s_bound_evt_peer[RF_PAIR_ADDR_LEN];

static rf_kbd_rx_item_t s_rx_q[RF_KBD_RX_QUEUE_CAP];
static volatile uint8_t s_rx_q_head = 0u;
static volatile uint8_t s_rx_q_tail = 0u;

static void init_dma_rings(void)
{
    unsigned i;

    memset(s_tx_desc, 0, sizeof(s_tx_desc));
    memset(s_rx_desc, 0, sizeof(s_rx_desc));
    memset(s_tx_buf, 0, sizeof(s_tx_buf));
    memset(s_rx_buf, 0, sizeof(s_rx_buf));

    for (i = 0u; i < RF_KBD_DMA_TX_NUM; i++) {
        s_tx_desc[i].Status       = 0u;
        s_tx_desc[i].BufferSize   = RF_KBD_DMA_BUF_SIZE;
        s_tx_desc[i].BufferAddr   = (uint32_t)(uintptr_t)s_tx_buf[i];
        s_tx_desc[i].NextDescAddr = (uint32_t)(uintptr_t)&s_tx_desc[(i + 1u) % RF_KBD_DMA_TX_NUM];
    }

    for (i = 0u; i < RF_KBD_DMA_RX_NUM; i++) {
        s_rx_desc[i].Status       = STA_DMA_ENABLE;
        s_rx_desc[i].BufferSize   = RF_KBD_DMA_BUF_SIZE;
        s_rx_desc[i].BufferAddr   = (uint32_t)(uintptr_t)s_rx_buf[i];
        s_rx_desc[i].NextDescAddr = (uint32_t)(uintptr_t)&s_rx_desc[(i + 1u) % RF_KBD_DMA_RX_NUM];
    }

    s_tx_idx = 0u;
    s_rx_idx = 0u;
}

__HIGH_CODE
static void rf_kbd_process_cb(rfRole_States_t status, uint8_t id)
{

    if ((status & RF_STATE_RX) != 0u) {
        unsigned guard = RF_KBD_DMA_RX_NUM;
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
                if (rf_link_dma_unpack(buf, d->Status & STA_LEN_MASK, &payload, &plen, &is_ctrl) && is_ctrl) {
                    uint8_t next_tail = (uint8_t)((s_rx_q_tail + 1u) % RF_KBD_RX_QUEUE_CAP);
                    if (next_tail != s_rx_q_head) {
                        s_rx_q[s_rx_q_tail].dev_id = id;
                        memcpy(s_rx_q[s_rx_q_tail].data, payload, plen);
                        s_rx_q[s_rx_q_tail].len = plen;
                        __asm__ volatile ("" ::: "memory");
                        s_rx_q_tail = next_tail;
                    }
                }
                s_stats.rx_irq_packets++;
            }
            __asm__ volatile ("" ::: "memory");
            d->Status = STA_DMA_ENABLE;
            s_rx_idx = (uint8_t)((s_rx_idx + 1u) % RF_KBD_DMA_RX_NUM);
        }
    }

    if ((status & RF_STATE_TX_FINISH) != 0u) {
        s_stats.tx_irq_finish++;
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
static void rf_kbd_bound_cb(staBound_t *sta)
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

static bool rf_kbd_hw_submit_tx(const uint8_t *payload, size_t len, uint8_t pkt_kind)
{
    volatile RF_DMADESCTypeDef *d;
    uint8_t *buf;
    size_t total;

    if (!payload || len == 0u || (PKT_HEAD_LEN + len) > RF_KBD_DMA_BUF_SIZE) {
        return false;
    }

    d = &s_tx_desc[s_tx_idx];
    if ((d->Status & STA_DMA_ENABLE) != 0u) {
        s_stats.tx_dma_busy_drops++;
        return false;
    }

    buf = (uint8_t *)(uintptr_t)d->BufferAddr;
    total = rf_link_dma_pack(buf, RF_KBD_DMA_BUF_SIZE, s_pair.bond.dev_id,
                             pkt_kind == RF_KBD_PKT_KIND_CTRL, payload, len);
    if (!total) {
        return false;
    }
    __asm__ volatile ("" ::: "memory");
    d->Status = STA_DMA_ENABLE | (uint32_t)total;
    s_tx_idx  = (uint8_t)((s_tx_idx + 1u) % RF_KBD_DMA_TX_NUM);
    s_stats.tx_dma_submitted++;
    return true;
}

static bool rf_kbd_hw_start_8k(bool pairing_mode)
{
    rfBoundDevice_t dev;

    memset(&dev, 0, sizeof(dev));
    dev.devType   = RF_KBD_DEV_TYPE_MACROPAD;
    dev.speed     = 8u; /* 8 kHz */
    dev.timeout   = RF_KBD_CONN_TIMEOUT_MS;
    dev.rfBoundCB = rf_kbd_bound_cb;
    memcpy(dev.OwnInfo, s_pair.bond.own_addr, RF_PAIR_ADDR_LEN);

    if (!pairing_mode && rf_pairing_has_bond(&s_pair)) {
        dev.deviceId = s_pair.bond.dev_id;
        memcpy(dev.PeerInfo, s_pair.bond.peer_addr, RF_PAIR_ADDR_LEN);
    } else {
        dev.deviceId = RF_ROLE_BOUND_ID; /* 7 = eslestirme / host tarafindan atanir */
        memset(dev.PeerInfo, 0, RF_PAIR_ADDR_LEN);
    }

    if (s_stats.radio_active && RFBound_Stop() != SUCCESS) {
        return false;
    }
    s_stats.radio_active = false;
    s_bound_evt_pending = false;
    s_reply_len = 0u;
    s_rx_q_head = s_rx_q_tail;
    init_dma_rings();

    if (RFBound_Start8kDevice(&dev) != SUCCESS) {
        return false;
    }

    s_stats.radio_active = true;
    return true;
}

#endif /* RF_KBD_HW_ACTIVE */

bool rf_kbd_init(const rf_pair_bond_t *saved_bond, bool init_ble_stack)
{
    uint8_t own_addr[RF_PAIR_ADDR_LEN];

    if (s_initialized) {
        return false;
    }
    memset(&s_stats, 0, sizeof(s_stats));
    memset(own_addr, 0, sizeof(own_addr));

    rf_link_tx_init(&s_tx);
    rf_link_rx_init(&s_ctrl_rx, RF_LINK_DEFAULT_TIMEOUT_MS);

#if RF_KBD_HW_ACTIVE
    GetMACAddress(own_addr);
    rf_pairing_init(&s_pair, RF_PAIR_ROLE_DEVICE, own_addr, saved_bond);

    if (init_ble_stack) {
#if defined(RF_8K) && (RF_8K != 0)
        /* HAL_TimeInit (CLK_OSC32K=0) 32 kHz kaynagini kosulsuz LSE'ye cevirir.
         * sys_boot LSE'yi baslatamayip LSI'ya dustuyse RTC/TMOS durur -> yigini baslatma
         * (kilitlenme yerine reddet; bkz. ble_hid_stack_init()). */
        if ((R8_CK32K_CONFIG & RB_CLK_OSC32K_XT) == 0u) {
            return false;
        }

        /* RF_8K=1: HAL/RTC.c SysTick->CNT'yi serbest 32-bit sayac olarak okur. CH58x_BLEInit()
         * SysTick'i __SysTick_Config(MAX) ile yeniden kurar; 1 ms CMP/CTLR geri yuklemesi
         * 8 kHz RF zamanlayicisini bozar -> serbest sayaci ve ms/us muhasebesini yeniden senkronla.
         * SysTick->CNTL sifirlanirken ADC ISR'inin sys_time_us() sarmasi yasamamasi icin pause/resync kullan. */
        sys_boot_systick_pause();
        CH58x_BLEInit();
        sys_boot_systick_resync();
#else
        uint32_t saved_cmp;
        uint32_t saved_ctlr;

        /* HAL_TimeInit (CLK_OSC32K=0) 32 kHz kaynagini kosulsuz LSE'ye cevirir.
         * sys_boot LSE'yi baslatamayip LSI'ya dustuyse RTC/TMOS durur -> yigini baslatma
         * (kilitlenme yerine reddet; bkz. ble_hid_stack_init()). */
        if ((R8_CK32K_CONFIG & RB_CLK_OSC32K_XT) == 0u) {
            return false;
        }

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

#if defined(RF_8K) && (RF_8K != 0)
        sys_boot_systick_pause();
        HAL_Init();
        sys_boot_systick_resync();
#else
        HAL_Init();
#endif

        /* HAL_TimeInit LSI'yi kapatmis olabilir; IWDG icin tekrar ac. */
        LClk32K_Cfg(Clk32K_LSI, ENABLE);

        /* BLE_CALIBRATION_ENABLE (varsayilan TRUE) HAL_Init() ile HAL_REG_INIT_EVENT'i
         * 500 ms sonra baslatir ve her BLE_CALIBRATION_PERIOD (120 s) tekrarlar. MCU.c'de
         * BLE_RegInit() yalniz `#ifndef RF_8K` altindadir; RF_8K=1
         * (Makefile) tanimli oldugundan BLE_RegInit() HIC cagrilmaz (RF'yi kapatip
         * register'lari degistiren cagri atlanir). CLK_OSC32K=0'da LSE akimi ayari yapilir, RF'ye dokunmaz.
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
        conf.rfProcessCB = rf_kbd_process_cb;
        conf.processMask = RF_STATE_RX | RF_STATE_RX_CRCERR | RF_STATE_TX_FINISH |
                           RF_STATE_TIMEOUT | RF_STATE_RBU;
        if (RFRole_FastInit(&conf) != SUCCESS) {
            return false;
        }

        memset(&param, 0, sizeof(param));
        param.accessAddress = RF_KBD_ACCESS_ADDR;
        param.crcInit       = RF_KBD_CRC_INIT;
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

    if (rf_pairing_has_bond(&s_pair)) {
        if (!rf_kbd_hw_start_8k(false)) {
            (void)RFRole_Shut();
            return false;
        }
    } else if (rf_pairing_start(&s_pair, sys_time_ms(), RF_PAIR_DEFAULT_TIMEOUT_MS)) {
        if (!rf_kbd_hw_start_8k(true)) {
            rf_pairing_stop(&s_pair);
            (void)RFRole_Shut();
            return false;
        }
    }
#else
    (void)init_ble_stack;
    own_addr[0] = 0x4Bu; /* 'K' */
    own_addr[1] = 0x42u; /* 'B' */
    own_addr[2] = 0x44u; /* 'D' */
    own_addr[5] = 0x01u;
    rf_pairing_init(&s_pair, RF_PAIR_ROLE_DEVICE, own_addr, saved_bond);
#endif

    s_initialized = true;
    return true;
}

void rf_kbd_deinit(void)
{
    if (!s_initialized) {
        return;
    }
#if RF_KBD_HW_ACTIVE
    (void)RFBound_Stop();
    (void)RFRole_Shut();
#endif
    s_stats.radio_active = false;
    s_initialized = false;
    rf_link_tx_cancel_pending(&s_tx);
}

bool rf_kbd_start_pairing(uint32_t now_ms, uint32_t timeout_ms)
{
    if (!s_initialized) {
        return false;
    }
    if (!rf_pairing_start(&s_pair, now_ms, timeout_ms)) {
        return false;
    }
    rf_link_tx_cancel_pending(&s_tx);
    rf_link_rx_reset_state(&s_ctrl_rx);
#if RF_KBD_HW_ACTIVE
    if (!rf_kbd_hw_start_8k(true)) {
        rf_pairing_stop(&s_pair);
        return false;
    }
#endif
    return true;
}

void rf_kbd_stop_pairing(void)
{
    if (!s_initialized) {
        return;
    }
    if (!rf_pairing_is_active_window(&s_pair)) {
        return;
    }
    rf_pairing_stop(&s_pair);
#if RF_KBD_HW_ACTIVE
    if (rf_pairing_has_bond(&s_pair)) {
        (void)rf_kbd_hw_start_8k(false);
    } else {
        (void)RFBound_Stop();
        s_stats.radio_active = false;
    }
#endif
}

void rf_kbd_clear_bond(void)
{
    if (!s_initialized) {
        return;
    }
    rf_pairing_clear_bond(&s_pair);
    rf_link_tx_cancel_pending(&s_tx);
    rf_link_rx_init(&s_ctrl_rx, RF_LINK_DEFAULT_TIMEOUT_MS);
#if RF_KBD_HW_ACTIVE
    (void)RFBound_Stop();
    s_stats.radio_active = false;
#endif
}

void rf_kbd_update_state(uint16_t keys_mask,
                         const int8_t axes[HALL_AXES],
                         const uint8_t key_pos[PROTO_TELEMETRY_SIZE],
                         uint8_t batt_pct,
                         uint8_t batt_flags,
                         uint16_t vbat_mv)
{
    rf_link_tx_set_keys(&s_tx, keys_mask);
    if (axes) {
        rf_link_tx_set_axes(&s_tx, axes);
    }
    if (key_pos) {
        rf_link_tx_set_positions(&s_tx, key_pos);
    }
    rf_link_tx_set_battery(&s_tx, batt_pct, batt_flags, vbat_mv);
}

void rf_kbd_set_encoder_reliable(bool enabled)
{
    rf_link_tx_set_encoder_reliable(&s_tx, enabled);
}

void rf_kbd_add_encoder_delta(int16_t delta)
{
    rf_link_tx_add_encoder_delta(&s_tx, delta);
}

bool rf_kbd_send_ctrl(uint8_t type,
                      const uint8_t *data,
                      uint8_t data_len,
                      uint16_t *out_tx_id)
{
    return s_initialized && s_pair.state == PAIR_BOUND &&
           rf_link_tx_ctrl_enqueue(&s_tx, type, data, data_len, out_tx_id);
}

void rf_kbd_set_ctrl_rx_cb(rf_link_ctrl_rx_cb_t cb, void *ctx)
{
    s_ctrl_rx_cb  = cb;
    s_ctrl_rx_ctx = ctx;
}

void rf_kbd_skip_slots(uint32_t missed)
{
    if (s_initialized && s_pair.state == PAIR_BOUND) {
        s_tx.seq = (uint8_t)(s_tx.seq + missed);
        s_tx.skipped_slots += missed;
    }
}

bool rf_kbd_tx_slot_tick(uint32_t now_ms)
{
    uint8_t fast_pkt[PROTO_FAST_SIZE];
    uint8_t ctrl_pkt[RF_LINK_CTRL_MAX_FRAME];
    size_t ctrl_len = 0u;

    if (!s_initialized || s_pair.state != PAIR_BOUND) {
        return false;
    }

    /* Dongle, bir onceki hizli paketin seq degerinden bu dilimi bilir. */
    if (s_tx.seq % RF_LINK_CTRL_DEFAULT_PERIOD == RF_LINK_CTRL_DEFAULT_PERIOD / 2u) {
        rf_link_tx_skip_slot(&s_tx);
        return false;
    }
#if RF_KBD_HW_ACTIVE
    if (s_reply_len && rf_link_tx_is_ctrl_slot(&s_tx)) {
        rf_link_tx_skip_slot(&s_tx);
        if (rf_kbd_hw_submit_tx(s_reply, s_reply_len, RF_KBD_PKT_KIND_CTRL)) {
            s_reply_len = 0u;
            return true;
        }
        return false;
    }
#endif
    /* Rezerve kontrol dilimindeyse ve bekleyen kontrol cercevesi hazirsa onu gonder */
    if (rf_link_tx_ctrl_pending(&s_tx) > 0u && rf_link_tx_is_ctrl_slot(&s_tx)) {
        if (rf_link_tx_ctrl_poll(&s_tx, now_ms, ctrl_pkt, sizeof(ctrl_pkt), &ctrl_len)) {
            rf_link_tx_skip_slot(&s_tx);
#if RF_KBD_HW_ACTIVE
            return rf_kbd_hw_submit_tx(ctrl_pkt, ctrl_len, RF_KBD_PKT_KIND_CTRL);
#else
            (void)ctrl_len;
            return true;
#endif
        }
    }

    if (!rf_link_tx_build_fast(&s_tx, fast_pkt)) {
        return false;
    }

#if RF_KBD_HW_ACTIVE
    return rf_kbd_hw_submit_tx(fast_pkt, sizeof(fast_pkt), RF_KBD_PKT_KIND_FAST);
#else
    return true;
#endif
}

void rf_kbd_poll(uint32_t now_ms)
{
    if (!s_initialized) {
        return;
    }

    /* Eslestirme penceresi zaman asimi (dongu basi/ici saat farkinda sarmaya karsi korumali) */
    if ((int32_t)(now_ms - s_pair.window_start_ms) >= 0 &&
        rf_pairing_step(&s_pair, now_ms)) {
#if RF_KBD_HW_ACTIVE
        if (rf_pairing_has_bond(&s_pair)) {
            (void)rf_kbd_hw_start_8k(false);
        } else {
            (void)RFBound_Stop();
            s_stats.radio_active = false;
        }
#endif
    }
#if RF_KBD_HW_ACTIVE
    TMOS_SystemProcess();

    /* ISR'dan gelen bag/kopma olayini ana baglamda isle */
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
            rf_link_rx_init(&s_ctrl_rx, RF_LINK_DEFAULT_TIMEOUT_MS);
        }
        if (!ok && changed) {
            rf_link_tx_cancel_pending(&s_tx);
            rf_link_rx_reset_state(&s_ctrl_rx);
        }
        if (event_status == BOUND_STA_FAILURE &&
            (rf_pairing_is_active_window(&s_pair) || rf_pairing_has_bond(&s_pair))) {
            (void)rf_kbd_hw_start_8k(rf_pairing_is_active_window(&s_pair));
        }
    }

    /* Dongle'dan gelen kontrol cercevelerini (veya ACK'leri) isle */
    if (s_pair.state != PAIR_BOUND) {
        s_rx_q_head = s_rx_q_tail;
        s_reply_len = 0u;
    }
    uint8_t tail = s_rx_q_tail;
    while (s_pair.state == PAIR_BOUND && s_rx_q_head != tail) {
        __asm__ volatile ("" ::: "memory");
        const rf_kbd_rx_item_t *item = &s_rx_q[s_rx_q_head];
        uint8_t rsp[PROTO_CONTROL_HEADER_SIZE + 1u];
        size_t rsp_len = 0u;
        bool is_ack = false;
        uint16_t tx_id = 0u;
        uint8_t status = RF_CTRL_STATUS_OK;

        if (item->dev_id == s_pair.bond.dev_id &&
            rf_link_rx_feed_ctrl(&s_ctrl_rx, item->data, item->len,
                                 s_ctrl_rx_cb, s_ctrl_rx_ctx,
                                 rsp, sizeof(rsp), &rsp_len,
                                 &is_ack, &tx_id, &status)) {
            if (is_ack) {
                (void)rf_link_tx_ctrl_on_ack(&s_tx, tx_id, status);
            } else if (rsp_len > 0u) {
                memcpy(s_reply, rsp, rsp_len);
                s_reply_len = rsp_len;
            }
        }
        __asm__ volatile ("" ::: "memory");
        s_rx_q_head = (uint8_t)((s_rx_q_head + 1u) % RF_KBD_RX_QUEUE_CAP);
    }
#endif
}

bool rf_kbd_has_pending_events(void)
{
#if RF_KBD_HW_ACTIVE
    return (s_rx_q_head != s_rx_q_tail) || s_bound_evt_pending;
#else
    return false;
#endif
}

bool rf_kbd_is_connected(void)
{
    return s_initialized && (s_pair.state == PAIR_BOUND);
}

rf_pair_state_t rf_kbd_get_pair_state(void)
{
    return s_pair.state;
}

bool rf_kbd_get_bond(rf_pair_bond_t *out_bond)
{
    if (!out_bond || !rf_pairing_has_bond(&s_pair)) {
        return false;
    }
    *out_bond = s_pair.bond;
    return true;
}

bool rf_kbd_consume_bond_dirty(void)
{
    return rf_pairing_consume_bond_dirty(&s_pair);
}

const rf_link_tx_t *rf_kbd_get_tx(void)
{
    return &s_tx;
}

void rf_kbd_get_stats(rf_kbd_radio_stats_t *out_stats)
{
    if (out_stats) {
        *out_stats = s_stats;
    }
}
