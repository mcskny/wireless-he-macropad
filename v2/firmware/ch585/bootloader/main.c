#include "CH58x_common.h"
#include "iap_proto.h"
#include <string.h>

/*
 * CH585M 8 KB USBHS Vendor HID Bootloader (Adim 22).
 *
 * Ozellikler:
 *  - PB22 (SW1, pull-up, aktif LOW) veya DataFlash 0x6100 (enter_iap_req) veya
 *    gecersiz/UPDATING APP durumu varsa IAP modunda kalir (fail-closed).
 *  - Gecerli imaj varsa 0x00002040 (APP baslik giris adresi; 0x00002000 taban) atlar.
 *  - USBHS tek arayuzlu 64 B Vendor HID:
 *      VID = 0x1A86, PID = 0xFE12 (klavye) / 0xFE13 (BOARD_IS_DONGLE)
 *      EP0 (64 B) + EP2 IN (0x82, 64 B) + EP2 OUT (0x02, 64 B)
 *  - SDK'daki 0x404090A0 adres hatasi, USBHS_EP2_Tx_Buf[64..65] tasmasi ve
 *    DataFlash ofset 0 cakismasi yoktur.
 */

#define BOOT_USB_VID            0x1A86u
#ifdef BOARD_IS_DONGLE
#define BOOT_BOARD_ID           IAP_BOARD_DONGLE
#define BOOT_USB_PID            0xFE13u
#else
#define BOOT_BOARD_ID           IAP_BOARD_KEYBOARD
#define BOOT_USB_PID            0xFE12u
#endif

#define USB_DT_DEVICE           0x01u
#define USB_DT_CONFIG           0x02u
#define USB_DT_STRING           0x03u
#define USB_DT_DEVICE_QUALIFIER 0x06u
#define USB_DT_OTHER_SPEED      0x07u
#define USB_DT_HID              0x21u
#define USB_DT_HID_REPORT       0x22u

#define U16_LO(v)               ((uint8_t)((v) & 0xFFu))
#define U16_HI(v)               ((uint8_t)(((v) >> 8) & 0xFFu))

#define BOOT_PIN_PB22_MASK      (1u << 22)

typedef enum {
    EP0_IDLE = 0,
    EP0_DATA_IN,
    EP0_STATUS_OUT,
    EP0_DATA_OUT,
    EP0_STATUS_IN
} ep0_stage_t;

static __attribute__((aligned(4))) uint8_t s_ep0_buf[64];
static __attribute__((aligned(4))) uint8_t s_ep2_tx_buf[64];
static __attribute__((aligned(4))) uint8_t s_ep2_rx_buf[64];
static __attribute__((aligned(4))) uint8_t s_flash_tmp[256];
static __attribute__((aligned(4))) uint8_t s_df_sector_buf[IAP_FLASH_SECTOR_SIZE];
static uint8_t s_last_rsp[64];

static const uint8_t *s_ep0_tx_ptr;
static uint16_t       s_ep0_tx_rem;
static bool           s_ep0_need_zlp;
static ep0_stage_t    s_ep0_stage;
static uint8_t        s_setup_req_type;
static uint8_t        s_setup_req_code;
static uint16_t       s_setup_req_val;
static uint16_t       s_setup_req_idx;
static uint16_t       s_setup_req_len;
static uint8_t        s_ep0_rx_buf[64];
static uint16_t       s_ep0_rx_exp;
static uint16_t       s_ep0_rx_got;
static uint8_t        s_ep0_inline[4];

static uint8_t        s_dev_addr;
static uint8_t        s_dev_cfg;
static uint8_t        s_hid_idle;
static bool           s_ep2_tx_busy;
static bool           s_ep2_tx_pending;

static iap_ctx_t      s_iap;

/* 25 B Vendor HID Report Descriptor (64 B IN + 64 B OUT, Report ID yok) */
static const uint8_t s_hid_report_desc[25] = {
    0x06u, 0x00u, 0xFFu, /* Usage Page (Vendor Defined 0xFF00) */
    0x09u, 0x01u,        /* Usage (0x01) */
    0xA1u, 0x01u,        /* Collection (Application) */
    0x15u, 0x00u,        /*   Logical Minimum (0) */
    0x26u, 0xFFu, 0x00u, /*   Logical Maximum (255) */
    0x75u, 0x08u,        /*   Report Size (8) */
    0x95u, 0x40u,        /*   Report Count (64) */
    0x09u, 0x02u,        /*   Usage (0x02) */
    0x81u, 0x02u,        /*   Input (Data, Var, Abs) */
    0x09u, 0x03u,        /*   Usage (0x03) */
    0x91u, 0x02u,        /*   Output (Data, Var, Abs) */
    0xC0u                /* End Collection */
};

