#include "usb_hs_hid.h"
#include "usb_hid_desc.h"
#include "usb_hid_queue.h"
#include "CH58x_common.h"
#include <string.h>

/*
 * CH585M USB 2.0 HS/FS Bilesik HID Surucusu (Adim 14).
 *
 * SDK'daki bilinen hatalardan arindirilmistir:
 *  - R16_PIN_CONFIG (GPIOAGPPCfg) kullanilir (SDK'nin R32_PIN_CONFIG hatasi yok).
 *  - R16_CLK_SYS_CFG degistirilmez (sistem saati sys_boot tarafindan yonetilir).
 *  - CH585SFR.h dogrudan registerlari kullanilir (SDK'daki 0x404090A0 adres hatasi yok).
 *  - EP0 durum makinesi ZLP, GET_REPORT, SET_REPORT, recipient ve STALL kurallarina uyumludur.
 *  - Unconfigured durumda yalnizca EP0 etkindir (USB 2.0 §9.1.1.4); EP1..4 SET_CONFIGURATION(1)
 *    ile etkinlestirilir.
 *
 * Not: ISR icinden Flash'taki usb_hid_desc_lookup / usb_hid_queue_* fonksiyonlari cagirilir
 * (normal XIP calismasinda guvenlidir; ileride Flash/EEPROM silme-yazma eklenirken USB2 IRQ
 * kapatilmalidir).
 */

typedef enum {
    EP0_STAGE_IDLE = 0,
    EP0_STAGE_DATA_IN,
    EP0_STAGE_STATUS_OUT,
    EP0_STAGE_DATA_OUT,
    EP0_STAGE_STATUS_IN
} ep0_stage_t;

/* 4-bayt hizali USBHS DMA tamponlari (CH585 SRAM 17-bit DMA adres araligi) */
static __attribute__((aligned(4))) uint8_t s_ep0_buf[USB_HID_EP0_MAX_PACKET];
static __attribute__((aligned(4))) uint8_t s_ep1_tx_buf[USB_HID_EP_KBD_SIZE];
static __attribute__((aligned(4))) uint8_t s_ep2_tx_buf[4]; /* 2 B rapor, 4 B hizali */
static __attribute__((aligned(4))) uint8_t s_ep3_tx_buf[USB_HID_EP_GP_SIZE];
static __attribute__((aligned(4))) uint8_t s_ep4_tx_buf[USB_HID_EP_VEN_SIZE];
static __attribute__((aligned(4))) uint8_t s_ep4_rx_buf[USB_HID_EP_VEN_SIZE];

/* EP0 durum degiskenleri */
static volatile ep0_stage_t s_ep0_stage;
static volatile uint8_t     s_setup_req_type;
static volatile uint8_t     s_setup_req_code;
static volatile uint16_t    s_setup_req_value;
static volatile uint16_t    s_setup_req_index;
static volatile uint16_t    s_setup_req_len;
static const uint8_t       *s_ep0_tx_ptr;
static volatile uint16_t    s_ep0_tx_rem;
static volatile bool        s_ep0_need_zlp;
static uint8_t              s_ep0_inline_buf[USB_HID_EP0_MAX_PACKET];
static uint8_t              s_ep0_rx_buf[USB_HID_EP_VEN_SIZE];
static volatile uint16_t    s_ep0_rx_expected;
static volatile uint16_t    s_ep0_rx_got;

/* Aygit ve HID sinif durumu */
static volatile bool     s_usb_started;
static volatile uint8_t  s_dev_addr;
static volatile uint8_t  s_dev_config;
static volatile uint32_t s_config_epoch;
static volatile bool     s_high_speed;
static volatile bool     s_suspended;
static volatile bool     s_remote_wakeup_en;
static volatile uint8_t  s_kbd_leds;
static volatile uint8_t  s_hid_idle[USB_HID_NUM_INTERFACES];
static volatile uint8_t  s_hid_protocol[USB_HID_NUM_INTERFACES];
static volatile bool     s_ep4_rx_paused;
static volatile uint32_t s_bus_reset_count;

/* Rapor kuyruk motoru (latest-wins EP1..3 + FIFO EP4 IN/OUT) */
static usb_hid_queue_t s_q;

static inline void fast_copy(uint8_t *dst, const uint8_t *src, uint16_t len)
{
    uint16_t i;
    for (i = 0u; i < len; i++) {
        dst[i] = src[i];
    }
}

/* Yalnizca USB2 kesmesini kilitle (SysTick ve ADC kesmeleri bloke edilmez; ic ice guvenli). */
static inline bool usb_irq_lock(void)
{
    bool was_enabled = (PFIC_GetStatusIRQ(USB2_DEVICE_IRQn) != 0u);
    if (was_enabled) {
        PFIC_DisableIRQ(USB2_DEVICE_IRQn);
    }
    __asm__ volatile("" ::: "memory");
    return was_enabled;
}

static inline void usb_irq_unlock(bool was_enabled)
{
    __asm__ volatile("" ::: "memory");
    if (was_enabled && s_usb_started) {
        PFIC_EnableIRQ(USB2_DEVICE_IRQn);
    }
}

