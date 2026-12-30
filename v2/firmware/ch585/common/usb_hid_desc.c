#include "usb_hid_desc.h"

#define U16_LO(v) ((uint8_t)((v) & 0xFFu))
#define U16_HI(v) ((uint8_t)(((v) >> 8) & 0xFFu))

#define RDESC_KBD_LEN ((uint16_t)sizeof(proto_hid_keyboard_descriptor))
#define RDESC_CON_LEN ((uint16_t)sizeof(proto_hid_consumer_descriptor))
#define RDESC_GP_LEN  ((uint16_t)sizeof(proto_hid_gamepad_descriptor))
#define RDESC_VEN_LEN ((uint16_t)sizeof(proto_hid_vendor_descriptor))

/* Device Descriptor (18 B, USB 2.00) */
static const uint8_t s_dev_desc[18] = {
    18u,                            /* bLength */
    USB_DT_DEVICE,                  /* bDescriptorType */
    0x00u, 0x02u,                   /* bcdUSB = 2.00 */
    0x00u,                          /* bDeviceClass: arayuz basina */
    0x00u,                          /* bDeviceSubClass */
    0x00u,                          /* bDeviceProtocol */
    USB_HID_EP0_MAX_PACKET,         /* bMaxPacketSize0 = 64 */
    U16_LO(USB_HID_VID),
    U16_HI(USB_HID_VID),
    U16_LO(USB_HID_PID_ACTIVE),
    U16_HI(USB_HID_PID_ACTIVE),
    U16_LO(USB_HID_BCD_DEVICE),
    U16_HI(USB_HID_BCD_DEVICE),
    USB_STR_IDX_MANU,               /* iManufacturer */
    USB_STR_IDX_PROD,               /* iProduct */
    USB_STR_IDX_SERIAL,             /* iSerialNumber */
    0x01u                           /* bNumConfigurations = 1 */
};

/* Device Qualifier Descriptor (10 B, USB 2.0 §9.6.2) */
static const uint8_t s_dev_qualifier[10] = {
    10u,                            /* bLength */
    USB_DT_DEVICE_QUALIFIER,        /* bDescriptorType */
    0x00u, 0x02u,                   /* bcdUSB = 2.00 */
    0x00u,                          /* bDeviceClass */
    0x00u,                          /* bDeviceSubClass */
    0x00u,                          /* bDeviceProtocol */
    USB_HID_EP0_MAX_PACKET,         /* bMaxPacketSize0 = 64 */
    0x01u,                          /* bNumConfigurations = 1 */
    0x00u                           /* bReserved */
};