static const uint8_t s_dev_desc[18] = {
    18u, USB_DT_DEVICE, 0x00u, 0x02u,
    0x00u, 0x00u, 0x00u, 64u,
    U16_LO(BOOT_USB_VID), U16_HI(BOOT_USB_VID),
    U16_LO(BOOT_USB_PID), U16_HI(BOOT_USB_PID),
    0x00u, 0x01u,
    1u, 2u, 0u, 1u
};

static const uint8_t s_dev_qual[10] = {
    10u, USB_DT_DEVICE_QUALIFIER, 0x00u, 0x02u,
    0x00u, 0x00u, 0x00u, 64u, 1u, 0u
};

#define CFG_TOTAL_LEN 41u
#define DEFINE_BOOT_CFG(DESC_TYPE) \
    { \
        9u, (DESC_TYPE), U16_LO(CFG_TOTAL_LEN), U16_HI(CFG_TOTAL_LEN), \
        1u, 1u, 0u, 0x80u, 0x32u, \
        9u, 0x04u, 0u, 0u, 2u, 0x03u, 0x00u, 0x00u, 0u, \
        9u, USB_DT_HID, 0x11u, 0x01u, 0x00u, 1u, USB_DT_HID_REPORT, \
        U16_LO(sizeof(s_hid_report_desc)), U16_HI(sizeof(s_hid_report_desc)), \
        7u, 0x05u, 0x82u, 0x03u, 64u, 0u, 1u, \
        7u, 0x05u, 0x02u, 0x03u, 64u, 0u, 1u \
    }

static const uint8_t s_cfg_desc[CFG_TOTAL_LEN] = DEFINE_BOOT_CFG(USB_DT_CONFIG);
static const uint8_t s_osc_desc[CFG_TOTAL_LEN] = DEFINE_BOOT_CFG(USB_DT_OTHER_SPEED);

static const uint8_t s_str_lang[4] = { 4u, USB_DT_STRING, 0x09u, 0x04u };
static const uint8_t s_str_manu[18] = {
    18u, USB_DT_STRING,
    'M', 0, 'a', 0, 'c', 0, 'r', 0, 'o', 0, 'p', 0, 'a', 0, 'd', 0
};
static const uint8_t s_str_prod[26] = {
    26u, USB_DT_STRING,
    'M', 0, 'a', 0, 'c', 0, 'r', 0, 'o', 0, 'p', 0, 'a', 0, 'd', 0,
    ' ', 0, 'I', 0, 'A', 0, 'P', 0
};

/* --- CH585 Flash / DataFlash HAL --- */

static int ch585_code_read(uint32_t addr, void *buf, uint32_t len, void *ctx)
{
    (void)ctx;
    if (!iap_app_range_valid(addr, len)) {
        return -1;
    }
    if (len > 0u) {
        memcpy(buf, (const void *)(uintptr_t)addr, len);
    }
    return 0;
}

static int ch585_code_erase(uint32_t addr, uint32_t len, void *ctx)
{
    (void)ctx;
    if (!iap_app_range_valid(addr, len) || len == 0u ||
        (addr % IAP_FLASH_SECTOR_SIZE) != 0u || (len % IAP_FLASH_SECTOR_SIZE) != 0u) {
        return -1;
    }
    return (FLASH_ROM_ERASE(addr, len) == 0u) ? 0 : -1;
}

static int ch585_code_write(uint32_t addr, const void *buf, uint32_t len, void *ctx)
{
    const uint8_t *src = (const uint8_t *)buf;
    uint32_t done = 0u;
    (void)ctx;

    if (!iap_app_range_valid(addr, len) || (addr & 3u) != 0u || (len & 3u) != 0u) {
        return -1;
    }
    while (done < len) {
        uint32_t chunk = len - done;
        if (chunk > sizeof(s_flash_tmp)) {
            chunk = (uint32_t)sizeof(s_flash_tmp);
        }
        memcpy(s_flash_tmp, src + done, chunk);
        if (FLASH_ROM_WRITE(addr + done, s_flash_tmp, chunk) != 0u) {
            return -1;
        }
        done += chunk;
    }
    return 0;
}

static int ch585_df_read(uint32_t offset, void *buf, uint32_t len, void *ctx)
{
    uint8_t *dst = (uint8_t *)buf;
    uint32_t done = 0u;
    (void)ctx;

    if (!iap_df_range_valid(offset, len)) {
        return -1;
    }
    while (done < len) {
        uint32_t chunk = len - done;
        if (chunk > sizeof(s_flash_tmp)) {
            chunk = (uint32_t)sizeof(s_flash_tmp);
        }
        if (EEPROM_READ(offset + done, s_flash_tmp, chunk) != 0u) {
            return -1;
        }
        memcpy(dst + done, s_flash_tmp, chunk);
        done += chunk;
    }
    return 0;
}

static int ch585_df_read(uint32_t offset, void *buf, uint32_t len, void *ctx);
static int ch585_df_write(uint32_t offset, const void *buf, uint32_t len, void *ctx);