static __HIGH_CODE void usbhs_endpoints_reset(bool enable_data_eps)
{
    unsigned i;

    usb_hid_queue_reset(&s_q);
    s_ep0_stage       = EP0_STAGE_IDLE;
    s_ep0_tx_ptr      = NULL;
    s_ep0_tx_rem      = 0u;
    s_ep0_need_zlp    = false;
    s_ep0_rx_expected = 0u;
    s_ep0_rx_got      = 0u;
    s_ep4_rx_paused   = false;

    for (i = 0u; i < USB_HID_NUM_INTERFACES; i++) {
        s_hid_idle[i]     = 0u;
        s_hid_protocol[i] = 1u; /* Report Protocol */
    }

    if (enable_data_eps) {
        R16_U2EP_TX_EN = RB_EP0_EN | RB_EP1_EN | RB_EP2_EN | RB_EP3_EN | RB_EP4_EN;
        R16_U2EP_RX_EN = RB_EP0_EN | RB_EP4_EN;
    } else {
        R16_U2EP_TX_EN = RB_EP0_EN;
        R16_U2EP_RX_EN = RB_EP0_EN;
    }
    R16_U2EP_T_TOG_AUTO = 0u;
    R16_U2EP_R_TOG_AUTO = 0u;

    R32_U2EP0_MAX_LEN = USB_HID_EP0_MAX_PACKET;
    R32_U2EP1_MAX_LEN = USB_HID_EP_KBD_SIZE;
    R32_U2EP2_MAX_LEN = USB_HID_EP_CON_SIZE;
    R32_U2EP3_MAX_LEN = USB_HID_EP_GP_SIZE;
    R32_U2EP4_MAX_LEN = USB_HID_EP_VEN_SIZE;

    R32_U2EP0_DMA    = (uint32_t)(uintptr_t)s_ep0_buf;
    R32_U2EP1_TX_DMA = (uint32_t)(uintptr_t)s_ep1_tx_buf;
    R32_U2EP2_TX_DMA = (uint32_t)(uintptr_t)s_ep2_tx_buf;
    R32_U2EP3_TX_DMA = (uint32_t)(uintptr_t)s_ep3_tx_buf;
    R32_U2EP4_TX_DMA = (uint32_t)(uintptr_t)s_ep4_tx_buf;
    R32_U2EP4_RX_DMA = (uint32_t)(uintptr_t)s_ep4_rx_buf;

    R16_U2EP0_T_LEN = 0u;
    R16_U2EP1_T_LEN = 0u;
    R16_U2EP2_T_LEN = 0u;
    R16_U2EP3_T_LEN = 0u;
    R16_U2EP4_T_LEN = 0u;

    R8_U2EP0_TX_CTRL = USBHS_UEP_T_TOG_DATA0 | USBHS_UEP_T_RES_NAK;
    R8_U2EP0_RX_CTRL = USBHS_UEP_R_TOG_DATA0 | USBHS_UEP_R_RES_ACK;

    R8_U2EP1_TX_CTRL = USBHS_UEP_T_TOG_DATA0 | USBHS_UEP_T_RES_NAK;
    R8_U2EP2_TX_CTRL = USBHS_UEP_T_TOG_DATA0 | USBHS_UEP_T_RES_NAK;
    R8_U2EP3_TX_CTRL = USBHS_UEP_T_TOG_DATA0 | USBHS_UEP_T_RES_NAK;
    R8_U2EP4_TX_CTRL = USBHS_UEP_T_TOG_DATA0 | USBHS_UEP_T_RES_NAK;
    R8_U2EP4_RX_CTRL = USBHS_UEP_R_TOG_DATA0 |
                       (enable_data_eps ? USBHS_UEP_R_RES_ACK : USBHS_UEP_R_RES_NAK);
}

static __HIGH_CODE void ep0_stall(void)
{
    s_ep0_stage    = EP0_STAGE_IDLE;
    s_ep0_tx_rem   = 0u;
    s_ep0_need_zlp = false;
    R8_U2EP0_TX_CTRL = USBHS_UEP_T_TOG_DATA1 | USBHS_UEP_T_RES_STALL;
    R8_U2EP0_RX_CTRL = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_STALL;
}

static __HIGH_CODE void ep0_send_status_in(void)
{
    s_ep0_stage      = EP0_STAGE_STATUS_IN;
    s_ep0_tx_rem     = 0u;
    s_ep0_need_zlp   = false;
    /* Once TX hazirla, en son RX_CTRL = NAK yazarak R_DONE temizle */
    R16_U2EP0_T_LEN  = 0u;
    R8_U2EP0_TX_CTRL = USBHS_UEP_T_TOG_DATA1 | USBHS_UEP_T_RES_ACK;
    R8_U2EP0_RX_CTRL = USBHS_UEP_R_RES_NAK;
}

static __HIGH_CODE void ep0_start_in(const uint8_t *data, uint16_t data_len, uint16_t req_len)
{
    uint16_t total;
    uint16_t chunk;

    /* USB 2.0 §8.5.3: wLength == 0 kontrol isteginde veri asamasi yoktur, dogrudan STATUS IN */
    if (req_len == 0u) {
        ep0_send_status_in();
        return;
    }

    total = (req_len < data_len) ? req_len : data_len;
    chunk = (total > USB_HID_EP0_MAX_PACKET) ? USB_HID_EP0_MAX_PACKET : total;

    s_ep0_need_zlp = (total < req_len) && (total > 0u) && ((total % USB_HID_EP0_MAX_PACKET) == 0u);

    if (chunk > 0u) {
        fast_copy(s_ep0_buf, data, chunk);
    }
    s_ep0_tx_ptr = data + chunk;
    s_ep0_tx_rem = (uint16_t)(total - chunk);
    s_ep0_stage  = EP0_STAGE_DATA_IN;

    /* Once TX kur, sonra RX_CTRL = NAK yazarak SETUP R_DONE bitini temizle */
    R16_U2EP0_T_LEN  = chunk;
    R8_U2EP0_TX_CTRL = USBHS_UEP_T_TOG_DATA1 | USBHS_UEP_T_RES_ACK;
    R8_U2EP0_RX_CTRL = USBHS_UEP_R_RES_NAK;
}

static __HIGH_CODE bool ep_halt_get(uint8_t ep_addr, bool *out_halted)
{
    switch (ep_addr) {
        case 0x00u:
        case 0x80u:
            *out_halted = false;
            return true;
        case USB_HID_EP_KBD_IN:
            if (s_dev_config == 0u) {
                return false;
            }
            *out_halted = ((R8_U2EP1_TX_CTRL & USBHS_UEP_T_RES_MASK) == USBHS_UEP_T_RES_STALL);
            return true;
        case USB_HID_EP_CON_IN:
            if (s_dev_config == 0u) {
                return false;
            }
            *out_halted = ((R8_U2EP2_TX_CTRL & USBHS_UEP_T_RES_MASK) == USBHS_UEP_T_RES_STALL);
            return true;
        case USB_HID_EP_GP_IN:
            if (s_dev_config == 0u) {
                return false;
            }
            *out_halted = ((R8_U2EP3_TX_CTRL & USBHS_UEP_T_RES_MASK) == USBHS_UEP_T_RES_STALL);
            return true;
        case USB_HID_EP_VEN_IN:
            if (s_dev_config == 0u) {
                return false;
            }
            *out_halted = ((R8_U2EP4_TX_CTRL & USBHS_UEP_T_RES_MASK) == USBHS_UEP_T_RES_STALL);
            return true;
        case USB_HID_EP_VEN_OUT:
            if (s_dev_config == 0u) {
                return false;
            }
            *out_halted = ((R8_U2EP4_RX_CTRL & USBHS_UEP_R_RES_MASK) == USBHS_UEP_R_RES_STALL);
            return true;
        default:
            return false;
    }
}