/* Konfigurasyon govdesini (HS/FS + normal/other-speed) tek sablondan uret */
#define DEFINE_CONFIG_DESC(DESC_TYPE, BINT)                                             \
    {                                                                                   \
        /* Configuration Descriptor (9 B, ofset 0) */                                   \
        9u, (DESC_TYPE),                                                                \
        U16_LO(USB_HID_CONFIG_TOTAL_LEN), U16_HI(USB_HID_CONFIG_TOTAL_LEN),             \
        USB_HID_NUM_INTERFACES,                                                         \
        0x01u,                          /* bConfigurationValue */                       \
        0x00u,                          /* iConfiguration */                            \
        USB_HID_CFG_BM_ATTRIBUTES,      /* Bus Powered + Remote Wakeup */               \
        USB_HID_CFG_MAX_POWER_500MA,    /* 500 mA */                                    \
                                                                                        \
        /* IF 0: NKRO Keyboard (ofset 9) — Boot degil (SubClass=0, Protocol=0) */       \
        9u, USB_DT_INTERFACE,                                                           \
        USB_HID_IF_KEYBOARD, 0x00u, 0x01u,                                              \
        0x03u, 0x00u, 0x00u, USB_STR_IDX_IF_KBD,                                        \
                                                                                        \
        /* HID Descriptor IF 0 (ofset 18) */                                            \
        9u, USB_DT_HID,                                                                 \
        0x11u, 0x01u,                   /* bcdHID = 1.11 */                             \
        0x00u, 0x01u,                   /* bCountryCode=0, bNumDescriptors=1 */         \
        USB_DT_HID_REPORT,                                                              \
        U16_LO(RDESC_KBD_LEN), U16_HI(RDESC_KBD_LEN),                                   \
                                                                                        \
        /* EP1 IN (ofset 27): Interrupt, 16 B */                                        \
        7u, USB_DT_ENDPOINT,                                                            \
        USB_HID_EP_KBD_IN, 0x03u,                                                       \
        U16_LO(USB_HID_EP_KBD_SIZE), U16_HI(USB_HID_EP_KBD_SIZE),                       \
        (BINT),                                                                         \
                                                                                        \
        /* IF 1: Consumer Control (ofset 34) */                                         \
        9u, USB_DT_INTERFACE,                                                           \
        USB_HID_IF_CONSUMER, 0x00u, 0x01u,                                              \
        0x03u, 0x00u, 0x00u, USB_STR_IDX_IF_CON,                                        \
                                                                                        \
        /* HID Descriptor IF 1 (ofset 43) */                                            \
        9u, USB_DT_HID,                                                                 \
        0x11u, 0x01u,                                                                   \
        0x00u, 0x01u,                                                                   \
        USB_DT_HID_REPORT,                                                              \
        U16_LO(RDESC_CON_LEN), U16_HI(RDESC_CON_LEN),                                   \
                                                                                        \
        /* EP2 IN (ofset 52): Interrupt, 2 B */                                         \
        7u, USB_DT_ENDPOINT,                                                            \
        USB_HID_EP_CON_IN, 0x03u,                                                       \
        U16_LO(USB_HID_EP_CON_SIZE), U16_HI(USB_HID_EP_CON_SIZE),                       \
        (BINT),                                                                         \
                                                                                        \
        /* IF 2: Gamepad (ofset 59) */                                                  \
        9u, USB_DT_INTERFACE,                                                           \
        USB_HID_IF_GAMEPAD, 0x00u, 0x01u,                                               \
        0x03u, 0x00u, 0x00u, USB_STR_IDX_IF_GP,                                         \
                                                                                        \
        /* HID Descriptor IF 2 (ofset 68) */                                            \
        9u, USB_DT_HID,                                                                 \
        0x11u, 0x01u,                                                                   \
        0x00u, 0x01u,                                                                   \
        USB_DT_HID_REPORT,                                                              \
        U16_LO(RDESC_GP_LEN), U16_HI(RDESC_GP_LEN),                                     \
                                                                                        \
        /* EP3 IN (ofset 77): Interrupt, 8 B */                                         \
        7u, USB_DT_ENDPOINT,                                                            \
        USB_HID_EP_GP_IN, 0x03u,                                                        \
        U16_LO(USB_HID_EP_GP_SIZE), U16_HI(USB_HID_EP_GP_SIZE),                         \
        (BINT),                                                                         \
                                                                                        \
        /* IF 3: Vendor / Raw HID (ofset 84) */                                         \
        9u, USB_DT_INTERFACE,                                                           \
        USB_HID_IF_VENDOR, 0x00u, 0x02u,                                                \
        0x03u, 0x00u, 0x00u, USB_STR_IDX_IF_VEN,                                        \
                                                                                        \
        /* HID Descriptor IF 3 (ofset 93) */                                            \
        9u, USB_DT_HID,                                                                 \
        0x11u, 0x01u,                                                                   \
        0x00u, 0x01u,                                                                   \
        USB_DT_HID_REPORT,                                                              \
        U16_LO(RDESC_VEN_LEN), U16_HI(RDESC_VEN_LEN),                                   \
                                                                                        \
        /* EP4 IN (ofset 102): Interrupt, 64 B */                                       \
        7u, USB_DT_ENDPOINT,                                                            \
        USB_HID_EP_VEN_IN, 0x03u,                                                       \
        U16_LO(USB_HID_EP_VEN_SIZE), U16_HI(USB_HID_EP_VEN_SIZE),                       \
        (BINT),                                                                         \
                                                                                        \
        /* EP4 OUT (ofset 109): Interrupt, 64 B */                                      \
        7u, USB_DT_ENDPOINT,                                                            \
        USB_HID_EP_VEN_OUT, 0x03u,                                                      \
        U16_LO(USB_HID_EP_VEN_SIZE), U16_HI(USB_HID_EP_VEN_SIZE),                       \
        (BINT)                                                                          \
    }