static int ch585_df_erase(uint32_t offset, uint32_t len, void *ctx)
{
    uint32_t p;
    (void)ctx;

    if (!iap_df_range_valid(offset, len) || len == 0u) {
        return -1;
    }
    /* CH585 DataFlash silme birimi 4096 B (ISP585.h aksi halde while(1) girer);
     * 0x6000..0x6FFF blogunu RAM'de koruyarak yalniz hedef araligi 0xFF yapar. */
    if (ch585_df_read(IAP_DF_BASE, s_df_sector_buf, IAP_FLASH_SECTOR_SIZE, NULL) != 0) {
        return -1;
    }
    memset(s_df_sector_buf + (offset - IAP_DF_BASE), 0xFF, len);
    if (EEPROM_ERASE(IAP_DF_BASE, IAP_FLASH_SECTOR_SIZE) != 0u) {
        return -1;
    }
    for (p = 0u; p < IAP_FLASH_SECTOR_SIZE; p += IAP_FLASH_PAGE_SIZE) {
        uint32_t i;
        bool dirty = false;
        for (i = 0u; i < IAP_FLASH_PAGE_SIZE; i++) {
            if (s_df_sector_buf[p + i] != 0xFFu) {
                dirty = true;
                break;
            }
        }
        if (dirty && ch585_df_write(IAP_DF_BASE + p, s_df_sector_buf + p, IAP_FLASH_PAGE_SIZE, NULL) != 0) {
            return -1;
        }
    }
    return 0;
}

static int ch585_df_write(uint32_t offset, const void *buf, uint32_t len, void *ctx)
{
    const uint8_t *src = (const uint8_t *)buf;
    uint32_t done = 0u;
    (void)ctx;

    if (!iap_df_range_valid(offset, len)) {
        return -1;
    }
    while (done < len) {
        uint32_t chunk = len - done;
        if (chunk > sizeof(s_flash_tmp)) {
            chunk = (uint32_t)sizeof(s_flash_tmp);
        }
        memcpy(s_flash_tmp, src + done, chunk);
        if (EEPROM_WRITE(offset + done, s_flash_tmp, chunk) != 0u) {
            return -1;
        }
        done += chunk;
    }
    return 0;
}

static const iap_hal_t s_ch585_hal = {
    .flash_read  = ch585_code_read,
    .flash_erase = ch585_code_erase,
    .flash_write = ch585_code_write,
    .df_read     = ch585_df_read,
    .df_erase    = ch585_df_erase,
    .df_write    = ch585_df_write,
    .ctx         = NULL
};

/* --- Acilis / Saat / Ziplama Yardimcilari --- */

/* startup_CH585.S icinden cagrilir: 62.4 MHz HSI+PLL ve Flash zamanlamasini kurar */
__attribute__((section(".highcode_init")))
void highcode_init(void)
{
    R32_SAFE_MODE_CTRL |= RB_XROM_312M_SEL;
    R8_SAFE_MODE_CTRL &= (uint8_t)~RB_SAFE_AUTO_EN;
    sys_safe_access_enable();
    R32_MISC_CTRL |= 5u | (3u << 25);
    R8_PLL_CONFIG &= (uint8_t)~(1u << 5);
    R8_HFCK_PWR_CTRL |= RB_CLK_RC16M_PON | RB_CLK_PLL_PON;
    R16_CLK_SYS_CFG = CLK_SOURCE_HSI_PLL_62_4MHz;
    R8_FLASH_SCK = (uint8_t)(R8_FLASH_SCK & ~(1u << 4));
    R8_FLASH_CFG = 0x02u;
    R8_XT32M_TUNE = (uint8_t)((R8_XT32M_TUNE & ~0x03u) | 0x01u);
    R8_CK32K_CONFIG |= RB_CLK_INT32K_PON;
    R8_SAFE_MODE_CTRL |= RB_SAFE_AUTO_EN;
    sys_safe_access_disable();
}

static void boot_delay_ms(uint16_t ms)
{
    /* 62.4 MHz SysTick HCLK sayaci ile kesmesiz bekleme */
    SysTick->CTLR = 0u;
    SysTick->SR   = 0u;
    SysTick->CMP  = 62400u;
    SysTick->CTLR = SysTick_CTLR_STE | SysTick_CTLR_STCLK | SysTick_CTLR_STRE;
    while (ms > 0u) {
        if ((SysTick->SR & SysTick_SR_CNTIF) != 0u) {
            SysTick->SR = 0u;
            ms--;
        }
    }
    SysTick->CTLR = 0u;
}

__HIGH_CODE
static void boot_reset_execute(void)
{
    FLASH_ROM_SW_RESET();
    sys_safe_access_enable();
    R8_RST_WDOG_CTRL |= RB_SOFTWARE_RESET;
    sys_safe_access_disable();
    while (1) {
    }
}