static __HIGH_CODE void ep_clear_halt_latest(usb_hid_latest_ch_t ch,
                                             uint8_t *dma_buf,
                                             volatile uint16_t *tlen_reg,
                                             volatile uint8_t *txctrl_reg)
{
    uint16_t next_len = 0u;
    if (usb_hid_queue_on_latest_done(&s_q, ch, dma_buf, &next_len)) {
        *tlen_reg   = next_len;
        *txctrl_reg = USBHS_UEP_T_TOG_DATA0 | USBHS_UEP_T_RES_ACK;
    } else {
        *tlen_reg   = 0u;
        *txctrl_reg = USBHS_UEP_T_TOG_DATA0 | USBHS_UEP_T_RES_NAK;
    }
}

static __HIGH_CODE bool ep_halt_set(uint8_t ep_addr, bool halt)
{
    if (s_dev_config == 0u) {
        return false;
    }

    switch (ep_addr) {
        case USB_HID_EP_KBD_IN:
            if (halt) {
                R8_U2EP1_TX_CTRL = (R8_U2EP1_TX_CTRL & USBHS_UEP_T_TOG_MASK) | USBHS_UEP_T_RES_STALL;
            } else {
                ep_clear_halt_latest(USB_HID_CH_KEYBOARD, s_ep1_tx_buf,
                                     &R16_U2EP1_T_LEN, &R8_U2EP1_TX_CTRL);
            }
            return true;

        case USB_HID_EP_CON_IN:
            if (halt) {
                R8_U2EP2_TX_CTRL = (R8_U2EP2_TX_CTRL & USBHS_UEP_T_TOG_MASK) | USBHS_UEP_T_RES_STALL;
            } else {
                ep_clear_halt_latest(USB_HID_CH_CONSUMER, s_ep2_tx_buf,
                                     &R16_U2EP2_T_LEN, &R8_U2EP2_TX_CTRL);
            }
            return true;

        case USB_HID_EP_GP_IN:
            if (halt) {
                R8_U2EP3_TX_CTRL = (R8_U2EP3_TX_CTRL & USBHS_UEP_T_TOG_MASK) | USBHS_UEP_T_RES_STALL;
            } else {
                ep_clear_halt_latest(USB_HID_CH_GAMEPAD, s_ep3_tx_buf,
                                     &R16_U2EP3_T_LEN, &R8_U2EP3_TX_CTRL);
            }
            return true;

        case USB_HID_EP_VEN_IN:
            if (halt) {
                R8_U2EP4_TX_CTRL = (R8_U2EP4_TX_CTRL & USBHS_UEP_T_TOG_MASK) | USBHS_UEP_T_RES_STALL;
            } else if (usb_hid_queue_vendor_tx_done(&s_q, s_ep4_tx_buf)) {
                /* Kuyrukta bekleyen paket varsa DATA0 ile hemen devam et (deadlock yok) */
                R16_U2EP4_T_LEN  = USB_HID_EP_VEN_SIZE;
                R8_U2EP4_TX_CTRL = USBHS_UEP_T_TOG_DATA0 | USBHS_UEP_T_RES_ACK;
            } else {
                R16_U2EP4_T_LEN  = 0u;
                R8_U2EP4_TX_CTRL = USBHS_UEP_T_TOG_DATA0 | USBHS_UEP_T_RES_NAK;
            }
            return true;

        case USB_HID_EP_VEN_OUT:
            if (halt) {
                R8_U2EP4_RX_CTRL = (R8_U2EP4_RX_CTRL & USBHS_UEP_R_TOG_MASK) | USBHS_UEP_R_RES_STALL;
            } else {
                bool has_space = usb_hid_queue_vendor_rx_has_space(&s_q);
                s_ep4_rx_paused = !has_space;
                R8_U2EP4_RX_CTRL = USBHS_UEP_R_TOG_DATA0 |
                                   (has_space ? USBHS_UEP_R_RES_ACK : USBHS_UEP_R_RES_NAK);
            }
            return true;

        default:
            return false;
    }
}