static const uint8_t s_cfg_desc_hs[] = DEFINE_CONFIG_DESC(USB_DT_CONFIG, USB_HID_HS_BINTERVAL);
static const uint8_t s_cfg_desc_fs[] = DEFINE_CONFIG_DESC(USB_DT_CONFIG, USB_HID_FS_BINTERVAL);
static const uint8_t s_osc_desc_fs[] = DEFINE_CONFIG_DESC(USB_DT_OTHER_SPEED_CONFIG, USB_HID_FS_BINTERVAL);
static const uint8_t s_osc_desc_hs[] = DEFINE_CONFIG_DESC(USB_DT_OTHER_SPEED_CONFIG, USB_HID_HS_BINTERVAL);

/* Derleme zamani boyut ve ofset guvencesi */
typedef char check_cfg_hs_len[(sizeof(s_cfg_desc_hs) == USB_HID_CONFIG_TOTAL_LEN) ? 1 : -1];
typedef char check_cfg_fs_len[(sizeof(s_cfg_desc_fs) == USB_HID_CONFIG_TOTAL_LEN) ? 1 : -1];
typedef char check_osc_fs_len[(sizeof(s_osc_desc_fs) == USB_HID_CONFIG_TOTAL_LEN) ? 1 : -1];
typedef char check_osc_hs_len[(sizeof(s_osc_desc_hs) == USB_HID_CONFIG_TOTAL_LEN) ? 1 : -1];

/* String Descriptors (UTF-16LE) */
static const uint8_t s_str_lang[] = {
    4u, USB_DT_STRING, 0x09u, 0x04u /* EN-US */
};

static const uint8_t s_str_manu[] = {
    24u, USB_DT_STRING,
    'W', 0, 'i', 0, 'r', 0, 'e', 0, 'l', 0, 'e', 0, 's', 0, 's', 0,
    ' ', 0, 'H', 0, 'E', 0
};

#ifdef BOARD_IS_DONGLE
static const uint8_t s_str_prod[] = {
    38u, USB_DT_STRING,
    'M', 0, 'a', 0, 'c', 0, 'r', 0, 'o', 0, 'p', 0, 'a', 0, 'd', 0,
    ' ', 0, 'v', 0, '2', 0, ' ', 0, 'D', 0, 'o', 0, 'n', 0, 'g', 0,
    'l', 0, 'e', 0
};
#else
static const uint8_t s_str_prod[] = {
    24u, USB_DT_STRING,
    'M', 0, 'a', 0, 'c', 0, 'r', 0, 'o', 0, 'p', 0, 'a', 0, 'd', 0,
    ' ', 0, 'v', 0, '2', 0
};
#endif

static const uint8_t s_str_serial[] = {
    24u, USB_DT_STRING,
    'W', 0, 'H', 0, 'E', 0, '-', 0, 'V', 0, '2', 0, '-', 0, '0', 0,
    '0', 0, '0', 0, '1', 0
};

static const uint8_t s_str_if_kbd[] = {
    28u, USB_DT_STRING,
    'K', 0, 'e', 0, 'y', 0, 'b', 0, 'o', 0, 'a', 0, 'r', 0, 'd', 0,
    ' ', 0, 'N', 0, 'K', 0, 'R', 0, 'O', 0
};

static const uint8_t s_str_if_con[] = {
    18u, USB_DT_STRING,
    'C', 0, 'o', 0, 'n', 0, 's', 0, 'u', 0, 'm', 0, 'e', 0, 'r', 0
};

static const uint8_t s_str_if_gp[] = {
    16u, USB_DT_STRING,
    'G', 0, 'a', 0, 'm', 0, 'e', 0, 'p', 0, 'a', 0, 'd', 0
};

static const uint8_t s_str_if_ven[] = {
    30u, USB_DT_STRING,
    'S', 0, 't', 0, 'u', 0, 'd', 0, 'i', 0, 'o', 0, ' ', 0, 'R', 0,
    'a', 0, 'w', 0, ' ', 0, 'H', 0, 'I', 0, 'D', 0
};