static bool boot_pin_is_active(void)
{
    /* PB22 (SW1 / TP6): dahili pull-up acik, aktif LOW */
    R32_PB_PD_DRV &= ~BOOT_PIN_PB22_MASK;
    R32_PB_PU     |= BOOT_PIN_PB22_MASK;
    R32_PB_DIR    &= ~BOOT_PIN_PB22_MASK;
    boot_delay_ms(5u);
    if ((R32_PB_PIN & BOOT_PIN_PB22_MASK) != 0u) {
        return false;
    }
    boot_delay_ms(5u);
    return ((R32_PB_PIN & BOOT_PIN_PB22_MASK) == 0u);
}

static void usbhs_deinit(void)
{
    R8_USB2_INT_EN = 0u;
    R8_USB2_CTRL   = USBHS_UD_RST_SIE | USBHS_UD_RST_LINK;
    R8_USB2_CTRL   = 0u;
    R8_USB2_INT_FG = 0xFFu;
    R16_PIN_CONFIG &= (uint16_t)~RB_PIN_USB2_EN;
    R8_USBHS_PLL_CTRL &= (uint8_t)~USBHS_PLL_EN;
}

static void jump_to_app(uint32_t entry_addr)
{
    void (*app_entry)(void);

    usbhs_deinit();
    SysTick->CTLR = 0u;
    (void)__risc_v_disable_irq();
    PFIC->IRER[0] = 0xFFFFFFFFu;
    PFIC->IRER[1] = 0xFFFFFFFFu;
    app_entry = (void (*)(void))(uintptr_t)entry_addr;
    app_entry();
    while (1) {
    }
}

/* --- USBHS 64 B Vendor HID Surucusu (Polling Modu) --- */

static void ep_reset_all(bool configured)
{
    s_ep0_stage    = EP0_IDLE;
    s_ep0_tx_ptr   = NULL;
    s_ep0_tx_rem   = 0u;
    s_ep0_need_zlp = false;
    s_ep0_rx_exp   = 0u;
    s_ep0_rx_got   = 0u;
    s_ep2_tx_busy  = false;
    s_ep2_tx_pending = false;
    s_hid_idle     = 0u;

    R16_U2EP_TX_EN = configured ? (RB_EP0_EN | RB_EP2_EN) : RB_EP0_EN;
    R16_U2EP_RX_EN = configured ? (RB_EP0_EN | RB_EP2_EN) : RB_EP0_EN;
    R16_U2EP_T_TOG_AUTO = 0u;
    R16_U2EP_R_TOG_AUTO = 0u;

    R32_U2EP0_MAX_LEN = 64u;
    R32_U2EP2_MAX_LEN = 64u;

    R32_U2EP0_DMA    = (uint32_t)(uintptr_t)s_ep0_buf;
    R32_U2EP2_TX_DMA = (uint32_t)(uintptr_t)s_ep2_tx_buf;
    R32_U2EP2_RX_DMA = (uint32_t)(uintptr_t)s_ep2_rx_buf;

    R16_U2EP0_T_LEN  = 0u;
    R8_U2EP0_TX_CTRL = USBHS_UEP_T_TOG_DATA0 | USBHS_UEP_T_RES_NAK;
    R8_U2EP0_RX_CTRL = USBHS_UEP_R_TOG_DATA0 | USBHS_UEP_R_RES_ACK;

    R16_U2EP2_T_LEN  = 0u;
    R8_U2EP2_TX_CTRL = USBHS_UEP_T_TOG_DATA0 | USBHS_UEP_T_RES_NAK;
    R8_U2EP2_RX_CTRL = USBHS_UEP_R_TOG_DATA0 |
                       (configured ? USBHS_UEP_R_RES_ACK : USBHS_UEP_R_RES_NAK);
}

static void ep0_stall(void)
{
    s_ep0_stage    = EP0_IDLE;
    s_ep0_tx_rem   = 0u;
    s_ep0_need_zlp = false;
    R8_U2EP0_TX_CTRL = USBHS_UEP_T_TOG_DATA1 | USBHS_UEP_T_RES_STALL;
    R8_U2EP0_RX_CTRL = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_STALL;
}

static void ep0_status_in(void)
{
    s_ep0_stage    = EP0_STATUS_IN;
    s_ep0_tx_rem   = 0u;
    s_ep0_need_zlp = false;
    R16_U2EP0_T_LEN  = 0u;
    R8_U2EP0_TX_CTRL = USBHS_UEP_T_TOG_DATA1 | USBHS_UEP_T_RES_ACK;
    R8_U2EP0_RX_CTRL = USBHS_UEP_R_RES_NAK;
}