static __HIGH_CODE void handle_ep0_setup(void)
{
    uint8_t  req_type  = s_ep0_buf[0];
    uint8_t  req_code  = s_ep0_buf[1];
    uint16_t req_value = (uint16_t)((uint16_t)s_ep0_buf[2] | ((uint16_t)s_ep0_buf[3] << 8));
    uint16_t req_index = (uint16_t)((uint16_t)s_ep0_buf[4] | ((uint16_t)s_ep0_buf[5] << 8));
    uint16_t req_len   = (uint16_t)((uint16_t)s_ep0_buf[6] | ((uint16_t)s_ep0_buf[7] << 8));
    uint8_t  type_kind = (uint8_t)(req_type & USB_REQ_TYP_MASK);
    uint8_t  recip     = (uint8_t)(req_type & USB_REQ_RECIP_MASK);

    s_setup_req_type  = req_type;
    s_setup_req_code  = req_code;
    s_setup_req_value = req_value;
    s_setup_req_index = req_index;
    s_setup_req_len   = req_len;

    if (type_kind == USB_REQ_TYP_CLASS) {
        if (recip != USB_REQ_RECIP_INTERF || req_index >= USB_HID_NUM_INTERFACES) {
            ep0_stall();
            return;
        }
        switch (req_code) {
            case HID_GET_REPORT: {
                uint16_t rlen = 0u;
                /* Yalnizca Input Report (type=1), Report ID 0 (Report ID kullanilmiyor) */
                if ((req_type & USB_REQ_TYP_IN) == 0u || req_value != 0x0100u ||
                    !usb_hid_queue_get_last(&s_q, (uint8_t)req_index, s_ep0_inline_buf, &rlen)) {
                    ep0_stall();
                    return;
                }
                ep0_start_in(s_ep0_inline_buf, rlen, req_len);
                return;
            }

            case HID_SET_REPORT:
                /* Yalnizca Output Report (type=2), Report ID 0 */
                if ((req_type & USB_REQ_TYP_IN) != 0u || req_value != 0x0200u) {
                    ep0_stall();
                    return;
                }
                if (req_len == 0u) {
                    ep0_send_status_in();
                    return;
                }
                if (req_len > sizeof(s_ep0_rx_buf)) {
                    ep0_stall();
                    return;
                }
                s_ep0_rx_expected = req_len;
                s_ep0_rx_got      = 0u;
                s_ep0_stage       = EP0_STAGE_DATA_OUT;
                R8_U2EP0_TX_CTRL  = USBHS_UEP_T_RES_NAK;
                R8_U2EP0_RX_CTRL  = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_ACK;
                return;

            case HID_GET_IDLE:
                if ((req_type & USB_REQ_TYP_IN) == 0u) {
                    ep0_stall();
                    return;
                }
                s_ep0_inline_buf[0] = s_hid_idle[req_index];
                ep0_start_in(s_ep0_inline_buf, 1u, req_len);
                return;

            case HID_SET_IDLE:
                if ((req_type & USB_REQ_TYP_IN) != 0u || req_len != 0u) {
                    ep0_stall();
                    return;
                }
                s_hid_idle[req_index] = (uint8_t)(req_value >> 8);
                ep0_send_status_in();
                return;

            case HID_GET_PROTOCOL:
                if ((req_type & USB_REQ_TYP_IN) == 0u) {
                    ep0_stall();
                    return;
                }
                s_ep0_inline_buf[0] = s_hid_protocol[req_index];
                ep0_start_in(s_ep0_inline_buf, 1u, req_len);
                return;

            case HID_SET_PROTOCOL:
                /* Non-boot HID aygiti: yalnizca Report Protocol (1) kabul edilir */
                if ((req_type & USB_REQ_TYP_IN) != 0u || req_len != 0u || (req_value & 0xFFu) != 1u) {
                    ep0_stall();
                    return;
                }
                s_hid_protocol[req_index] = 1u;
                ep0_send_status_in();
                return;

            default:
                ep0_stall();
                return;
        }
    }

    if (type_kind != USB_REQ_TYP_STANDARD) {
        ep0_stall();
        return;
    }

    /* Standart USB 2.0 istekleri */
    switch (req_code) {
        case USB_GET_DESCRIPTOR: {
            const uint8_t *ptr = NULL;
            uint16_t dlen = 0u;
            uint8_t dtype = (uint8_t)(req_value >> 8);
            uint8_t didx  = (uint8_t)(req_value & 0xFFu);

            if ((req_type & USB_REQ_TYP_IN) == 0u) {
                ep0_stall();
                return;
            }

            /* USB 2.0 §9.4.3 & HID 1.11 §7.1.1 alici (recipient) ve wIndex denetimi */
            if (dtype == USB_DT_HID || dtype == USB_DT_HID_REPORT) {
                if (recip != USB_REQ_RECIP_INTERF) {
                    ep0_stall();
                    return;
                }
            } else {
                if (recip != USB_REQ_RECIP_DEVICE) {
                    ep0_stall();
                    return;
                }
                if (dtype != USB_DT_STRING && req_index != 0u) {
                    ep0_stall();
                    return;
                }
            }

            /* Guncel hizi donanimdan tazele (HS chirp sonrasi) */
            s_high_speed = (R8_USB2_MIS_ST & USBHS_UDMS_HS_MOD) != 0u;

            if (!usb_hid_desc_lookup(dtype, didx, req_index, s_high_speed, &ptr, &dlen)) {
                ep0_stall();
                return;
            }
            ep0_start_in(ptr, dlen, req_len);
            return;
        }

        case USB_SET_ADDRESS:
            if (recip != USB_REQ_RECIP_DEVICE || (req_type & USB_REQ_TYP_IN) != 0u ||
                req_value > 127u || req_index != 0u || req_len != 0u) {
                ep0_stall();
                return;
            }
            s_dev_addr = (uint8_t)(req_value & 0x7Fu);
            ep0_send_status_in();
            return;

        case USB_GET_CONFIGURATION:
            if (recip != USB_REQ_RECIP_DEVICE || (req_type & USB_REQ_TYP_IN) == 0u) {
                ep0_stall();
                return;
            }
            s_ep0_inline_buf[0] = s_dev_config;
            ep0_start_in(s_ep0_inline_buf, 1u, req_len);
            return;

        case USB_SET_CONFIGURATION: {
            uint8_t cfg = (uint8_t)(req_value & 0xFFu);
            if (recip != USB_REQ_RECIP_DEVICE || (req_type & USB_REQ_TYP_IN) != 0u ||
                req_index != 0u || req_len != 0u || (cfg != 0u && cfg != 1u)) {
                ep0_stall();
                return;
            }
            s_high_speed = (R8_USB2_MIS_ST & USBHS_UDMS_HS_MOD) != 0u;
            s_dev_config = cfg;
            if (cfg == 1u) {
                s_config_epoch++;
            }
            usbhs_endpoints_reset(cfg == 1u);
            ep0_send_status_in();
            return;
        }

        case USB_GET_INTERFACE:
            if (recip != USB_REQ_RECIP_INTERF || (req_type & USB_REQ_TYP_IN) == 0u ||
                s_dev_config == 0u || req_index >= USB_HID_NUM_INTERFACES) {
                ep0_stall();
                return;
            }
            s_ep0_inline_buf[0] = 0u;
            ep0_start_in(s_ep0_inline_buf, 1u, req_len);
            return;

        case USB_SET_INTERFACE:
            if (recip != USB_REQ_RECIP_INTERF || (req_type & USB_REQ_TYP_IN) != 0u ||
                s_dev_config == 0u || req_index >= USB_HID_NUM_INTERFACES ||
                req_value != 0u || req_len != 0u) {
                ep0_stall();
                return;
            }
            ep0_send_status_in();
            return;

        case USB_GET_STATUS:
            if ((req_type & USB_REQ_TYP_IN) == 0u) {
                ep0_stall();
                return;
            }
            s_ep0_inline_buf[0] = 0u;
            s_ep0_inline_buf[1] = 0u;
            if (recip == USB_REQ_RECIP_DEVICE) {
                if (s_remote_wakeup_en) {
                    s_ep0_inline_buf[0] = 0x02u;
                }
            } else if (recip == USB_REQ_RECIP_INTERF) {
                if (s_dev_config == 0u || req_index >= USB_HID_NUM_INTERFACES) {
                    ep0_stall();
                    return;
                }
            } else if (recip == USB_REQ_RECIP_ENDP) {
                bool halted = false;
                if (!ep_halt_get((uint8_t)(req_index & 0xFFu), &halted)) {
                    ep0_stall();
                    return;
                }
                s_ep0_inline_buf[0] = halted ? 0x01u : 0x00u;
            } else {
                ep0_stall();
                return;
            }
            ep0_start_in(s_ep0_inline_buf, 2u, req_len);
            return;

        case USB_CLEAR_FEATURE:
            if ((req_type & USB_REQ_TYP_IN) != 0u || req_len != 0u) {
                ep0_stall();
                return;
            }
            if (recip == USB_REQ_RECIP_DEVICE && (req_value & 0xFFu) == USB_REQ_FEAT_REMOTE_WAKEUP) {
                s_remote_wakeup_en = false;
                ep0_send_status_in();
                return;
            }
            if (recip == USB_REQ_RECIP_ENDP && (req_value & 0xFFu) == USB_REQ_FEAT_ENDP_HALT) {
                if (!ep_halt_set((uint8_t)(req_index & 0xFFu), false)) {
                    ep0_stall();
                    return;
                }
                ep0_send_status_in();
                return;
            }
            ep0_stall();
            return;

        case USB_SET_FEATURE:
            if ((req_type & USB_REQ_TYP_IN) != 0u || req_len != 0u) {
                ep0_stall();
                return;
            }
            if (recip == USB_REQ_RECIP_DEVICE && (req_value & 0xFFu) == USB_REQ_FEAT_REMOTE_WAKEUP) {
                s_remote_wakeup_en = true;
                ep0_send_status_in();
                return;
            }
            if (recip == USB_REQ_RECIP_ENDP && (req_value & 0xFFu) == USB_REQ_FEAT_ENDP_HALT) {
                if (!ep_halt_set((uint8_t)(req_index & 0xFFu), true)) {
                    ep0_stall();
                    return;
                }
                ep0_send_status_in();
                return;
            }
            ep0_stall();
            return;

        default:
            ep0_stall();
            return;
    }
}