static const uint8_t *const s_strings[USB_STR_COUNT] = {
    s_str_lang,
    s_str_manu,
    s_str_prod,
    s_str_serial,
    s_str_if_kbd,
    s_str_if_con,
    s_str_if_gp,
    s_str_if_ven
};

static const uint16_t s_hid_offsets[USB_HID_NUM_INTERFACES] = {
    USB_HID_DESC_OFF_KEYBOARD,
    USB_HID_DESC_OFF_CONSUMER,
    USB_HID_DESC_OFF_GAMEPAD,
    USB_HID_DESC_OFF_VENDOR
};

bool usb_hid_desc_get_report(uint8_t iface, const uint8_t **out_ptr, uint16_t *out_len)
{
    if (!out_ptr || !out_len) {
        return false;
    }

    switch (iface) {
        case USB_HID_IF_KEYBOARD:
            *out_ptr = proto_hid_keyboard_descriptor;
            *out_len = RDESC_KBD_LEN;
            return true;
        case USB_HID_IF_CONSUMER:
            *out_ptr = proto_hid_consumer_descriptor;
            *out_len = RDESC_CON_LEN;
            return true;
        case USB_HID_IF_GAMEPAD:
            *out_ptr = proto_hid_gamepad_descriptor;
            *out_len = RDESC_GP_LEN;
            return true;
        case USB_HID_IF_VENDOR:
            *out_ptr = proto_hid_vendor_descriptor;
            *out_len = RDESC_VEN_LEN;
            return true;
        default:
            return false;
    }
}

uint16_t usb_hid_desc_report_size(uint8_t iface)
{
    switch (iface) {
        case USB_HID_IF_KEYBOARD: return USB_HID_EP_KBD_SIZE;
        case USB_HID_IF_CONSUMER: return USB_HID_EP_CON_SIZE;
        case USB_HID_IF_GAMEPAD:  return USB_HID_EP_GP_SIZE;
        case USB_HID_IF_VENDOR:   return USB_HID_EP_VEN_SIZE;
        default:                  return 0u;
    }
}

bool usb_hid_desc_lookup(uint8_t desc_type,
                         uint8_t desc_index,
                         uint16_t windex,
                         bool high_speed,
                         const uint8_t **out_ptr,
                         uint16_t *out_len)
{
    if (!out_ptr || !out_len) {
        return false;
    }

    switch (desc_type) {
        case USB_DT_DEVICE:
            if (desc_index != 0u) {
                return false;
            }
            *out_ptr = s_dev_desc;
            *out_len = (uint16_t)sizeof(s_dev_desc);
            return true;

        case USB_DT_CONFIG:
            if (desc_index != 0u) {
                return false;
            }
            *out_ptr = high_speed ? s_cfg_desc_hs : s_cfg_desc_fs;
            *out_len = USB_HID_CONFIG_TOTAL_LEN;
            return true;

        case USB_DT_DEVICE_QUALIFIER:
            if (desc_index != 0u) {
                return false;
            }
            *out_ptr = s_dev_qualifier;
            *out_len = (uint16_t)sizeof(s_dev_qualifier);
            return true;

        case USB_DT_OTHER_SPEED_CONFIG:
            if (desc_index != 0u) {
                return false;
            }
            *out_ptr = high_speed ? s_osc_desc_fs : s_osc_desc_hs;
            *out_len = USB_HID_CONFIG_TOTAL_LEN;
            return true;

        case USB_DT_STRING:
            if (desc_index >= USB_STR_COUNT) {
                return false;
            }
            *out_ptr = s_strings[desc_index];
            *out_len = s_strings[desc_index][0];
            return true;

        case USB_DT_HID:
            if (desc_index != 0u || windex >= USB_HID_NUM_INTERFACES) {
                return false;
            }
            *out_ptr = (high_speed ? s_cfg_desc_hs : s_cfg_desc_fs) + s_hid_offsets[windex];
            *out_len = USB_HID_DESC_LEN;
            return true;

        case USB_DT_HID_REPORT:
            if (desc_index != 0u || windex >= USB_HID_NUM_INTERFACES) {
                return false;
            }
            return usb_hid_desc_get_report((uint8_t)windex, out_ptr, out_len);

        default:
            return false;
    }
}