static void ep0_start_in(const uint8_t *data, uint16_t data_len, uint16_t req_len)
{
    uint16_t total;
    uint16_t chunk;

    if (req_len == 0u) {
        ep0_status_in();
        return;
    }
    total = (req_len < data_len) ? req_len : data_len;
    chunk = (total > 64u) ? 64u : total;
    s_ep0_need_zlp = (total < req_len) && (total > 0u) && ((total % 64u) == 0u);

    if (chunk > 0u) {
        memcpy(s_ep0_buf, data, chunk);
    }
    s_ep0_tx_ptr = data + chunk;
    s_ep0_tx_rem = (uint16_t)(total - chunk);
    s_ep0_stage  = EP0_DATA_IN;

    R16_U2EP0_T_LEN  = chunk;
    R8_U2EP0_TX_CTRL = USBHS_UEP_T_TOG_DATA1 | USBHS_UEP_T_RES_ACK;
    R8_U2EP0_RX_CTRL = USBHS_UEP_R_RES_NAK;
}

static void submit_ep2_tx(const uint8_t pkt[64])
{
    memcpy(s_last_rsp, pkt, 64u);
    if (!s_ep2_tx_busy && s_dev_cfg != 0u) {
        uint8_t tog = (uint8_t)(R8_U2EP2_TX_CTRL & USBHS_UEP_T_TOG_MASK);
        memcpy(s_ep2_tx_buf, pkt, 64u);
        s_ep2_tx_busy    = true;
        s_ep2_tx_pending = false;
        R16_U2EP2_T_LEN  = 64u;
        R8_U2EP2_TX_CTRL = tog | USBHS_UEP_T_RES_ACK;
    } else if (s_dev_cfg != 0u) {
        s_ep2_tx_pending = true;
    }
}

static void handle_vendor_packet(const uint8_t *buf, uint16_t len)
{
    uint8_t req[64];
    uint8_t rsp[64];
    uint16_t take = (len > 64u) ? 64u : len;

    memset(req, 0, sizeof(req));
    if (take > 0u) {
        memcpy(req, buf, take);
    }
    if (iap_proto_handle_packet(&s_iap, req, rsp)) {
        submit_ep2_tx(rsp);
    }
}

static bool lookup_desc(uint8_t dtype, uint8_t didx, uint16_t widx,
                        const uint8_t **ptr, uint16_t *len)
{
    (void)widx;
    switch (dtype) {
        case USB_DT_DEVICE:
            *ptr = s_dev_desc;
            *len = sizeof(s_dev_desc);
            return (didx == 0u);
        case USB_DT_CONFIG:
            *ptr = s_cfg_desc;
            *len = sizeof(s_cfg_desc);
            return (didx == 0u);
        case USB_DT_OTHER_SPEED:
            *ptr = s_osc_desc;
            *len = sizeof(s_osc_desc);
            return (didx == 0u);
        case USB_DT_DEVICE_QUALIFIER:
            *ptr = s_dev_qual;
            *len = sizeof(s_dev_qual);
            return (didx == 0u);
        case USB_DT_HID:
            *ptr = &s_cfg_desc[18];
            *len = 9u;
            return (didx == 0u && widx == 0u);
        case USB_DT_HID_REPORT:
            *ptr = s_hid_report_desc;
            *len = sizeof(s_hid_report_desc);
            return (didx == 0u && widx == 0u);
        case USB_DT_STRING:
            if (didx == 0u) {
                *ptr = s_str_lang;
                *len = sizeof(s_str_lang);
                return true;
            }
            if (didx == 1u) {
                *ptr = s_str_manu;
                *len = sizeof(s_str_manu);
                return true;
            }
            if (didx == 2u) {
                *ptr = s_str_prod;
                *len = sizeof(s_str_prod);
                return true;
            }
            return false;
        default:
            return false;
    }
}