static __HIGH_CODE void handle_ep0_out(void)
{
    uint16_t rx_len = R16_U2EP0_RX_LEN;

    if (s_ep0_stage == EP0_STAGE_STATUS_OUT) {
        s_ep0_stage      = EP0_STAGE_IDLE;
        R8_U2EP0_TX_CTRL = USBHS_UEP_T_RES_NAK;
        R8_U2EP0_RX_CTRL = USBHS_UEP_R_RES_NAK;
        return;
    }

    if (s_ep0_stage == EP0_STAGE_DATA_OUT) {
        uint16_t space = (uint16_t)(sizeof(s_ep0_rx_buf) - s_ep0_rx_got);
        uint16_t take  = (rx_len < space) ? rx_len : space;

        if (take > 0u) {
            fast_copy(s_ep0_rx_buf + s_ep0_rx_got, s_ep0_buf, take);
            s_ep0_rx_got = (uint16_t)(s_ep0_rx_got + take);
        }

        if (s_ep0_rx_got >= s_ep0_rx_expected || rx_len < USB_HID_EP0_MAX_PACKET) {
            if ((s_setup_req_type & USB_REQ_TYP_MASK) == USB_REQ_TYP_CLASS &&
                s_setup_req_code == HID_SET_REPORT) {
                if (s_setup_req_index == USB_HID_IF_KEYBOARD && s_ep0_rx_got >= 1u) {
                    s_kbd_leds = s_ep0_rx_buf[0];
                } else if (s_setup_req_index == USB_HID_IF_VENDOR && s_ep0_rx_got > 0u) {
                    (void)usb_hid_queue_vendor_rx_push(&s_q, s_ep0_rx_buf, s_ep0_rx_got);
                    /* Kuyruk dolduysa EP4 OUT'u da NAK'a cek (akis kontrolu) */
                    if (!usb_hid_queue_vendor_rx_has_space(&s_q) && s_dev_config != 0u) {
                        uint8_t ep4_ctrl = R8_U2EP4_RX_CTRL;
                        if ((ep4_ctrl & USBHS_UEP_R_RES_MASK) != USBHS_UEP_R_RES_STALL) {
                            s_ep4_rx_paused  = true;
                            R8_U2EP4_RX_CTRL = (ep4_ctrl & (uint8_t)~USBHS_UEP_R_RES_MASK) |
                                               USBHS_UEP_R_RES_NAK;
                        }
                    }
                }
            }
            ep0_send_status_in();
        } else {
            uint8_t next_tog = (R8_U2EP0_RX_CTRL ^ USBHS_UEP_R_TOG_DATA1) & USBHS_UEP_R_TOG_MASK;
            R8_U2EP0_RX_CTRL = next_tog | USBHS_UEP_R_RES_ACK;
        }
        return;
    }

    R8_U2EP0_RX_CTRL = USBHS_UEP_R_RES_NAK;
}