static void handle_ep0_setup(void)
{
    uint8_t  rt  = s_ep0_buf[0];
    uint8_t  rc  = s_ep0_buf[1];
    uint16_t val = (uint16_t)((uint16_t)s_ep0_buf[2] | ((uint16_t)s_ep0_buf[3] << 8));
    uint16_t idx = (uint16_t)((uint16_t)s_ep0_buf[4] | ((uint16_t)s_ep0_buf[5] << 8));
    uint16_t len = (uint16_t)((uint16_t)s_ep0_buf[6] | ((uint16_t)s_ep0_buf[7] << 8));
    uint8_t  kind  = (uint8_t)(rt & USB_REQ_TYP_MASK);
    uint8_t  recip = (uint8_t)(rt & USB_REQ_RECIP_MASK);

    s_setup_req_type = rt;
    s_setup_req_code = rc;
    s_setup_req_val  = val;
    s_setup_req_idx  = idx;
    s_setup_req_len  = len;

    if (kind == USB_REQ_TYP_CLASS) {
        if (recip != USB_REQ_RECIP_INTERF || idx != 0u) {
            ep0_stall();
            return;
        }
        switch (rc) {
            case HID_GET_REPORT:
                if ((rt & USB_REQ_TYP_IN) == 0u || val != 0x0100u) {
                    ep0_stall();
                    return;
                }
                ep0_start_in(s_last_rsp, 64u, len);
                return;
            case HID_SET_REPORT:
                if ((rt & USB_REQ_TYP_IN) != 0u || val != 0x0200u || len > 64u) {
                    ep0_stall();
                    return;
                }
                if (len == 0u) {
                    ep0_status_in();
                    return;
                }
                s_ep0_rx_exp = len;
                s_ep0_rx_got = 0u;
                s_ep0_stage  = EP0_DATA_OUT;
                R8_U2EP0_TX_CTRL = USBHS_UEP_T_RES_NAK;
                R8_U2EP0_RX_CTRL = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_ACK;
                return;
            case HID_GET_IDLE:
                s_ep0_inline[0] = s_hid_idle;
                ep0_start_in(s_ep0_inline, 1u, len);
                return;
            case HID_SET_IDLE:
                s_hid_idle = (uint8_t)(val >> 8);
                ep0_status_in();
                return;
            case HID_GET_PROTOCOL:
                s_ep0_inline[0] = 1u;
                ep0_start_in(s_ep0_inline, 1u, len);
                return;
            case HID_SET_PROTOCOL:
                if ((val & 0xFFu) != 1u) {
                    ep0_stall();
                    return;
                }
                ep0_status_in();
                return;
            default:
                ep0_stall();
                return;
        }
    }

    if (kind != USB_REQ_TYP_STANDARD) {
        ep0_stall();
        return;
    }

    switch (rc) {
        case USB_GET_DESCRIPTOR: {
            const uint8_t *p = NULL;
            uint16_t dlen = 0u;
            if ((rt & USB_REQ_TYP_IN) == 0u ||
                !lookup_desc((uint8_t)(val >> 8), (uint8_t)(val & 0xFFu), idx, &p, &dlen)) {
                ep0_stall();
                return;
            }
            ep0_start_in(p, dlen, len);
            return;
        }
        case USB_SET_ADDRESS:
            if (val > 127u) {
                ep0_stall();
                return;
            }
            s_dev_addr = (uint8_t)(val & 0x7Fu);
            ep0_status_in();
            return;
        case USB_GET_CONFIGURATION:
            s_ep0_inline[0] = s_dev_cfg;
            ep0_start_in(s_ep0_inline, 1u, len);
            return;
        case USB_SET_CONFIGURATION: {
            uint8_t cfg = (uint8_t)(val & 0xFFu);
            if (cfg != 0u && cfg != 1u) {
                ep0_stall();
                return;
            }
            s_dev_cfg = cfg;
            ep_reset_all(cfg == 1u);
            ep0_status_in();
            return;
        }
        case USB_GET_INTERFACE:
            s_ep0_inline[0] = 0u;
            ep0_start_in(s_ep0_inline, 1u, len);
            return;
        case USB_SET_INTERFACE:
            ep0_status_in();
            return;
        case USB_GET_STATUS:
            s_ep0_inline[0] = 0u;
            s_ep0_inline[1] = 0u;
            if (recip == USB_REQ_RECIP_ENDP && s_dev_cfg != 0u) {
                uint8_t ep = (uint8_t)(idx & 0xFFu);
                if (ep == 0x82u && (R8_U2EP2_TX_CTRL & USBHS_UEP_T_RES_MASK) == USBHS_UEP_T_RES_STALL) {
                    s_ep0_inline[0] = 1u;
                } else if (ep == 0x02u && (R8_U2EP2_RX_CTRL & USBHS_UEP_R_RES_MASK) == USBHS_UEP_R_RES_STALL) {
                    s_ep0_inline[0] = 1u;
                }
            }
            ep0_start_in(s_ep0_inline, 2u, len);
            return;
        case USB_CLEAR_FEATURE:
            if (recip == USB_REQ_RECIP_ENDP && (val & 0xFFu) == USB_REQ_FEAT_ENDP_HALT && s_dev_cfg != 0u) {
                uint8_t ep = (uint8_t)(idx & 0xFFu);
                if (ep == 0x82u) {
                    s_ep2_tx_busy = false;
                    R16_U2EP2_T_LEN  = 0u;
                    R8_U2EP2_TX_CTRL = USBHS_UEP_T_TOG_DATA0 | USBHS_UEP_T_RES_NAK;
                } else if (ep == 0x02u) {
                    R8_U2EP2_RX_CTRL = USBHS_UEP_R_TOG_DATA0 | USBHS_UEP_R_RES_ACK;
                }
                ep0_status_in();
                return;
            }
            ep0_stall();
            return;
        case USB_SET_FEATURE:
            if (recip == USB_REQ_RECIP_ENDP && (val & 0xFFu) == USB_REQ_FEAT_ENDP_HALT && s_dev_cfg != 0u) {
                uint8_t ep = (uint8_t)(idx & 0xFFu);
                if (ep == 0x82u) {
                    R8_U2EP2_TX_CTRL = (R8_U2EP2_TX_CTRL & USBHS_UEP_T_TOG_MASK) | USBHS_UEP_T_RES_STALL;
                } else if (ep == 0x02u) {
                    R8_U2EP2_RX_CTRL = (R8_U2EP2_RX_CTRL & USBHS_UEP_R_TOG_MASK) | USBHS_UEP_R_RES_STALL;
                }
                ep0_status_in();
                return;
            }
            ep0_stall();
            return;
        default:
            ep0_stall();
            return;
    }
}

static void handle_ep0_out(void)
{
    uint16_t rx_len = R16_U2EP0_RX_LEN;

    if (s_ep0_stage == EP0_STATUS_OUT) {
        s_ep0_stage = EP0_IDLE;
        R8_U2EP0_TX_CTRL = USBHS_UEP_T_RES_NAK;
        R8_U2EP0_RX_CTRL = USBHS_UEP_R_RES_NAK;
        return;
    }
    if (s_ep0_stage == EP0_DATA_OUT) {
        uint16_t space = (uint16_t)(sizeof(s_ep0_rx_buf) - s_ep0_rx_got);
        uint16_t take  = (rx_len < space) ? rx_len : space;
        if (take > 0u) {
            memcpy(s_ep0_rx_buf + s_ep0_rx_got, s_ep0_buf, take);
            s_ep0_rx_got = (uint16_t)(s_ep0_rx_got + take);
        }
        if (s_ep0_rx_got >= s_ep0_rx_exp || rx_len < 64u) {
            if ((s_setup_req_type & USB_REQ_TYP_MASK) == USB_REQ_TYP_CLASS &&
                s_setup_req_code == HID_SET_REPORT &&
                s_setup_req_idx == 0u) {
                handle_vendor_packet(s_ep0_rx_buf, s_ep0_rx_got);
            }
            ep0_status_in();
        } else {
            uint8_t next_tog = (uint8_t)((R8_U2EP0_RX_CTRL ^ USBHS_UEP_R_TOG_DATA1) & USBHS_UEP_R_TOG_MASK);
            R8_U2EP0_RX_CTRL = next_tog | USBHS_UEP_R_RES_ACK;
        }
        return;
    }
    R8_U2EP0_RX_CTRL = USBHS_UEP_R_RES_NAK;
}

static void handle_ep0_in(void)
{
    if (s_ep0_stage == EP0_STATUS_IN) {
        if ((s_setup_req_type & USB_REQ_TYP_MASK) == USB_REQ_TYP_STANDARD &&
            s_setup_req_code == USB_SET_ADDRESS) {
            R8_USB2_DEV_AD = s_dev_addr;
        }
        s_ep0_stage = EP0_IDLE;
        R16_U2EP0_T_LEN  = 0u;
        R8_U2EP0_RX_CTRL = USBHS_UEP_R_RES_ACK;
        R8_U2EP0_TX_CTRL = USBHS_UEP_T_RES_NAK;
        return;
    }
    if (s_ep0_stage == EP0_DATA_IN) {
        if (s_ep0_tx_rem > 0u || s_ep0_need_zlp) {
            uint16_t chunk = (s_ep0_tx_rem > 64u) ? 64u : s_ep0_tx_rem;
            uint8_t next_tog = (uint8_t)((R8_U2EP0_TX_CTRL ^ USBHS_UEP_T_TOG_DATA1) & USBHS_UEP_T_TOG_MASK);
            if (chunk > 0u) {
                memcpy(s_ep0_buf, s_ep0_tx_ptr, chunk);
                s_ep0_tx_ptr += chunk;
                s_ep0_tx_rem  = (uint16_t)(s_ep0_tx_rem - chunk);
            } else {
                s_ep0_need_zlp = false;
            }
            R16_U2EP0_T_LEN  = chunk;
            R8_U2EP0_TX_CTRL = next_tog | USBHS_UEP_T_RES_ACK;
            return;
        }
        s_ep0_stage = EP0_STATUS_OUT;
        R16_U2EP0_T_LEN  = 0u;
        R8_U2EP0_RX_CTRL = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_ACK;
        R8_U2EP0_TX_CTRL = USBHS_UEP_T_RES_NAK;
        return;
    }
    R16_U2EP0_T_LEN  = 0u;
    R8_U2EP0_TX_CTRL = USBHS_UEP_T_RES_NAK;
}