static __HIGH_CODE void handle_ep0_in(void)
{
    if (s_ep0_stage == EP0_STAGE_STATUS_IN) {
        if ((s_setup_req_type & USB_REQ_TYP_MASK) == USB_REQ_TYP_STANDARD &&
            s_setup_req_code == USB_SET_ADDRESS) {
            R8_USB2_DEV_AD = s_dev_addr;
        }
        s_ep0_stage      = EP0_STAGE_IDLE;
        R16_U2EP0_T_LEN  = 0u;
        R8_U2EP0_RX_CTRL = USBHS_UEP_R_RES_ACK;
        R8_U2EP0_TX_CTRL = USBHS_UEP_T_RES_NAK;
        return;
    }

    if (s_ep0_stage == EP0_STAGE_DATA_IN) {
        if (s_ep0_tx_rem > 0u || s_ep0_need_zlp) {
            uint16_t chunk = (s_ep0_tx_rem > USB_HID_EP0_MAX_PACKET)
                             ? USB_HID_EP0_MAX_PACKET : s_ep0_tx_rem;
            uint8_t next_tog = (R8_U2EP0_TX_CTRL ^ USBHS_UEP_T_TOG_DATA1) & USBHS_UEP_T_TOG_MASK;

            if (chunk > 0u) {
                fast_copy(s_ep0_buf, s_ep0_tx_ptr, chunk);
                s_ep0_tx_ptr += chunk;
                s_ep0_tx_rem  = (uint16_t)(s_ep0_tx_rem - chunk);
            } else {
                s_ep0_need_zlp = false;
            }
            R16_U2EP0_T_LEN  = chunk;
            R8_U2EP0_TX_CTRL = next_tog | USBHS_UEP_T_RES_ACK;
            return;
        }

        /* Veri asamasi bitti -> Host STATUS OUT (0 bayt) beklenir */
        s_ep0_stage      = EP0_STAGE_STATUS_OUT;
        R16_U2EP0_T_LEN  = 0u;
        R8_U2EP0_RX_CTRL = USBHS_UEP_R_TOG_DATA1 | USBHS_UEP_R_RES_ACK;
        R8_U2EP0_TX_CTRL = USBHS_UEP_T_RES_NAK;
        return;
    }

    R16_U2EP0_T_LEN  = 0u;
    R8_U2EP0_TX_CTRL = USBHS_UEP_T_RES_NAK;
}

static __HIGH_CODE void handle_ep_latest_in_done(usb_hid_latest_ch_t ch,
                                                 uint8_t *dma_buf,
                                                 volatile uint16_t *tlen_reg,
                                                 volatile uint8_t *txctrl_reg)
{
    uint8_t next_tog = (*txctrl_reg ^ USBHS_UEP_T_TOG_DATA1) & USBHS_UEP_T_TOG_MASK;
    uint16_t next_len = 0u;

    if (usb_hid_queue_on_latest_done(&s_q, ch, dma_buf, &next_len)) {
        *tlen_reg   = next_len;
        *txctrl_reg = next_tog | USBHS_UEP_T_RES_ACK;
    } else {
        *tlen_reg   = 0u;
        *txctrl_reg = next_tog | USBHS_UEP_T_RES_NAK;
    }
}

__INTERRUPT
__HIGH_CODE
void USB2_DEVICE_IRQHandler(void)
{
    uint8_t intflag = R8_USB2_INT_FG;
    uint8_t intst   = R8_USB2_INT_ST;

    /* 1. Bus Reset en yuksek oncelikli: eski durum ve transferleri sifirla */
    if (intflag & USBHS_UDIF_BUS_RST) {
        R8_USB2_INT_FG     = USBHS_UDIF_BUS_RST;
        s_dev_config       = 0u;
        s_dev_addr         = 0u;
        s_suspended        = false;
        s_remote_wakeup_en = false;
        s_kbd_leds         = 0u;
        s_high_speed       = (R8_USB2_MIS_ST & USBHS_UDMS_HS_MOD) != 0u;
        s_bus_reset_count++;

        R8_USB2_DEV_AD = 0u;
        usbhs_endpoints_reset(false);
        return;
    }

    /* 2. Transfer kesmesi (EP0..EP4 IN/OUT/SETUP) */
    if (intflag & USBHS_UDIF_TRANSFER) {
        uint8_t ep_num = (uint8_t)(intst & USBHS_UDIS_EP_ID_MASK);
        bool    is_in  = (intst & USBHS_UDIS_EP_DIR) != 0u;

        /* Aktif veri trafigi gorulduyse hat askida degildir */
        s_suspended = false;

        if (!is_in) {
            switch (ep_num) {
                case 0u:
                    /* Tum kollar R8_U2EP0_RX_CTRL'ye bit 7 = 0 (RW0) yazarak R_DONE temizler;
                     * ek &= ~DONE RMW yapilmaz (480 Mbps yeni SETUP/OUT yarisi onlenir). */
                    if (R8_U2EP0_RX_CTRL & USBHS_UEP_R_SETUP_IS) {
                        handle_ep0_setup();
                    } else {
                        handle_ep0_out();
                    }
                    break;

                case USB_HID_EP_VEN_NUM: {
                    uint8_t ctrl = R8_U2EP4_RX_CTRL;
                    if (ctrl & USBHS_UEP_R_TOG_MATCH) {
                        uint16_t rx_len = R16_U2EP4_RX_LEN;
                        uint8_t next_tog = (ctrl ^ USBHS_UEP_R_TOG_DATA1) & USBHS_UEP_R_TOG_MASK;
                        (void)usb_hid_queue_vendor_rx_push(&s_q, s_ep4_rx_buf, rx_len);
                        if (usb_hid_queue_vendor_rx_has_space(&s_q)) {
                            s_ep4_rx_paused  = false;
                            R8_U2EP4_RX_CTRL = next_tog | USBHS_UEP_R_RES_ACK;
                        } else {
                            s_ep4_rx_paused  = true;
                            R8_U2EP4_RX_CTRL = next_tog | USBHS_UEP_R_RES_NAK;
                        }
                    } else {
                        /* Yinelenen paket (toggle eslesmedi): veriyi atla, toggle koru */
                        R8_U2EP4_RX_CTRL = (ctrl & USBHS_UEP_R_TOG_MASK) | USBHS_UEP_R_RES_ACK;
                    }
                    break;
                }

                default:
                    break;
            }
        } else {
            switch (ep_num) {
                case 0u:
                    /* Tum kollar R8_U2EP0_TX_CTRL'ye bit 7 = 0 (RW0) yazarak T_DONE temizler */
                    handle_ep0_in();
                    break;

                case USB_HID_EP_KBD_NUM:
                    handle_ep_latest_in_done(USB_HID_CH_KEYBOARD, s_ep1_tx_buf,
                                             &R16_U2EP1_T_LEN, &R8_U2EP1_TX_CTRL);
                    break;

                case USB_HID_EP_CON_NUM:
                    handle_ep_latest_in_done(USB_HID_CH_CONSUMER, s_ep2_tx_buf,
                                             &R16_U2EP2_T_LEN, &R8_U2EP2_TX_CTRL);
                    break;

                case USB_HID_EP_GP_NUM:
                    handle_ep_latest_in_done(USB_HID_CH_GAMEPAD, s_ep3_tx_buf,
                                             &R16_U2EP3_T_LEN, &R8_U2EP3_TX_CTRL);
                    break;

                case USB_HID_EP_VEN_NUM: {
                    uint8_t next_tog = (R8_U2EP4_TX_CTRL ^ USBHS_UEP_T_TOG_DATA1) & USBHS_UEP_T_TOG_MASK;
                    if (usb_hid_queue_vendor_tx_done(&s_q, s_ep4_tx_buf)) {
                        R16_U2EP4_T_LEN  = USB_HID_EP_VEN_SIZE;
                        R8_U2EP4_TX_CTRL = next_tog | USBHS_UEP_T_RES_ACK;
                    } else {
                        R16_U2EP4_T_LEN  = 0u;
                        R8_U2EP4_TX_CTRL = next_tog | USBHS_UEP_T_RES_NAK;
                    }
                    break;
                }

                default:
                    break;
            }
        }
    }

    /* 3. Diger olay bayraklari: ONCE RW1 bayragi temizle, SONRA MIS_ST oku (gecis kacirma onlemi) */
    if (intflag & USBHS_UDIF_LINK_RDY) {
        R8_USB2_INT_FG = USBHS_UDIF_LINK_RDY;
        s_high_speed   = (R8_USB2_MIS_ST & USBHS_UDMS_HS_MOD) != 0u;
    }

    if (intflag & USBHS_UDIF_SUSPEND) {
        R8_USB2_INT_FG = USBHS_UDIF_SUSPEND;
        s_suspended    = (R8_USB2_MIS_ST & USBHS_UDMS_SUSPEND) != 0u;
    }

    if (intflag & (USBHS_UDIF_BUS_SLEEP | USBHS_UDIF_LPM_ACT | USBHS_UDIF_FIFO_OV | USBHS_UDIF_RX_SOF)) {
        R8_USB2_INT_FG = (uint8_t)(intflag & (USBHS_UDIF_BUS_SLEEP | USBHS_UDIF_LPM_ACT |
                                              USBHS_UDIF_FIFO_OV | USBHS_UDIF_RX_SOF));
    }
}