static void usbhs_poll(void)
{
    uint8_t intflag = R8_USB2_INT_FG;
    uint8_t intst   = R8_USB2_INT_ST;

    if (intflag & USBHS_UDIF_BUS_RST) {
        R8_USB2_INT_FG = USBHS_UDIF_BUS_RST;
        s_dev_cfg      = 0u;
        s_dev_addr     = 0u;
        R8_USB2_DEV_AD = 0u;
        ep_reset_all(false);
        return;
    }

    if (intflag & USBHS_UDIF_TRANSFER) {
        uint8_t ep = (uint8_t)(intst & USBHS_UDIS_EP_ID_MASK);
        bool is_in = (intst & USBHS_UDIS_EP_DIR) != 0u;

        if (!is_in) {
            if (ep == 0u) {
                if (R8_U2EP0_RX_CTRL & USBHS_UEP_R_SETUP_IS) {
                    handle_ep0_setup();
                } else {
                    handle_ep0_out();
                }
            } else if (ep == 2u) {
                uint8_t ctrl = R8_U2EP2_RX_CTRL;
                if (ctrl & USBHS_UEP_R_TOG_MATCH) {
                    uint16_t rx_len = R16_U2EP2_RX_LEN;
                    uint8_t next_tog = (uint8_t)((ctrl ^ USBHS_UEP_R_TOG_DATA1) & USBHS_UEP_R_TOG_MASK);
                    R8_U2EP2_RX_CTRL = next_tog | USBHS_UEP_R_RES_NAK;
                    handle_vendor_packet(s_ep2_rx_buf, rx_len);
                    R8_U2EP2_RX_CTRL = next_tog | USBHS_UEP_R_RES_ACK;
                } else {
                    R8_U2EP2_RX_CTRL = (uint8_t)(ctrl & USBHS_UEP_R_TOG_MASK) | USBHS_UEP_R_RES_ACK;
                }
            }
        } else {
            if (ep == 0u) {
                handle_ep0_in();
            } else if (ep == 2u) {
                uint8_t next_tog = (uint8_t)((R8_U2EP2_TX_CTRL ^ USBHS_UEP_T_TOG_DATA1) & USBHS_UEP_T_TOG_MASK);
                if (s_ep2_tx_pending) {
                    s_ep2_tx_pending = false;
                    memcpy(s_ep2_tx_buf, s_last_rsp, 64u);
                    R16_U2EP2_T_LEN  = 64u;
                    R8_U2EP2_TX_CTRL = next_tog | USBHS_UEP_T_RES_ACK;
                } else {
                    s_ep2_tx_busy    = false;
                    R16_U2EP2_T_LEN  = 0u;
                    R8_U2EP2_TX_CTRL = next_tog | USBHS_UEP_T_RES_NAK;
                }
            }
        }
    }

    if (intflag & (USBHS_UDIF_LINK_RDY | USBHS_UDIF_SUSPEND | USBHS_UDIF_BUS_SLEEP |
                   USBHS_UDIF_LPM_ACT | USBHS_UDIF_FIFO_OV | USBHS_UDIF_RX_SOF)) {
        R8_USB2_INT_FG = (uint8_t)(intflag & (USBHS_UDIF_LINK_RDY | USBHS_UDIF_SUSPEND |
                                              USBHS_UDIF_BUS_SLEEP | USBHS_UDIF_LPM_ACT |
                                              USBHS_UDIF_FIFO_OV | USBHS_UDIF_RX_SOF));
    }
}

static void usbhs_init(void)
{
    s_dev_addr = 0u;
    s_dev_cfg  = 0u;
    memset(s_last_rsp, 0, sizeof(s_last_rsp));

    R8_USBHS_PLL_CTRL = USBHS_PLL_EN;
    R16_PIN_CONFIG   |= RB_PIN_USB2_EN;

    R8_USB2_CTRL      = USBHS_UD_RST_LINK | USBHS_UD_PHY_SUSPENDM;
    R8_USB2_DEV_AD    = 0u;
    R8_USB2_INT_FG    = 0xFFu;
    R8_USB2_INT_EN    = 0u; /* polling modu */

    ep_reset_all(false);

    R8_USB2_BASE_MODE = USBHS_UD_SPEED_HIGH;
    R8_USB2_CTRL      = USBHS_UD_DEV_EN | USBHS_UD_DMA_EN | USBHS_UD_LPM_EN | USBHS_UD_PHY_SUSPENDM;
}

int main(void)
{
    iap_boot_decision_t dec;
    bool boot_pin;

    boot_pin = boot_pin_is_active();

    if (iap_boot_decide(&s_ch585_hal, BOOT_BOARD_ID, boot_pin, &dec) && !dec.stay_in_iap) {
        jump_to_app(dec.entry_addr);
    }

    iap_ctx_init(&s_iap, &s_ch585_hal, BOOT_BOARD_ID);
    usbhs_init();

    while (1) {
        usbhs_poll();
        if (s_iap.reboot_requested && !s_ep2_tx_busy && !s_ep2_tx_pending) {
            boot_delay_ms(20u);
            usbhs_deinit();
            boot_delay_ms(10u);
            boot_reset_execute();
        }
    }
}