void usb_hs_hid_init(void)
{
    if (s_usb_started) {
        return;
    }

    PFIC_DisableIRQ(USB2_DEVICE_IRQn);

    s_dev_addr         = 0u;
    s_dev_config       = 0u;
    s_config_epoch     = 0u;
    s_high_speed       = false;
    s_suspended        = false;
    s_remote_wakeup_en = false;
    s_kbd_leds         = 0u;
    s_bus_reset_count  = 0u;

    /* 1. USBHS PHY 480 MHz PLL ve PB12/PB13 (U2D-/U2D+) pinlerini etkinlestir */
    R8_USBHS_PLL_CTRL = USBHS_PLL_EN;
    GPIOAGPPCfg(ENABLE, RB_PIN_USB2_EN);

    /* 2. Baglanti katmanini sifirla ve kesmeleri ac */
    R8_USB2_CTRL   = USBHS_UD_RST_LINK | USBHS_UD_PHY_SUSPENDM;
    R8_USB2_DEV_AD = 0u;
    R8_USB2_INT_FG = 0xFFu;
    R8_USB2_INT_EN = USBHS_UDIE_BUS_RST | USBHS_UDIE_SUSPEND | USBHS_UDIE_BUS_SLEEP |
                     USBHS_UDIE_LPM_ACT | USBHS_UDIE_TRANSFER | USBHS_UDIE_LINK_RDY;

    /* 3. Baslangicta yalnizca EP0 etkin (EP1..4 SET_CONFIGURATION(1) ile acilir) */
    usbhs_endpoints_reset(false);

    /* 4. HS hiz hedefiyle aygiti baslat (host sadece FS ise donanim FS'ye duser) */
    R8_USB2_BASE_MODE = USBHS_UD_SPEED_HIGH;
    R8_USB2_CTRL      = USBHS_UD_DEV_EN | USBHS_UD_DMA_EN | USBHS_UD_LPM_EN | USBHS_UD_PHY_SUSPENDM;

    s_usb_started = true;
    PFIC_ClearPendingIRQ(USB2_DEVICE_IRQn);
    PFIC_EnableIRQ(USB2_DEVICE_IRQn);
}

void usb_hs_hid_deinit(void)
{
    if (!s_usb_started) {
        return;
    }

    PFIC_DisableIRQ(USB2_DEVICE_IRQn);
    s_usb_started = false;

    R8_USB2_INT_EN = 0u;
    R8_USB2_CTRL   = USBHS_UD_RST_SIE | USBHS_UD_RST_LINK;
    R8_USB2_CTRL   = 0u;
    R8_USB2_INT_FG = 0xFFu;

    /* R16_PIN_CONFIG uzerinden yalnizca PB12/PB13 USBHS'yi kapat (sistem saatine dokunma!) */
    GPIOAGPPCfg(DISABLE, RB_PIN_USB2_EN);
    R8_USBHS_PLL_CTRL &= (uint8_t)~USBHS_PLL_EN;

    s_dev_addr         = 0u;
    s_dev_config       = 0u;
    s_high_speed       = false;
    s_suspended        = false;
    s_remote_wakeup_en = false;
    s_kbd_leds         = 0u;
    usb_hid_queue_reset(&s_q);
}

bool usb_hs_hid_is_started(void)
{
    return s_usb_started;
}

bool usb_hs_hid_is_configured(void)
{
    return s_usb_started && (s_dev_config != 0u);
}

bool usb_hs_hid_is_high_speed(void)
{
    return s_usb_started && s_high_speed;
}

bool usb_hs_hid_is_suspended(void)
{
    return s_usb_started && s_suspended;
}

uint32_t usb_hs_hid_config_epoch(void)
{
    return s_config_epoch;
}

uint8_t usb_hs_hid_get_kbd_leds(void)
{
    return s_kbd_leds;
}

void usb_hs_hid_get_status(usb_hs_hid_status_t *out)
{
    bool lock;
    if (!out) {
        return;
    }
    lock = usb_irq_lock();
    out->started           = s_usb_started;
    out->configured        = s_usb_started && (s_dev_config != 0u);
    out->high_speed        = s_usb_started && s_high_speed;
    out->suspended         = s_usb_started && s_suspended;
    out->remote_wakeup_en  = s_remote_wakeup_en;
    out->kbd_leds          = s_kbd_leds;
    out->config_epoch      = s_config_epoch;
    out->bus_reset_count   = s_bus_reset_count;
    out->vendor_tx_dropped = s_q.ven_tx_dropped;
    out->vendor_rx_dropped = s_q.ven_rx_dropped;
    usb_irq_unlock(lock);
}

bool usb_hs_hid_send_remote_wakeup(void)
{
    bool lock;
    bool ok = false;

    if (!s_usb_started) {
        return false;
    }
    lock = usb_irq_lock();
    if (s_usb_started && s_suspended && s_remote_wakeup_en) {
        R8_USB2_WAKE_CTRL |= USBHS_UD_UD_REMOTE_WKUP;
        ok = true;
    }
    usb_irq_unlock(lock);
    return ok;
}

static bool send_latest_ep(usb_hid_latest_ch_t ch,
                           const uint8_t *report,
                           uint16_t len,
                           uint8_t *dma_buf,
                           volatile uint16_t *tlen_reg,
                           volatile uint8_t *txctrl_reg)
{
    bool lock;
    bool start_now = false;
    bool ok = false;

    if (!report || !s_usb_started || s_dev_config == 0u || s_suspended) {
        return false;
    }

    lock = usb_irq_lock();
    if (s_usb_started && s_dev_config != 0u && !s_suspended &&
        ((*txctrl_reg & USBHS_UEP_T_RES_MASK) != USBHS_UEP_T_RES_STALL)) {
        ok = usb_hid_queue_submit_latest(&s_q, ch, report, len, dma_buf, &start_now);
        if (ok && start_now) {
            *tlen_reg   = len;
            *txctrl_reg = (*txctrl_reg & USBHS_UEP_T_TOG_MASK) | USBHS_UEP_T_RES_ACK;
        }
    }
    usb_irq_unlock(lock);
    return ok;
}

bool usb_hs_hid_send_keyboard(const uint8_t report[PROTO_HID_KEYBOARD_SIZE])
{
    return send_latest_ep(USB_HID_CH_KEYBOARD, report, PROTO_HID_KEYBOARD_SIZE,
                          s_ep1_tx_buf, &R16_U2EP1_T_LEN, &R8_U2EP1_TX_CTRL);
}

bool usb_hs_hid_send_consumer(const uint8_t report[PROTO_HID_CONSUMER_SIZE])
{
    return send_latest_ep(USB_HID_CH_CONSUMER, report, PROTO_HID_CONSUMER_SIZE,
                          s_ep2_tx_buf, &R16_U2EP2_T_LEN, &R8_U2EP2_TX_CTRL);
}

bool usb_hs_hid_send_gamepad(const uint8_t report[PROTO_HID_GAMEPAD_SIZE])
{
    return send_latest_ep(USB_HID_CH_GAMEPAD, report, PROTO_HID_GAMEPAD_SIZE,
                          s_ep3_tx_buf, &R16_U2EP3_T_LEN, &R8_U2EP3_TX_CTRL);
}

bool usb_hs_hid_send_vendor(const uint8_t pkt[PROTO_HID_VENDOR_SIZE])
{
    bool lock;
    bool start_now = false;
    bool ok = false;

    if (!pkt || !s_usb_started || s_dev_config == 0u || s_suspended) {
        return false;
    }

    lock = usb_irq_lock();
    if (s_usb_started && s_dev_config != 0u && !s_suspended &&
        ((R8_U2EP4_TX_CTRL & USBHS_UEP_T_RES_MASK) != USBHS_UEP_T_RES_STALL)) {
        ok = usb_hid_queue_vendor_tx_push(&s_q, pkt, s_ep4_tx_buf, &start_now);
        if (ok && start_now) {
            R16_U2EP4_T_LEN  = USB_HID_EP_VEN_SIZE;
            R8_U2EP4_TX_CTRL = (R8_U2EP4_TX_CTRL & USBHS_UEP_T_TOG_MASK) | USBHS_UEP_T_RES_ACK;
        }
    }
    usb_irq_unlock(lock);
    return ok;
}

unsigned usb_hs_hid_vendor_tx_free(void)
{
    bool lock;
    unsigned free_slots;

    if (!s_usb_started || s_dev_config == 0u) {
        return 0u;
    }
    lock = usb_irq_lock();
    free_slots = usb_hid_queue_vendor_tx_free(&s_q);
    usb_irq_unlock(lock);
    return free_slots;
}

bool usb_hs_hid_recv_vendor(uint8_t out[PROTO_HID_VENDOR_SIZE])
{
    bool lock;
    bool got;

    if (!out || !s_usb_started) {
        return false;
    }

    lock = usb_irq_lock();
    got = usb_hid_queue_vendor_rx_pop(&s_q, out);
    if (got && s_ep4_rx_paused && usb_hid_queue_vendor_rx_has_space(&s_q)) {
        if ((R8_U2EP4_RX_CTRL & USBHS_UEP_R_RES_MASK) != USBHS_UEP_R_RES_STALL) {
            R8_U2EP4_RX_CTRL = (R8_U2EP4_RX_CTRL & USBHS_UEP_R_TOG_MASK) | USBHS_UEP_R_RES_ACK;
            s_ep4_rx_paused  = false;
        }
    }
    usb_irq_unlock(lock);
    return got;
}
