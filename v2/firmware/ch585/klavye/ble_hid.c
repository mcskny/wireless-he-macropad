#include "ble_hid.h"
#include "board_config.h"
#include <string.h>

/*
 * Birlesik BLE HOGP Report Map:
 *   Report ID 1: 16 B NKRO Klavye (IN: 1 B mod + 15 B usage 0x00..0x77) + 1 B LED (OUT)
 *   Report ID 2: 2 B Consumer Control (IN: 16-bit usage 0x0000..0x03FF)
 *   Report ID 3: 8 B Gamepad (IN: 6 x int8 eksen -127..127 + 16 buton biti)
 *
 * NOT (HOGP §2.5.4): Report ID tanimlandiginda GATT Report karakteristigindeki
 * bildirim yuku Report ID onek baytini ICERMEZ; kimlik Report Reference (0x2908)
 * tanimlayicisiyla tasinir. Dolayisiyla 16 B / 2 B / 8 B dizileri proto_hid_*
 * bicimiyle birebir aynidir ve standart ATT_MTU=23 (20 B yuk) icine sigar.
 */
static const uint8_t s_ble_hid_report_map[] = {
    /* --- Koleksiyon 1: NKRO Klavye (Report ID 1) --- */
    0x05u, 0x01u,       /* Usage Page (Generic Desktop) */
    0x09u, 0x06u,       /* Usage (Keyboard) */
    0xA1u, 0x01u,       /* Collection (Application) */
    0x85u, BLE_HID_RPT_ID_KEYBOARD, /* Report ID (1) */
    0x05u, 0x07u,       /*   Usage Page (Keyboard/Keypad) */
    0x19u, 0xE0u,       /*   Usage Minimum (0xE0 Left Ctrl) */
    0x29u, 0xE7u,       /*   Usage Maximum (0xE7 Right GUI) */
    0x15u, 0x00u,       /*   Logical Minimum (0) */
    0x25u, 0x01u,       /*   Logical Maximum (1) */
    0x75u, 0x01u,       /*   Report Size (1) */
    0x95u, 0x08u,       /*   Report Count (8) */
    0x81u, 0x02u,       /*   Input (Data, Var, Abs) -> 1 B modifiers */
    0x19u, 0x00u,       /*   Usage Minimum (0x00) */
    0x29u, 0x77u,       /*   Usage Maximum (0x77) */
    0x75u, 0x01u,       /*   Report Size (1) */
    0x95u, 0x78u,       /*   Report Count (120) */
    0x81u, 0x02u,       /*   Input (Data, Var, Abs) -> 15 B NKRO bitmap */
    0x05u, 0x08u,       /*   Usage Page (LEDs) */
    0x19u, 0x01u,       /*   Usage Minimum (Num Lock) */
    0x29u, 0x05u,       /*   Usage Maximum (Kana) */
    0x75u, 0x01u,       /*   Report Size (1) */
    0x95u, 0x05u,       /*   Report Count (5) */
    0x91u, 0x02u,       /*   Output (Data, Var, Abs) -> 5 LED biti */
    0x75u, 0x03u,       /*   Report Size (3) */
    0x95u, 0x01u,       /*   Report Count (1) */
    0x91u, 0x01u,       /*   Output (Const) -> 3 dolgu biti */
    0xC0u,              /* End Collection */

    /* --- Koleksiyon 2: Consumer Control (Report ID 2) --- */
    0x05u, 0x0Cu,       /* Usage Page (Consumer) */
    0x09u, 0x01u,       /* Usage (Consumer Control) */
    0xA1u, 0x01u,       /* Collection (Application) */
    0x85u, BLE_HID_RPT_ID_CONSUMER, /* Report ID (2) */
    0x15u, 0x00u,       /*   Logical Minimum (0) */
    0x26u, 0xFFu, 0x03u,/*   Logical Maximum (0x03FF) */
    0x19u, 0x00u,       /*   Usage Minimum (0x0000) */
    0x2Au, 0xFFu, 0x03u,/*   Usage Maximum (0x03FF) */
    0x75u, 0x10u,       /*   Report Size (16) */
    0x95u, 0x01u,       /*   Report Count (1) */
    0x81u, 0x00u,       /*   Input (Data, Array, Abs) -> 2 B */
    0xC0u,              /* End Collection */

    /* --- Koleksiyon 3: Gamepad (Report ID 3) --- */
    0x05u, 0x01u,       /* Usage Page (Generic Desktop) */
    0x09u, 0x05u,       /* Usage (Game Pad) */
    0xA1u, 0x01u,       /* Collection (Application) */
    0x85u, BLE_HID_RPT_ID_GAMEPAD, /* Report ID (3) */
    0x15u, 0x81u,       /*   Logical Minimum (-127) */
    0x25u, 0x7Fu,       /*   Logical Maximum (127) */
    0x09u, 0x30u,       /*   Usage (X) */
    0x09u, 0x31u,       /*   Usage (Y) */
    0x09u, 0x32u,       /*   Usage (Z) */
    0x09u, 0x33u,       /*   Usage (Rx) */
    0x09u, 0x34u,       /*   Usage (Ry) */
    0x09u, 0x35u,       /*   Usage (Rz) */
    0x75u, 0x08u,       /*   Report Size (8) */
    0x95u, 0x06u,       /*   Report Count (6) */
    0x81u, 0x02u,       /*   Input (Data, Var, Abs) -> 6 B eksenler */
    0x05u, 0x09u,       /*   Usage Page (Button) */
    0x19u, 0x01u,       /*   Usage Minimum (Button 1) */
    0x29u, 0x10u,       /*   Usage Maximum (Button 16) */
    0x15u, 0x00u,       /*   Logical Minimum (0) */
    0x25u, 0x01u,       /*   Logical Maximum (1) */
    0x75u, 0x01u,       /*   Report Size (1) */
    0x95u, 0x10u,       /*   Report Count (16) */
    0x81u, 0x02u,       /*   Input (Data, Var, Abs) -> 2 B buton maskesi */
    0xC0u               /* End Collection */
};

const uint8_t *ble_hid_get_report_map(size_t *out_len)
{
    if (out_len != NULL) {
        *out_len = sizeof(s_ble_hid_report_map);
    }
    return s_ble_hid_report_map;
}

void ble_hid_nkro_to_boot6(const uint8_t nkro[PROTO_HID_KEYBOARD_SIZE],
                           uint8_t boot8[BLE_HID_BOOT_KBD_SIZE])
{
    unsigned byte_idx;
    unsigned bit_idx;
    unsigned slot = 2u;

    if (boot8 == NULL) {
        return;
    }
    memset(boot8, 0, BLE_HID_BOOT_KBD_SIZE);
    if (nkro == NULL) {
        return;
    }

    boot8[0] = nkro[0]; /* Modifiers 0xE0..0xE7 */
    boot8[1] = 0u;      /* Reserved */

    for (byte_idx = 1u; byte_idx < PROTO_HID_KEYBOARD_SIZE; byte_idx++) {
        uint8_t bits = nkro[byte_idx];
        if (bits == 0u) {
            continue;
        }
        for (bit_idx = 0u; bit_idx < 8u; bit_idx++) {
            if ((bits & (uint8_t)(1u << bit_idx)) != 0u) {
                uint8_t usage = (uint8_t)(((byte_idx - 1u) * 8u) + bit_idx);
                if (usage >= 0x04u) {
                    if (slot < BLE_HID_BOOT_KBD_SIZE) {
                        boot8[slot++] = usage;
                    } else {
                        /* 6 tustan fazlasi: Boot rollover (0x01 ErrorRollOver) */
                        memset(&boot8[2], 0x01, 6u);
                        return;
                    }
                }
            }
        }
    }
}

/* =========================================================================
 * v2 BLE Studio Control Tasinabilir Cerceve Isleyici (HOST_TEST + CH585)
 * ========================================================================= */
static ble_studio_ctrl_cb_t s_studio_cb  = NULL;
static void                *s_studio_ctx = NULL;
static uint8_t              s_studio_last_ack[BLE_STUDIO_ACK_SIZE] = {0u, 0u, 0u, 0u};

void ble_hid_set_studio_cb(ble_studio_ctrl_cb_t cb, void *ctx)
{
    s_studio_cb  = cb;
    s_studio_ctx = ctx;
}

bool ble_hid_handle_studio_frame(const uint8_t *in, size_t in_len,
                                 uint8_t out_ack[4])
{
    uint8_t  type;
    uint16_t tx_id;
    uint8_t  data_len;
    uint8_t  status;
    uint8_t  ack[BLE_STUDIO_ACK_SIZE];

    if (in == NULL || in_len < BLE_STUDIO_HEADER_SIZE) {
        return false;
    }
    if (in[0] != BLE_STUDIO_PROTO_VERSION) {
        return false;
    }

    type     = in[1];
    tx_id    = (uint16_t)((uint16_t)in[2] | ((uint16_t)in[3] << 8));
    data_len = in[4];

    if (data_len > BLE_STUDIO_MAX_DATA_LEN) {
        return false;
    }
    if (in_len != ((size_t)BLE_STUDIO_HEADER_SIZE + (size_t)data_len)) {
        return false;
    }

    if (s_studio_cb != NULL) {
        const uint8_t *payload = (data_len > 0u) ? &in[BLE_STUDIO_HEADER_SIZE] : NULL;
        status = s_studio_cb(type, tx_id, payload, data_len, s_studio_ctx);
    } else {
        status = BLE_STUDIO_STATUS_UNSUPPORTED;
    }

    ack[0] = BLE_STUDIO_PROTO_VERSION;
    ack[1] = (uint8_t)(tx_id & 0xFFu);
    ack[2] = (uint8_t)((tx_id >> 8) & 0xFFu);
    ack[3] = status;

    memcpy(s_studio_last_ack, ack, BLE_STUDIO_ACK_SIZE);
    if (out_ack != NULL) {
        memcpy(out_ack, ack, BLE_STUDIO_ACK_SIZE);
    }
    return true;
}

static uint8_t  s_ble_slot             = 0u;
static bool     s_ble_pairing_active   = false;
static uint32_t s_ble_pairing_until_ms = 0u;

uint8_t ble_hid_get_slot(void)
{
    return s_ble_slot;
}

bool ble_hid_is_pairing(uint32_t now_ms)
{
    if (!s_ble_pairing_active) {
        return false;
    }
    if ((int32_t)(s_ble_pairing_until_ms - now_ms) <= 0) {
        s_ble_pairing_active = false;
        return false;
    }
    return true;
}

/* =========================================================================
 * CH585 BLE HID + TMOS Uygulamasi (BOARD_BLE_ENABLE == 1 && !HOST_TEST)
 * ========================================================================= */
#if defined(BOARD_BLE_ENABLE) && (BOARD_BLE_ENABLE != 0) && !defined(HOST_TEST)

#include "CONFIG.h"
#include "HAL.h"
#include "wchrf.h"

/* BLE bellek havuzu: baska bir modul (orn. main.c veya rf_kbd.c) guclu tanim
 * saglamadiysa zayif sembol olarak MCU.c ihtiyacini karsilar. */
__attribute__((weak, aligned(4))) uint32_t MEM_BUF[BLE_MEMHEAP_SIZE / 4];

#if (defined(BLE_MAC)) && (BLE_MAC == TRUE)
__attribute__((weak)) const uint8_t MacAddr[6] = {0x84u, 0xC2u, 0xE4u, 0x58u, 0x02u, 0x01u};
#endif

/* TMOS uygulama gorev olaylari */
#define BLE_HID_EVT_START_DEVICE    0x0001u
#define BLE_HID_EVT_PARAM_UPDATE    0x0002u
#define BLE_HID_EVT_PHY_UPDATE      0x0004u

/* Baglanti parametreleri (dogrulanmadi: OS'e gore 7.5..15 ms muzakere edilir) */
#define BLE_HID_MIN_CONN_INTERVAL   6u      /* 6 * 1.25 ms = 7.5 ms */
#define BLE_HID_MAX_CONN_INTERVAL   12u     /* 12 * 1.25 ms = 15.0 ms */
#define BLE_HID_SLAVE_LATENCY       0u
#define BLE_HID_CONN_TIMEOUT        400u    /* 400 * 10 ms = 4.0 s */
#define BLE_HID_PARAM_UPDATE_DELAY  3200u   /* ~2.0 s (625 us * 3200) */
#define BLE_HID_PHY_UPDATE_DELAY    1600u   /* ~1.0 s */
#define BLE_HID_ADV_INT_MIN         48u     /* 48 * 0.625 ms = 30 ms */
#define BLE_HID_ADV_INT_MAX         80u     /* 80 * 0.625 ms = 50 ms */
#define BLE_HID_STOP_TIMEOUT_TICKS  160u    /* 160 * 0.625 ms = 100 ms baglanti kapatma bekleme */

/* HID sabitleri */
#define BLE_HID_PROTOCOL_BOOT       0x00u
#define BLE_HID_PROTOCOL_REPORT     0x01u
#define BLE_HID_RPT_TYPE_INPUT      0x01u
#define BLE_HID_RPT_TYPE_OUTPUT     0x02u
#define BLE_HID_CMD_SUSPEND         0x00u
#define BLE_HID_CMD_EXIT_SUSPEND    0x01u
#define BLE_HID_FLAGS_REMOTE_WAKE   0x01u

/* GATT UUID sabitleri */
static const uint8_t s_uuid_devinfo_serv[ATT_BT_UUID_SIZE] = {
    LO_UINT16(DEVINFO_SERV_UUID), HI_UINT16(DEVINFO_SERV_UUID)
};
static const uint8_t s_uuid_mfg_name[ATT_BT_UUID_SIZE] = {
    LO_UINT16(MANUFACTURER_NAME_UUID), HI_UINT16(MANUFACTURER_NAME_UUID)
};
static const uint8_t s_uuid_model_num[ATT_BT_UUID_SIZE] = {
    LO_UINT16(MODEL_NUMBER_UUID), HI_UINT16(MODEL_NUMBER_UUID)
};
static const uint8_t s_uuid_fw_rev[ATT_BT_UUID_SIZE] = {
    LO_UINT16(FIRMWARE_REV_UUID), HI_UINT16(FIRMWARE_REV_UUID)
};
static const uint8_t s_uuid_pnp_id[ATT_BT_UUID_SIZE] = {
    LO_UINT16(PNP_ID_UUID), HI_UINT16(PNP_ID_UUID)
};

static const uint8_t s_uuid_batt_serv[ATT_BT_UUID_SIZE] = {
    LO_UINT16(BATT_SERV_UUID), HI_UINT16(BATT_SERV_UUID)
};
static const uint8_t s_uuid_batt_level[ATT_BT_UUID_SIZE] = {
    LO_UINT16(BATT_LEVEL_UUID), HI_UINT16(BATT_LEVEL_UUID)
};

static const uint8_t s_uuid_hid_serv[ATT_BT_UUID_SIZE] = {
    LO_UINT16(HID_SERV_UUID), HI_UINT16(HID_SERV_UUID)
};
static const uint8_t s_uuid_hid_info[ATT_BT_UUID_SIZE] = {
    LO_UINT16(HID_INFORMATION_UUID), HI_UINT16(HID_INFORMATION_UUID)
};
static const uint8_t s_uuid_hid_ctrl_pt[ATT_BT_UUID_SIZE] = {
    LO_UINT16(HID_CTRL_PT_UUID), HI_UINT16(HID_CTRL_PT_UUID)
};
static const uint8_t s_uuid_hid_proto_mode[ATT_BT_UUID_SIZE] = {
    LO_UINT16(PROTOCOL_MODE_UUID), HI_UINT16(PROTOCOL_MODE_UUID)
};
static const uint8_t s_uuid_hid_report_map[ATT_BT_UUID_SIZE] = {
    LO_UINT16(REPORT_MAP_UUID), HI_UINT16(REPORT_MAP_UUID)
};
static const uint8_t s_uuid_hid_report[ATT_BT_UUID_SIZE] = {
    LO_UINT16(REPORT_UUID), HI_UINT16(REPORT_UUID)
};
static const uint8_t s_uuid_hid_boot_kbd_in[ATT_BT_UUID_SIZE] = {
    LO_UINT16(BOOT_KEY_INPUT_UUID), HI_UINT16(BOOT_KEY_INPUT_UUID)
};
static const uint8_t s_uuid_hid_boot_kbd_out[ATT_BT_UUID_SIZE] = {
    LO_UINT16(BOOT_KEY_OUTPUT_UUID), HI_UINT16(BOOT_KEY_OUTPUT_UUID)
};

/* v2 Studio Control GATT Service (128-bit LE UUID'ler)
 *   Service : 57484500-5632-4D41-4352-4F5041445632
 *   Control : 57484501-5632-4D41-4352-4F5041445632
 *   Status  : 57484502-5632-4D41-4352-4F5041445632 */
static const uint8_t s_uuid_studio_serv[ATT_UUID_SIZE] = {
    0x32u, 0x56u, 0x44u, 0x41u, 0x50u, 0x4Fu, 0x52u, 0x43u,
    0x41u, 0x4Du, 0x32u, 0x56u, 0x00u, 0x45u, 0x48u, 0x57u
};
static const uint8_t s_uuid_studio_ctrl[ATT_UUID_SIZE] = {
    0x32u, 0x56u, 0x44u, 0x41u, 0x50u, 0x4Fu, 0x52u, 0x43u,
    0x41u, 0x4Du, 0x32u, 0x56u, 0x01u, 0x45u, 0x48u, 0x57u
};
static const uint8_t s_uuid_studio_status[ATT_UUID_SIZE] = {
    0x32u, 0x56u, 0x44u, 0x41u, 0x50u, 0x4Fu, 0x52u, 0x43u,
    0x41u, 0x4Du, 0x32u, 0x56u, 0x02u, 0x45u, 0x48u, 0x57u
};

/* ---- Device Information Service (0x180A) ---- */
static const gattAttrType_t s_dis_service = {ATT_BT_UUID_SIZE, s_uuid_devinfo_serv};
static uint8_t s_dis_read_props = GATT_PROP_READ;
static const uint8_t s_dis_mfg_name[]  = "Macropad-v2";
static const uint8_t s_dis_model_num[] = "HE-Macropad-v2";
static const uint8_t s_dis_fw_rev[]    = "0.2.0";
/* PnP ID: Vendor ID Source=0x02 (USB-IF), VID=0x1209, PID=0x5852, Ver=0x0200 (dogrulanmadi/yer tutucu) */
static const uint8_t s_dis_pnp_id[7]   = {0x02u, 0x09u, 0x12u, 0x52u, 0x58u, 0x00u, 0x02u};

static gattAttribute_t s_dis_attr_tbl[] = {
    {{ATT_BT_UUID_SIZE, primaryServiceUUID}, GATT_PERMIT_READ, 0, (uint8_t *)&s_dis_service},
    {{ATT_BT_UUID_SIZE, characterUUID},      GATT_PERMIT_READ, 0, &s_dis_read_props},
    {{ATT_BT_UUID_SIZE, s_uuid_mfg_name},    GATT_PERMIT_READ, 0, (uint8_t *)s_dis_mfg_name},
    {{ATT_BT_UUID_SIZE, characterUUID},      GATT_PERMIT_READ, 0, &s_dis_read_props},
    {{ATT_BT_UUID_SIZE, s_uuid_model_num},   GATT_PERMIT_READ, 0, (uint8_t *)s_dis_model_num},
    {{ATT_BT_UUID_SIZE, characterUUID},      GATT_PERMIT_READ, 0, &s_dis_read_props},
    {{ATT_BT_UUID_SIZE, s_uuid_fw_rev},      GATT_PERMIT_READ, 0, (uint8_t *)s_dis_fw_rev},
    {{ATT_BT_UUID_SIZE, characterUUID},      GATT_PERMIT_READ, 0, &s_dis_read_props},
    {{ATT_BT_UUID_SIZE, s_uuid_pnp_id},      GATT_PERMIT_READ, 0, (uint8_t *)s_dis_pnp_id}
};

/* ---- Battery Service (0x180F, Report Ref ID 4) ---- */
static const gattAttrType_t s_bas_service = {ATT_BT_UUID_SIZE, s_uuid_batt_serv};
static uint8_t       s_bas_props = GATT_PROP_READ | GATT_PROP_NOTIFY;
static uint8_t       s_bas_level = 100u;
static gattCharCfg_t s_bas_cccd[GATT_MAX_NUM_CONN];
static uint8_t       s_bas_rpt_ref[2] = {BLE_HID_RPT_ID_BATTERY, BLE_HID_RPT_TYPE_INPUT};

enum {
    BAS_IDX_SERVICE = 0,
    BAS_IDX_LEVEL_DECL,
    BAS_IDX_LEVEL_VAL,
    BAS_IDX_LEVEL_CCCD,
    BAS_IDX_LEVEL_RPT_REF
};

static gattAttribute_t s_bas_attr_tbl[] = {
    {{ATT_BT_UUID_SIZE, primaryServiceUUID}, GATT_PERMIT_READ, 0, (uint8_t *)&s_bas_service},
    {{ATT_BT_UUID_SIZE, characterUUID},      GATT_PERMIT_READ, 0, &s_bas_props},
    {{ATT_BT_UUID_SIZE, s_uuid_batt_level},  GATT_PERMIT_READ, 0, &s_bas_level},
    {{ATT_BT_UUID_SIZE, clientCharCfgUUID},  GATT_PERMIT_READ | GATT_PERMIT_WRITE, 0, (uint8_t *)s_bas_cccd},
    {{ATT_BT_UUID_SIZE, reportRefUUID},      GATT_PERMIT_READ, 0, s_bas_rpt_ref}
};

/* ---- HID Service (0x1812) ---- */
static const gattAttrType_t s_hid_service = {ATT_BT_UUID_SIZE, s_uuid_hid_serv};
static uint16_t s_hid_included_bas = GATT_INVALID_HANDLE;

static uint8_t       s_hid_info_props = GATT_PROP_READ;
static const uint8_t s_hid_info_val[4] = {
    LO_UINT16(0x0111), HI_UINT16(0x0111), /* bcdHID 1.11 */
    0x00u,                                /* bCountryCode */
    BLE_HID_FLAGS_REMOTE_WAKE             /* Flags */
};

static uint8_t s_hid_ctrl_pt_props = GATT_PROP_WRITE_NO_RSP;
static uint8_t s_hid_ctrl_pt_val   = 0u;

static uint8_t s_hid_proto_mode_props = GATT_PROP_READ | GATT_PROP_WRITE_NO_RSP;
static uint8_t s_hid_proto_mode_val   = BLE_HID_PROTOCOL_REPORT;

static uint8_t s_hid_rpt_map_props   = GATT_PROP_READ;
static uint8_t s_hid_ext_rpt_ref[2]  = {LO_UINT16(BATT_LEVEL_UUID), HI_UINT16(BATT_LEVEL_UUID)};

/* Report ID 1: 16 B NKRO Keyboard IN */
static uint8_t       s_hid_kbd_in_props = GATT_PROP_READ | GATT_PROP_NOTIFY;
static uint8_t       s_hid_kbd_in_val[PROTO_HID_KEYBOARD_SIZE];
static gattCharCfg_t s_hid_kbd_in_cccd[GATT_MAX_NUM_CONN];
static uint8_t       s_hid_kbd_in_ref[2] = {BLE_HID_RPT_ID_KEYBOARD, BLE_HID_RPT_TYPE_INPUT};

/* Report ID 1: 1 B Keyboard LED OUT */
static uint8_t s_hid_kbd_out_props = GATT_PROP_READ | GATT_PROP_WRITE | GATT_PROP_WRITE_NO_RSP;
static uint8_t s_hid_kbd_out_val   = 0u;
static uint8_t s_hid_kbd_out_ref[2] = {BLE_HID_RPT_ID_KEYBOARD, BLE_HID_RPT_TYPE_OUTPUT};

/* Report ID 2: 2 B Consumer IN */
static uint8_t       s_hid_con_in_props = GATT_PROP_READ | GATT_PROP_NOTIFY;
static uint8_t       s_hid_con_in_val[PROTO_HID_CONSUMER_SIZE];
static gattCharCfg_t s_hid_con_in_cccd[GATT_MAX_NUM_CONN];
static uint8_t       s_hid_con_in_ref[2] = {BLE_HID_RPT_ID_CONSUMER, BLE_HID_RPT_TYPE_INPUT};

/* Report ID 3: 8 B Gamepad IN */
static uint8_t       s_hid_gp_in_props = GATT_PROP_READ | GATT_PROP_NOTIFY;
static uint8_t       s_hid_gp_in_val[PROTO_HID_GAMEPAD_SIZE];
static gattCharCfg_t s_hid_gp_in_cccd[GATT_MAX_NUM_CONN];
static uint8_t       s_hid_gp_in_ref[2] = {BLE_HID_RPT_ID_GAMEPAD, BLE_HID_RPT_TYPE_INPUT};

/* Boot Keyboard IN (8 B) & OUT (1 B) */
static uint8_t       s_hid_boot_in_props = GATT_PROP_READ | GATT_PROP_NOTIFY;
static uint8_t       s_hid_boot_in_val[BLE_HID_BOOT_KBD_SIZE];
static gattCharCfg_t s_hid_boot_in_cccd[GATT_MAX_NUM_CONN];
static uint8_t       s_hid_boot_out_props = GATT_PROP_READ | GATT_PROP_WRITE | GATT_PROP_WRITE_NO_RSP;
static uint8_t       s_hid_boot_out_val   = 0u;

enum {
    HID_IDX_SERVICE = 0,
    HID_IDX_INCLUDE_BAS,
    HID_IDX_INFO_DECL,
    HID_IDX_INFO_VAL,
    HID_IDX_CTRL_PT_DECL,
    HID_IDX_CTRL_PT_VAL,
    HID_IDX_PROTO_MODE_DECL,
    HID_IDX_PROTO_MODE_VAL,
    HID_IDX_RPT_MAP_DECL,
    HID_IDX_RPT_MAP_VAL,
    HID_IDX_EXT_RPT_REF,
    HID_IDX_KBD_IN_DECL,
    HID_IDX_KBD_IN_VAL,
    HID_IDX_KBD_IN_CCCD,
    HID_IDX_KBD_IN_REF,
    HID_IDX_KBD_OUT_DECL,
    HID_IDX_KBD_OUT_VAL,
    HID_IDX_KBD_OUT_REF,
    HID_IDX_CON_IN_DECL,
    HID_IDX_CON_IN_VAL,
    HID_IDX_CON_IN_CCCD,
    HID_IDX_CON_IN_REF,
    HID_IDX_GP_IN_DECL,
    HID_IDX_GP_IN_VAL,
    HID_IDX_GP_IN_CCCD,
    HID_IDX_GP_IN_REF,
    HID_IDX_BOOT_IN_DECL,
    HID_IDX_BOOT_IN_VAL,
    HID_IDX_BOOT_IN_CCCD,
    HID_IDX_BOOT_OUT_DECL,
    HID_IDX_BOOT_OUT_VAL
};

static gattAttribute_t s_hid_attr_tbl[] = {
    {{ATT_BT_UUID_SIZE, primaryServiceUUID},     GATT_PERMIT_READ, 0, (uint8_t *)&s_hid_service},
    {{ATT_BT_UUID_SIZE, includeUUID},            GATT_PERMIT_READ, 0, (uint8_t *)&s_hid_included_bas},

    {{ATT_BT_UUID_SIZE, characterUUID},          GATT_PERMIT_READ, 0, &s_hid_info_props},
    {{ATT_BT_UUID_SIZE, s_uuid_hid_info},        GATT_PERMIT_ENCRYPT_READ, 0, (uint8_t *)s_hid_info_val},

    {{ATT_BT_UUID_SIZE, characterUUID},          GATT_PERMIT_READ, 0, &s_hid_ctrl_pt_props},
    {{ATT_BT_UUID_SIZE, s_uuid_hid_ctrl_pt},     GATT_PERMIT_ENCRYPT_WRITE, 0, &s_hid_ctrl_pt_val},

    {{ATT_BT_UUID_SIZE, characterUUID},          GATT_PERMIT_READ, 0, &s_hid_proto_mode_props},
    {{ATT_BT_UUID_SIZE, s_uuid_hid_proto_mode},  GATT_PERMIT_ENCRYPT_READ | GATT_PERMIT_ENCRYPT_WRITE, 0, &s_hid_proto_mode_val},

    {{ATT_BT_UUID_SIZE, characterUUID},          GATT_PERMIT_READ, 0, &s_hid_rpt_map_props},
    {{ATT_BT_UUID_SIZE, s_uuid_hid_report_map},  GATT_PERMIT_ENCRYPT_READ, 0, (uint8_t *)s_ble_hid_report_map},
    {{ATT_BT_UUID_SIZE, extReportRefUUID},       GATT_PERMIT_READ, 0, s_hid_ext_rpt_ref},

    /* Report ID 1: NKRO Keyboard IN */
    {{ATT_BT_UUID_SIZE, characterUUID},          GATT_PERMIT_READ, 0, &s_hid_kbd_in_props},
    {{ATT_BT_UUID_SIZE, s_uuid_hid_report},      GATT_PERMIT_ENCRYPT_READ, 0, s_hid_kbd_in_val},
    {{ATT_BT_UUID_SIZE, clientCharCfgUUID},      GATT_PERMIT_READ | GATT_PERMIT_ENCRYPT_WRITE, 0, (uint8_t *)s_hid_kbd_in_cccd},
    {{ATT_BT_UUID_SIZE, reportRefUUID},          GATT_PERMIT_READ, 0, s_hid_kbd_in_ref},

    /* Report ID 1: Keyboard LED OUT */
    {{ATT_BT_UUID_SIZE, characterUUID},          GATT_PERMIT_READ, 0, &s_hid_kbd_out_props},
    {{ATT_BT_UUID_SIZE, s_uuid_hid_report},      GATT_PERMIT_ENCRYPT_READ | GATT_PERMIT_ENCRYPT_WRITE, 0, &s_hid_kbd_out_val},
    {{ATT_BT_UUID_SIZE, reportRefUUID},          GATT_PERMIT_READ, 0, s_hid_kbd_out_ref},

    /* Report ID 2: Consumer Control IN */
    {{ATT_BT_UUID_SIZE, characterUUID},          GATT_PERMIT_READ, 0, &s_hid_con_in_props},
    {{ATT_BT_UUID_SIZE, s_uuid_hid_report},      GATT_PERMIT_ENCRYPT_READ, 0, s_hid_con_in_val},
    {{ATT_BT_UUID_SIZE, clientCharCfgUUID},      GATT_PERMIT_READ | GATT_PERMIT_ENCRYPT_WRITE, 0, (uint8_t *)s_hid_con_in_cccd},
    {{ATT_BT_UUID_SIZE, reportRefUUID},          GATT_PERMIT_READ, 0, s_hid_con_in_ref},

    /* Report ID 3: Gamepad IN */
    {{ATT_BT_UUID_SIZE, characterUUID},          GATT_PERMIT_READ, 0, &s_hid_gp_in_props},
    {{ATT_BT_UUID_SIZE, s_uuid_hid_report},      GATT_PERMIT_ENCRYPT_READ, 0, s_hid_gp_in_val},
    {{ATT_BT_UUID_SIZE, clientCharCfgUUID},      GATT_PERMIT_READ | GATT_PERMIT_ENCRYPT_WRITE, 0, (uint8_t *)s_hid_gp_in_cccd},
    {{ATT_BT_UUID_SIZE, reportRefUUID},          GATT_PERMIT_READ, 0, s_hid_gp_in_ref},

    /* Boot Keyboard IN & OUT */
    {{ATT_BT_UUID_SIZE, characterUUID},          GATT_PERMIT_READ, 0, &s_hid_boot_in_props},
    {{ATT_BT_UUID_SIZE, s_uuid_hid_boot_kbd_in}, GATT_PERMIT_ENCRYPT_READ, 0, s_hid_boot_in_val},
    {{ATT_BT_UUID_SIZE, clientCharCfgUUID},      GATT_PERMIT_READ | GATT_PERMIT_ENCRYPT_WRITE, 0, (uint8_t *)s_hid_boot_in_cccd},
    {{ATT_BT_UUID_SIZE, characterUUID},          GATT_PERMIT_READ, 0, &s_hid_boot_out_props},
    {{ATT_BT_UUID_SIZE, s_uuid_hid_boot_kbd_out},GATT_PERMIT_ENCRYPT_READ | GATT_PERMIT_ENCRYPT_WRITE, 0, &s_hid_boot_out_val}
};

/* ---- v2 Studio Control Service (57484500-5632-4D41-4352-4F5041445632) ---- */
static const gattAttrType_t s_studio_service = {ATT_UUID_SIZE, s_uuid_studio_serv};
static uint8_t       s_studio_ctrl_props = GATT_PROP_WRITE | GATT_PROP_WRITE_NO_RSP | GATT_PROP_NOTIFY;
static uint8_t       s_studio_ctrl_val   = 0u;
static gattCharCfg_t s_studio_ctrl_cccd[GATT_MAX_NUM_CONN];

static uint8_t       s_studio_status_props = GATT_PROP_READ | GATT_PROP_NOTIFY;
static gattCharCfg_t s_studio_status_cccd[GATT_MAX_NUM_CONN];

enum {
    STUDIO_IDX_SERVICE = 0,
    STUDIO_IDX_CTRL_DECL,
    STUDIO_IDX_CTRL_VAL,
    STUDIO_IDX_CTRL_CCCD,
    STUDIO_IDX_STATUS_DECL,
    STUDIO_IDX_STATUS_VAL,
    STUDIO_IDX_STATUS_CCCD
};

static gattAttribute_t s_studio_attr_tbl[] = {
    {{ATT_BT_UUID_SIZE, primaryServiceUUID},   GATT_PERMIT_READ, 0, (uint8_t *)&s_studio_service},

    /* Control Characteristic (Write + WriteWithoutResponse + Notify + CCCD) */
    {{ATT_BT_UUID_SIZE, characterUUID},        GATT_PERMIT_READ, 0, &s_studio_ctrl_props},
    {{ATT_UUID_SIZE,    s_uuid_studio_ctrl},   GATT_PERMIT_WRITE, 0, &s_studio_ctrl_val},
    {{ATT_BT_UUID_SIZE, clientCharCfgUUID},    GATT_PERMIT_READ | GATT_PERMIT_WRITE, 0, (uint8_t *)s_studio_ctrl_cccd},

    /* Status/Read Characteristic (Read + Notify + CCCD) */
    {{ATT_BT_UUID_SIZE, characterUUID},        GATT_PERMIT_READ, 0, &s_studio_status_props},
    {{ATT_UUID_SIZE,    s_uuid_studio_status}, GATT_PERMIT_READ, 0, s_studio_last_ack},
    {{ATT_BT_UUID_SIZE, clientCharCfgUUID},    GATT_PERMIT_READ | GATT_PERMIT_WRITE, 0, (uint8_t *)s_studio_status_cccd}
};

/* GAP yayin verileri */
static uint8_t s_adv_data[] = {
    0x02u, GAP_ADTYPE_FLAGS, GAP_ADTYPE_FLAGS_GENERAL | GAP_ADTYPE_FLAGS_BREDR_NOT_SUPPORTED,
    0x03u, GAP_ADTYPE_APPEARANCE, LO_UINT16(GAP_APPEARE_HID_KEYBOARD), HI_UINT16(GAP_APPEARE_HID_KEYBOARD),
    0x05u, GAP_ADTYPE_16BIT_MORE,
    LO_UINT16(HID_SERV_UUID), HI_UINT16(HID_SERV_UUID),
    LO_UINT16(BATT_SERV_UUID), HI_UINT16(BATT_SERV_UUID)
};

static uint8_t s_scan_rsp_data[] = {
    0x0Cu, GAP_ADTYPE_LOCAL_NAME_COMPLETE,
    'M', 'a', 'c', 'r', 'o', 'p', 'a', 'd', ' ', 'v', '2',
    0x05u, GAP_ADTYPE_SLAVE_CONN_INTERVAL_RANGE,
    LO_UINT16(BLE_HID_MIN_CONN_INTERVAL), HI_UINT16(BLE_HID_MIN_CONN_INTERVAL),
    LO_UINT16(BLE_HID_MAX_CONN_INTERVAL), HI_UINT16(BLE_HID_MAX_CONN_INTERVAL),
    0x02u, GAP_ADTYPE_POWER_LEVEL, 0x00u
};

static const uint8_t s_device_name[GAP_DEVICE_NAME_LEN] = "Macropad v2";

/* Modul durumu */
static struct {
    bool            stack_inited;
    bool            profile_inited;
    bool            gap_started;
    bool            active;
    bool            suspended;
    ble_hid_state_t state;
    uint8_t         task_id;
    uint16_t        conn_handle;
    uint8_t         host_leds;
    uint32_t        cccd_epoch;
} s_ble;

/* ---- Yardimci bildirim gonderici ---- */
typedef enum {
    BLE_NOTI_SENT     = 0,
    BLE_NOTI_CCCD_OFF = 1,
    BLE_NOTI_ERR      = 2
} ble_noti_rc_t;

static ble_noti_rc_t ble_send_gatt_noti_ex(uint16_t attr_handle,
                                           gattCharCfg_t *cccd_tbl,
                                           const uint8_t *data,
                                           uint8_t len)
{
    attHandleValueNoti_t noti;
    uint16_t cccd_val;
    bStatus_t st;

    if (!s_ble.active || s_ble.conn_handle == GAP_CONNHANDLE_INIT) {
        return BLE_NOTI_ERR;
    }

    cccd_val = GATTServApp_ReadCharCfg(s_ble.conn_handle, cccd_tbl);
    if ((cccd_val & GATT_CLIENT_CFG_NOTIFY) == 0u) {
        return BLE_NOTI_CCCD_OFF;
    }

    noti.pValue = GATT_bm_alloc(s_ble.conn_handle, ATT_HANDLE_VALUE_NOTI, len, NULL, 0);
    if (noti.pValue == NULL) {
        return BLE_NOTI_ERR;
    }

    noti.handle = attr_handle;
    noti.len    = len;
    tmos_memcpy(noti.pValue, data, len);

    st = GATT_Notification(s_ble.conn_handle, &noti, FALSE);
    if (st != SUCCESS) {
        GATT_bm_free((gattMsg_t *)&noti, ATT_HANDLE_VALUE_NOTI);
        return BLE_NOTI_ERR;
    }
    return BLE_NOTI_SENT;
}

/* ---- DIS GATT geri cagrisi ---- */
static bStatus_t dis_read_attr_cb(uint16_t conn_handle, gattAttribute_t *pAttr,
                                  uint8_t *pValue, uint16_t *pLen,
                                  uint16_t offset, uint16_t max_len, uint8_t method)
{
    uint16_t uuid;
    const uint8_t *src = NULL;
    uint16_t total = 0u;

    (void)conn_handle;
    (void)method;

    uuid = BUILD_UINT16(pAttr->type.uuid[0], pAttr->type.uuid[1]);
    switch (uuid) {
        case MANUFACTURER_NAME_UUID:
            src   = s_dis_mfg_name;
            total = (uint16_t)(sizeof(s_dis_mfg_name) - 1u);
            break;
        case MODEL_NUMBER_UUID:
            src   = s_dis_model_num;
            total = (uint16_t)(sizeof(s_dis_model_num) - 1u);
            break;
        case FIRMWARE_REV_UUID:
            src   = s_dis_fw_rev;
            total = (uint16_t)(sizeof(s_dis_fw_rev) - 1u);
            break;
        case PNP_ID_UUID:
            src   = s_dis_pnp_id;
            total = (uint16_t)sizeof(s_dis_pnp_id);
            break;
        default:
            return ATT_ERR_ATTR_NOT_FOUND;
    }

    if (offset >= total) {
        return ATT_ERR_INVALID_OFFSET;
    }
    *pLen = (uint16_t)((total - offset) > max_len ? max_len : (total - offset));
    tmos_memcpy(pValue, src + offset, *pLen);
    return SUCCESS;
}

static gattServiceCBs_t s_dis_cbs = {
    dis_read_attr_cb,
    NULL,
    NULL
};

/* ---- BAS GATT geri cagrilari ---- */
static bStatus_t bas_read_attr_cb(uint16_t conn_handle, gattAttribute_t *pAttr,
                                  uint8_t *pValue, uint16_t *pLen,
                                  uint16_t offset, uint16_t max_len, uint8_t method)
{
    uint16_t uuid;

    (void)conn_handle;
    (void)max_len;
    (void)method;

    if (offset > 0u) {
        return ATT_ERR_ATTR_NOT_LONG;
    }

    uuid = BUILD_UINT16(pAttr->type.uuid[0], pAttr->type.uuid[1]);
    if (uuid == BATT_LEVEL_UUID) {
        *pLen     = 1u;
        pValue[0] = s_bas_level;
        return SUCCESS;
    }
    if (uuid == GATT_REPORT_REF_UUID) {
        *pLen = 2u;
        tmos_memcpy(pValue, pAttr->pValue, 2u);
        return SUCCESS;
    }
    return ATT_ERR_ATTR_NOT_FOUND;
}

static bStatus_t bas_write_attr_cb(uint16_t conn_handle, gattAttribute_t *pAttr,
                                   uint8_t *pValue, uint16_t len,
                                   uint16_t offset, uint8_t method)
{
    uint16_t uuid;

    (void)method;
    uuid = BUILD_UINT16(pAttr->type.uuid[0], pAttr->type.uuid[1]);
    if (uuid == GATT_CLIENT_CHAR_CFG_UUID) {
        return GATTServApp_ProcessCCCWriteReq(conn_handle, pAttr, pValue, len,
                                              offset, GATT_CLIENT_CFG_NOTIFY);
    }
    return ATT_ERR_ATTR_NOT_FOUND;
}

static gattServiceCBs_t s_bas_cbs = {
    bas_read_attr_cb,
    bas_write_attr_cb,
    NULL
};

/* ---- HID GATT geri cagrilari ---- */
static bStatus_t hid_read_attr_cb(uint16_t conn_handle, gattAttribute_t *pAttr,
                                  uint8_t *pValue, uint16_t *pLen,
                                  uint16_t offset, uint16_t max_len, uint8_t method)
{
    uint16_t uuid;

    (void)conn_handle;
    (void)method;

    uuid = BUILD_UINT16(pAttr->type.uuid[0], pAttr->type.uuid[1]);

    if (uuid == REPORT_MAP_UUID) {
        uint16_t total = (uint16_t)sizeof(s_ble_hid_report_map);
        if (offset > total) {
            return ATT_ERR_INVALID_OFFSET;
        }
        *pLen = (uint16_t)((total - offset) > max_len ? max_len : (total - offset));
        if (*pLen > 0u) {
            tmos_memcpy(pValue, s_ble_hid_report_map + offset, *pLen);
        }
        return SUCCESS;
    }

    if (offset > 0u) {
        return ATT_ERR_ATTR_NOT_LONG;
    }

    switch (uuid) {
        case HID_INFORMATION_UUID:
            *pLen = (uint16_t)sizeof(s_hid_info_val);
            tmos_memcpy(pValue, s_hid_info_val, *pLen);
            return SUCCESS;

        case PROTOCOL_MODE_UUID:
            *pLen     = 1u;
            pValue[0] = s_hid_proto_mode_val;
            return SUCCESS;

        case GATT_REPORT_REF_UUID:
        case GATT_EXT_REPORT_REF_UUID:
            *pLen = 2u;
            tmos_memcpy(pValue, pAttr->pValue, 2u);
            return SUCCESS;

        case BOOT_KEY_INPUT_UUID:
            *pLen = BLE_HID_BOOT_KBD_SIZE;
            tmos_memcpy(pValue, s_hid_boot_in_val, BLE_HID_BOOT_KBD_SIZE);
            return SUCCESS;

        case BOOT_KEY_OUTPUT_UUID:
            *pLen     = 1u;
            pValue[0] = s_hid_boot_out_val;
            return SUCCESS;

        case REPORT_UUID:
            if (pAttr->pValue == s_hid_kbd_in_val) {
                *pLen = PROTO_HID_KEYBOARD_SIZE;
                tmos_memcpy(pValue, s_hid_kbd_in_val, PROTO_HID_KEYBOARD_SIZE);
                return SUCCESS;
            }
            if (pAttr->pValue == &s_hid_kbd_out_val) {
                *pLen     = 1u;
                pValue[0] = s_hid_kbd_out_val;
                return SUCCESS;
            }
            if (pAttr->pValue == s_hid_con_in_val) {
                *pLen = PROTO_HID_CONSUMER_SIZE;
                tmos_memcpy(pValue, s_hid_con_in_val, PROTO_HID_CONSUMER_SIZE);
                return SUCCESS;
            }
            if (pAttr->pValue == s_hid_gp_in_val) {
                *pLen = PROTO_HID_GAMEPAD_SIZE;
                tmos_memcpy(pValue, s_hid_gp_in_val, PROTO_HID_GAMEPAD_SIZE);
                return SUCCESS;
            }
            return ATT_ERR_ATTR_NOT_FOUND;

        default:
            return ATT_ERR_ATTR_NOT_FOUND;
    }
}

static bStatus_t hid_write_attr_cb(uint16_t conn_handle, gattAttribute_t *pAttr,
                                   uint8_t *pValue, uint16_t len,
                                   uint16_t offset, uint8_t method)
{
    uint16_t uuid;

    (void)method;
    uuid = BUILD_UINT16(pAttr->type.uuid[0], pAttr->type.uuid[1]);

    if (uuid == GATT_CLIENT_CHAR_CFG_UUID) {
        bStatus_t st = GATTServApp_ProcessCCCWriteReq(conn_handle, pAttr, pValue, len,
                                                      offset, GATT_CLIENT_CFG_NOTIFY);
        if (st == SUCCESS) {
            s_ble.cccd_epoch++;
            if (s_ble.cccd_epoch == 0u) {
                s_ble.cccd_epoch = 1u;
            }
        }
        return st;
    }

    if (offset > 0u) {
        return ATT_ERR_ATTR_NOT_LONG;
    }

    switch (uuid) {
        case HID_CTRL_PT_UUID:
            if (len != 1u) {
                return ATT_ERR_INVALID_VALUE_SIZE;
            }
            s_hid_ctrl_pt_val = pValue[0];
            if (pValue[0] == BLE_HID_CMD_SUSPEND) {
                s_ble.suspended = true;
                if (s_ble.state == BLE_HID_STATE_CONNECTED) {
                    s_ble.state = BLE_HID_STATE_SUSPENDED;
                }
            } else if (pValue[0] == BLE_HID_CMD_EXIT_SUSPEND) {
                s_ble.suspended = false;
                if (s_ble.state == BLE_HID_STATE_SUSPENDED) {
                    s_ble.state = BLE_HID_STATE_CONNECTED;
                }
            }
            return SUCCESS;

        case PROTOCOL_MODE_UUID:
            if (len != 1u) {
                return ATT_ERR_INVALID_VALUE_SIZE;
            }
            if (pValue[0] != BLE_HID_PROTOCOL_BOOT && pValue[0] != BLE_HID_PROTOCOL_REPORT) {
                return ATT_ERR_INVALID_VALUE;
            }
            s_hid_proto_mode_val = pValue[0];
            return SUCCESS;

        case REPORT_UUID:
            if (pAttr->pValue == &s_hid_kbd_out_val) {
                if (len != 1u) {
                    return ATT_ERR_INVALID_VALUE_SIZE;
                }
                s_hid_kbd_out_val = pValue[0];
                s_ble.host_leds   = pValue[0];
                return SUCCESS;
            }
            return ATT_ERR_WRITE_NOT_PERMITTED;

        case BOOT_KEY_OUTPUT_UUID:
            if (len != 1u) {
                return ATT_ERR_INVALID_VALUE_SIZE;
            }
            s_hid_boot_out_val = pValue[0];
            s_ble.host_leds    = pValue[0];
            return SUCCESS;

        default:
            return ATT_ERR_ATTR_NOT_FOUND;
    }
}

static gattServiceCBs_t s_hid_cbs = {
    hid_read_attr_cb,
    hid_write_attr_cb,
    NULL
};

/* ---- Studio Control GATT geri cagrilari ---- */
static bStatus_t studio_read_attr_cb(uint16_t conn_handle, gattAttribute_t *pAttr,
                                     uint8_t *pValue, uint16_t *pLen,
                                     uint16_t offset, uint16_t max_len, uint8_t method)
{
    uint16_t copy_len;

    (void)conn_handle;
    (void)method;

    if (offset > 0u) {
        return ATT_ERR_ATTR_NOT_LONG;
    }

    if (pAttr->type.len == ATT_UUID_SIZE &&
        memcmp(pAttr->type.uuid, s_uuid_studio_status, ATT_UUID_SIZE) == 0) {
        copy_len = (max_len < BLE_STUDIO_ACK_SIZE) ? max_len : (uint16_t)BLE_STUDIO_ACK_SIZE;
        *pLen = copy_len;
        if (copy_len > 0u) {
            tmos_memcpy(pValue, s_studio_last_ack, copy_len);
        }
        return SUCCESS;
    }

    return ATT_ERR_ATTR_NOT_FOUND;
}

static bStatus_t studio_write_attr_cb(uint16_t conn_handle, gattAttribute_t *pAttr,
                                      uint8_t *pValue, uint16_t len,
                                      uint16_t offset, uint8_t method)
{
    (void)method;

    if (pAttr->type.len == ATT_BT_UUID_SIZE) {
        uint16_t uuid = BUILD_UINT16(pAttr->type.uuid[0], pAttr->type.uuid[1]);
        if (uuid == GATT_CLIENT_CHAR_CFG_UUID) {
            return GATTServApp_ProcessCCCWriteReq(conn_handle, pAttr, pValue, len,
                                                  offset, GATT_CLIENT_CFG_NOTIFY);
        }
        return ATT_ERR_ATTR_NOT_FOUND;
    }

    if (pAttr->type.len == ATT_UUID_SIZE &&
        memcmp(pAttr->type.uuid, s_uuid_studio_ctrl, ATT_UUID_SIZE) == 0) {
        uint8_t ack[BLE_STUDIO_ACK_SIZE];

        if (offset > 0u) {
            return ATT_ERR_ATTR_NOT_LONG;
        }
        if (!ble_hid_handle_studio_frame(pValue, (size_t)len, ack)) {
            return (len < BLE_STUDIO_HEADER_SIZE) ? ATT_ERR_INVALID_VALUE_SIZE
                                                  : ATT_ERR_INVALID_VALUE;
        }

        (void)ble_send_gatt_noti_ex(s_studio_attr_tbl[STUDIO_IDX_STATUS_VAL].handle,
                                    s_studio_status_cccd,
                                    ack,
                                    BLE_STUDIO_ACK_SIZE);
        (void)ble_send_gatt_noti_ex(s_studio_attr_tbl[STUDIO_IDX_CTRL_VAL].handle,
                                    s_studio_ctrl_cccd,
                                    ack,
                                    BLE_STUDIO_ACK_SIZE);
        return SUCCESS;
    }

    return ATT_ERR_ATTR_NOT_FOUND;
}

static gattServiceCBs_t s_studio_cbs = {
    studio_read_attr_cb,
    studio_write_attr_cb,
    NULL
};

/* ---- GAP / Bond geri cagrilari ---- */
static void ble_hid_gap_state_cb(gapRole_States_t new_state, gapRoleEvent_t *pEvent)
{
    switch (new_state & GAPROLE_STATE_ADV_MASK) {
        case GAPROLE_STARTED: {
            uint8_t own_addr[6];
            GAPRole_GetParameter(GAPROLE_BD_ADDR, own_addr);
            GAP_ConfigDeviceAddr(ADDRTYPE_STATIC, own_addr);
            if (s_ble.active) {
                s_ble.state = BLE_HID_STATE_IDLE;
            }
            break;
        }

        case GAPROLE_ADVERTISING:
            if (s_ble.active) {
                s_ble.state = BLE_HID_STATE_ADVERTISING;
            }
            break;

        case GAPROLE_CONNECTED:
            if (pEvent != NULL && pEvent->gap.opcode == GAP_LINK_ESTABLISHED_EVENT) {
                gapEstLinkReqEvent_t *ev = (gapEstLinkReqEvent_t *)pEvent;
                s_ble.conn_handle = ev->connectionHandle;
                s_ble.suspended   = false;
                s_ble.state       = BLE_HID_STATE_CONNECTED;
                tmos_start_task(s_ble.task_id, BLE_HID_EVT_PARAM_UPDATE, BLE_HID_PARAM_UPDATE_DELAY);
                tmos_start_task(s_ble.task_id, BLE_HID_EVT_PHY_UPDATE, BLE_HID_PHY_UPDATE_DELAY);
            }
            break;

        case GAPROLE_WAITING:
            s_ble.conn_handle = GAP_CONNHANDLE_INIT;
            s_ble.suspended   = false;
            s_ble.cccd_epoch  = 0u;
            GATTServApp_InitCharCfg(INVALID_CONNHANDLE, s_bas_cccd);
            GATTServApp_InitCharCfg(INVALID_CONNHANDLE, s_hid_kbd_in_cccd);
            GATTServApp_InitCharCfg(INVALID_CONNHANDLE, s_hid_con_in_cccd);
            GATTServApp_InitCharCfg(INVALID_CONNHANDLE, s_hid_gp_in_cccd);
            GATTServApp_InitCharCfg(INVALID_CONNHANDLE, s_hid_boot_in_cccd);
            GATTServApp_InitCharCfg(INVALID_CONNHANDLE, s_studio_ctrl_cccd);
            GATTServApp_InitCharCfg(INVALID_CONNHANDLE, s_studio_status_cccd);

            if (s_ble.active) {
                uint8_t adv_en = TRUE;
                s_ble.state = BLE_HID_STATE_ADVERTISING;
                GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(adv_en), &adv_en);
            } else {
                s_ble.state = BLE_HID_STATE_OFF;
            }
            break;

        case GAPROLE_ERROR:
            s_ble.conn_handle = GAP_CONNHANDLE_INIT;
            s_ble.state       = s_ble.active ? BLE_HID_STATE_IDLE : BLE_HID_STATE_OFF;
            break;

        default:
            break;
    }
}

static gapRolesCBs_t s_gap_role_cbs = {
    ble_hid_gap_state_cb,
    NULL,
    NULL
};

static gapBondCBs_t s_gap_bond_cbs = {
    NULL,
    NULL,
    NULL
};

static uint16_t ble_hid_process_event(uint8_t task_id, uint16_t events)
{
    (void)task_id;

    if ((events & SYS_EVENT_MSG) != 0u) {
        uint8_t *msg = tmos_msg_receive(s_ble.task_id);
        if (msg != NULL) {
            tmos_msg_deallocate(msg);
        }
        return (uint16_t)(events ^ SYS_EVENT_MSG);
    }

    if ((events & BLE_HID_EVT_START_DEVICE) != 0u) {
        if (s_ble.active && !s_ble.gap_started) {
            GAPRole_PeripheralStartDevice(s_ble.task_id, &s_gap_bond_cbs, &s_gap_role_cbs);
            s_ble.gap_started = true;
        }
        return (uint16_t)(events ^ BLE_HID_EVT_START_DEVICE);
    }

    if ((events & BLE_HID_EVT_PARAM_UPDATE) != 0u) {
        if (s_ble.active && s_ble.conn_handle != GAP_CONNHANDLE_INIT) {
            GAPRole_PeripheralConnParamUpdateReq(s_ble.conn_handle,
                                                 BLE_HID_MIN_CONN_INTERVAL,
                                                 BLE_HID_MAX_CONN_INTERVAL,
                                                 BLE_HID_SLAVE_LATENCY,
                                                 BLE_HID_CONN_TIMEOUT,
                                                 s_ble.task_id);
        }
        return (uint16_t)(events ^ BLE_HID_EVT_PARAM_UPDATE);
    }

    if ((events & BLE_HID_EVT_PHY_UPDATE) != 0u) {
        if (s_ble.active && s_ble.conn_handle != GAP_CONNHANDLE_INIT) {
            (void)GAPRole_UpdatePHY(s_ble.conn_handle, 0u,
                                    GAP_PHY_BIT_LE_2M, GAP_PHY_BIT_LE_2M, 0u);
        }
        return (uint16_t)(events ^ BLE_HID_EVT_PHY_UPDATE);
    }

    return 0u;
}

/*
 * CH58x_BLEInit() ve HAL_Init() yan etkilerine karsi koruma:
 *  1) MCU.c:116-117 SysTick->CMP'yi 0xFFFFFFFF yapip SysTick_IRQn'i kapatir ->
 *     sys_boot.c 1 ms SysTick zamanlayicisini kaydedip aninda geri yukleriz.
 *  2) RTC.c:176 (CLK_OSC32K=0) RB_CLK_INT32K_PON bitini temizleyip LSI'yi kapatir ->
 *     CH58x_sys.c:710 uyarinca IWDG LSI gerektirdiginden LSI'yi tekrar acariz.
 */
#if defined(RF_8K) && (RF_8K != 0)
extern void sys_boot_systick_pause(void);
extern void sys_boot_systick_resync(void);
#endif

bool ble_hid_stack_init(void)
{
    if (!s_ble.stack_inited) {
#if !defined(RF_8K) || (RF_8K == 0)
        uint32_t saved_cmp;
        uint32_t saved_ctlr;
#endif

        /* RTC.c HAL_TimeInit (CLK_OSC32K=0) 32 kHz kaynagini kosulsuz LSE'ye cevirir.
         * sys_boot LSE baslatamayip LSI'ya dustuyse (X1 arizasi) RTC/TMOS durur ve
         * BLE zamanlamasi calismaz -> yigini hic baslatma (kilitlenme yerine reddet). */
        if ((R8_CK32K_CONFIG & RB_CLK_OSC32K_XT) == 0u) {
            return false;
        }

#if defined(RF_8K) && (RF_8K != 0)
        sys_boot_systick_pause();
        CH58x_BLEInit();
        /* CH58x_BLEInit ve HAL_Init sonrasi serbest 32-bit sayaci ve s_last_cnt'i senkronla */
        sys_boot_systick_resync();

        sys_boot_systick_pause();
        HAL_Init();
        sys_boot_systick_resync();
#else
        saved_cmp  = SysTick->CMP;
        saved_ctlr = SysTick->CTLR;

        CH58x_BLEInit();

        /* sys_boot.c 1 ms SysTick zamanlayicisini ve kesmesini koru */
        SysTick->CTLR = 0u;
        SysTick->CNTL = 0u;
        SysTick->SR   = 0u;
        SysTick->CMP  = saved_cmp;
        SysTick->CTLR = saved_ctlr;
        if ((saved_ctlr & SysTick_CTLR_STIE) != 0u) {
            PFIC_ClearPendingIRQ(SysTick_IRQn);
            PFIC_EnableIRQ(SysTick_IRQn);
        }

        HAL_Init();
#endif

        /* RTC.c:176 LSI'yi kapattiysa IWDG icin tekrar ac (LSE secimini bozma) */
        LClk32K_Cfg(Clk32K_LSI, ENABLE);

        s_ble.stack_inited = true;
    }
    return true;
}

static bool ble_stack_init_once(void)
{
    if (!ble_hid_stack_init()) {
        return false;
    }

    if (!s_ble.profile_inited) {
        uint8_t adv_en   = FALSE;
        uint32_t passkey = 0u;
        uint8_t pair_mode = GAPBOND_PAIRING_MODE_WAIT_FOR_REQ;
        uint8_t mitm     = FALSE;
        uint8_t io_cap   = GAPBOND_IO_CAP_NO_INPUT_NO_OUTPUT;
        uint8_t bonding  = TRUE;

        GAPRole_PeripheralInit();
        s_ble.task_id = TMOS_ProcessEventRegister(ble_hid_process_event);

        /* GAP / GATT cekirdek servisleri */
        GGS_AddService(GATT_ALL_SERVICES);
        GATTServApp_AddService(GATT_ALL_SERVICES);
        GGS_SetParameter(GGS_DEVICE_NAME_ATT, GAP_DEVICE_NAME_LEN, (void *)s_device_name);

        /* DIS (0x180A) */
        GATTServApp_RegisterService(s_dis_attr_tbl,
                                    GATT_NUM_ATTRS(s_dis_attr_tbl),
                                    GATT_MAX_ENCRYPT_KEY_SIZE,
                                    &s_dis_cbs);

        /* BAS (0x180F) */
        GATTServApp_InitCharCfg(INVALID_CONNHANDLE, s_bas_cccd);
        GATTServApp_RegisterService(s_bas_attr_tbl,
                                    GATT_NUM_ATTRS(s_bas_attr_tbl),
                                    GATT_MAX_ENCRYPT_KEY_SIZE,
                                    &s_bas_cbs);

        /* HID (0x1812) + BAS include */
        GATTServApp_InitCharCfg(INVALID_CONNHANDLE, s_hid_kbd_in_cccd);
        GATTServApp_InitCharCfg(INVALID_CONNHANDLE, s_hid_con_in_cccd);
        GATTServApp_InitCharCfg(INVALID_CONNHANDLE, s_hid_gp_in_cccd);
        GATTServApp_InitCharCfg(INVALID_CONNHANDLE, s_hid_boot_in_cccd);
        s_hid_included_bas = GATT_SERVICE_HANDLE(s_bas_attr_tbl);
        GATTServApp_RegisterService(s_hid_attr_tbl,
                                    GATT_NUM_ATTRS(s_hid_attr_tbl),
                                    GATT_MAX_ENCRYPT_KEY_SIZE,
                                    &s_hid_cbs);

        /* v2 Studio Control Service (128-bit UUID) */
        GATTServApp_InitCharCfg(INVALID_CONNHANDLE, s_studio_ctrl_cccd);
        GATTServApp_InitCharCfg(INVALID_CONNHANDLE, s_studio_status_cccd);
        GATTServApp_RegisterService(s_studio_attr_tbl,
                                    GATT_NUM_ATTRS(s_studio_attr_tbl),
                                    GATT_MAX_ENCRYPT_KEY_SIZE,
                                    &s_studio_cbs);

        /* GAP Bond Manager (Just Works + Bonding -> BLE_SNV) */
        GAPBondMgr_SetParameter(GAPBOND_PERI_DEFAULT_PASSCODE, sizeof(passkey), &passkey);
        GAPBondMgr_SetParameter(GAPBOND_PERI_PAIRING_MODE, sizeof(pair_mode), &pair_mode);
        GAPBondMgr_SetParameter(GAPBOND_PERI_MITM_PROTECTION, sizeof(mitm), &mitm);
        GAPBondMgr_SetParameter(GAPBOND_PERI_IO_CAPABILITIES, sizeof(io_cap), &io_cap);
        GAPBondMgr_SetParameter(GAPBOND_PERI_BONDING_ENABLED, sizeof(bonding), &bonding);

        /* GAP Advertising verileri (baslangicta kapali, ble_hid_start() ile acilir) */
        GAPRole_SetParameter(GAPROLE_ADVERT_DATA, sizeof(s_adv_data), s_adv_data);
        GAPRole_SetParameter(GAPROLE_SCAN_RSP_DATA, sizeof(s_scan_rsp_data), s_scan_rsp_data);
        GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(adv_en), &adv_en);

        /* Yayin araligi 30..50 ms (SDK hiddev HID_HIGH_ADV_INT 32/48 benzeri; sinirsiz
         * genel kesfedilebilir). Akim etkisi dogrulanmadi. */
        GAP_SetParamValue(TGAP_DISC_ADV_INT_MIN, BLE_HID_ADV_INT_MIN);
        GAP_SetParamValue(TGAP_DISC_ADV_INT_MAX, BLE_HID_ADV_INT_MAX);

        tmos_set_event(s_ble.task_id, BLE_HID_EVT_START_DEVICE);
        s_ble.profile_inited = true;
    }
    return true;
}

void ble_hid_init(void)
{
    memset(&s_ble, 0, sizeof(s_ble));
    s_ble.state       = BLE_HID_STATE_OFF;
    s_ble.task_id     = INVALID_TASK_ID;
    s_ble.conn_handle = GAP_CONNHANDLE_INIT;
    memset(s_hid_kbd_in_val, 0, sizeof(s_hid_kbd_in_val));
    memset(s_hid_con_in_val, 0, sizeof(s_hid_con_in_val));
    memset(s_hid_gp_in_val, 0, sizeof(s_hid_gp_in_val));
    memset(s_hid_boot_in_val, 0, sizeof(s_hid_boot_in_val));
    memset(s_studio_last_ack, 0, sizeof(s_studio_last_ack));
}

void ble_hid_set_stack_inited(bool inited)
{
    s_ble.stack_inited = inited;
}

bool ble_hid_is_stack_inited(void)
{
    return s_ble.stack_inited;
}

bool ble_hid_start(void)
{
    uint8_t adv_en = TRUE;

    if (s_ble.active) {
        return true;
    }
    if (!ble_stack_init_once()) {
        s_ble.state = BLE_HID_STATE_OFF;
        return false;
    }

    /* transport_mgr zaten RFRole_Stop + SwitchMode(BLE) uyguladi; tek basina
     * cagrildiginda da radyo BLE kipinde olsun (BLE kipindeyse zararsiz). */
    (void)RFRole_SwitchMode(RFIP_MODE_BLE);
    s_ble.active    = true;
    s_ble.suspended = false;
    s_ble.state     = BLE_HID_STATE_ADVERTISING;

    if (!s_ble.gap_started) {
        tmos_set_event(s_ble.task_id, BLE_HID_EVT_START_DEVICE);
    }
    GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(adv_en), &adv_en);
    return true;
}

void ble_hid_stop(void)
{
    uint8_t adv_en = FALSE;

    if (!s_ble.active) {
        return;
    }

    if (s_ble.conn_handle != GAP_CONNHANDLE_INIT) {
        uint32_t t0;

        /* Serbest birakma bildirimi kuyruga girsin, sonra baglantiyi kapat */
        (void)ble_hid_send_release_all();
        TMOS_SystemProcess();
        GAPRole_TerminateLink(s_ble.conn_handle);

        /* active=false: GAPROLE_WAITING geri cagrisi yayini yeniden acmaz.
         * RFRole_SwitchMode "idle" ister -> link kapanana kadar (en fazla ~100 ms)
         * TMOS'u isle. IWDG ~2 s oldugundan besleme gerekmez. */
        s_ble.active = false;
        GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(adv_en), &adv_en);
        t0 = TMOS_GetSystemClock();
        while (s_ble.conn_handle != GAP_CONNHANDLE_INIT &&
               (uint32_t)(TMOS_GetSystemClock() - t0) < BLE_HID_STOP_TIMEOUT_TICKS) {
            TMOS_SystemProcess();
        }
    } else {
        s_ble.active = false;
        GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(adv_en), &adv_en);
        /* Yayin kapatma olayinin islenmesi icin tek TMOS adimi */
        TMOS_SystemProcess();
    }

    (void)RFRole_Stop();
    s_ble.conn_handle = GAP_CONNHANDLE_INIT;
    s_ble.suspended   = false;
    s_ble.cccd_epoch  = 0u;
    s_ble.state       = BLE_HID_STATE_OFF;
}

void ble_hid_poll(void)
{
    if (!s_ble.active || !s_ble.stack_inited) {
        return;
    }
    TMOS_SystemProcess();
}

uint8_t ble_hid_send_reports_ex(const ble_hid_reports_t *rpts)
{
    uint8_t ok_mask = 0u;
    ble_noti_rc_t rc;

    if (rpts == NULL || !s_ble.active || s_ble.conn_handle == GAP_CONNHANDLE_INIT) {
        return 0u;
    }

    if (rpts->send_kbd) {
        memcpy(s_hid_kbd_in_val, rpts->kbd, PROTO_HID_KEYBOARD_SIZE);
        if (s_hid_proto_mode_val == BLE_HID_PROTOCOL_BOOT) {
            ble_hid_nkro_to_boot6(rpts->kbd, s_hid_boot_in_val);
            rc = ble_send_gatt_noti_ex(s_hid_attr_tbl[HID_IDX_BOOT_IN_VAL].handle,
                                       s_hid_boot_in_cccd,
                                       s_hid_boot_in_val,
                                       BLE_HID_BOOT_KBD_SIZE);
        } else {
            rc = ble_send_gatt_noti_ex(s_hid_attr_tbl[HID_IDX_KBD_IN_VAL].handle,
                                       s_hid_kbd_in_cccd,
                                       s_hid_kbd_in_val,
                                       PROTO_HID_KEYBOARD_SIZE);
        }
        if (rc != BLE_NOTI_ERR) {
            ok_mask |= BLE_HID_CH_KBD;
        }
    }

    if (rpts->send_consumer) {
        memcpy(s_hid_con_in_val, rpts->consumer, PROTO_HID_CONSUMER_SIZE);
        rc = ble_send_gatt_noti_ex(s_hid_attr_tbl[HID_IDX_CON_IN_VAL].handle,
                                   s_hid_con_in_cccd,
                                   s_hid_con_in_val,
                                   PROTO_HID_CONSUMER_SIZE);
        if (rc != BLE_NOTI_ERR) {
            ok_mask |= BLE_HID_CH_CONSUMER;
        }
    }

    if (rpts->send_gamepad) {
        memcpy(s_hid_gp_in_val, rpts->gamepad, PROTO_HID_GAMEPAD_SIZE);
        rc = ble_send_gatt_noti_ex(s_hid_attr_tbl[HID_IDX_GP_IN_VAL].handle,
                                   s_hid_gp_in_cccd,
                                   s_hid_gp_in_val,
                                   PROTO_HID_GAMEPAD_SIZE);
        if (rc != BLE_NOTI_ERR) {
            ok_mask |= BLE_HID_CH_GAMEPAD;
        }
    }

    return ok_mask;
}

bool ble_hid_send_reports(const ble_hid_reports_t *rpts)
{
    uint8_t want = 0u;
    uint8_t got;

    if (rpts == NULL || !s_ble.active || s_ble.conn_handle == GAP_CONNHANDLE_INIT) {
        return false;
    }
    if (rpts->send_kbd) {
        want |= BLE_HID_CH_KBD;
    }
    if (rpts->send_consumer) {
        want |= BLE_HID_CH_CONSUMER;
    }
    if (rpts->send_gamepad) {
        want |= BLE_HID_CH_GAMEPAD;
    }
    if (want == 0u) {
        return true;
    }
    got = ble_hid_send_reports_ex(rpts);
    return ((got & want) == want);
}

uint32_t ble_hid_cccd_epoch(void)
{
    return s_ble.cccd_epoch;
}

bool ble_hid_send_release_all(void)
{
    ble_hid_reports_t zero;

    memset(&zero, 0, sizeof(zero));
    zero.send_kbd      = true;
    zero.send_consumer = true;
    zero.send_gamepad  = true;
    return ble_hid_send_reports(&zero);
}

bool ble_hid_update_battery(uint8_t pct)
{
    if (pct > 100u) {
        return false;
    }
    if (pct == s_bas_level) {
        return true;
    }
    s_bas_level = pct;
    if (s_ble.active && s_ble.conn_handle != GAP_CONNHANDLE_INIT) {
        return (ble_send_gatt_noti_ex(s_bas_attr_tbl[BAS_IDX_LEVEL_VAL].handle,
                                      s_bas_cccd,
                                      &s_bas_level,
                                      1u) == BLE_NOTI_SENT);
    }
    return true;
}

bool ble_hid_erase_bonds(void)
{
    if (!s_ble.profile_inited) {
        return false;
    }
    return (GAPBondMgr_SetParameter(GAPBOND_ERASE_ALLBONDS, 0u, NULL) == SUCCESS);
}

bool ble_hid_select_slot(uint8_t slot)
{
    uint8_t adv_en = TRUE;

    if (slot >= BLE_HID_SLOT_COUNT) {
        return false;
    }
    s_ble_slot = slot;
    s_ble_pairing_active = false;
    if (s_ble.active) {
        if (s_ble.conn_handle != GAP_CONNHANDLE_INIT) {
            (void)ble_hid_send_release_all();
            TMOS_SystemProcess();
            GAPRole_TerminateLink(s_ble.conn_handle);
        }
        GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(adv_en), &adv_en);
    }
    return true;
}

bool ble_hid_start_pairing(uint32_t now_ms)
{
    uint8_t adv_en = TRUE;

    s_ble_pairing_until_ms = now_ms + BLE_HID_PAIRING_WINDOW_MS;
    s_ble_pairing_active   = true;
    if (s_ble.active) {
        if (s_ble.conn_handle != GAP_CONNHANDLE_INIT) {
            (void)ble_hid_send_release_all();
            TMOS_SystemProcess();
            GAPRole_TerminateLink(s_ble.conn_handle);
        }
        GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(adv_en), &adv_en);
    }
    return true;
}

void ble_hid_reconnect_request(void)
{
    uint8_t adv_en = TRUE;

    if (s_ble.active && s_ble.conn_handle == GAP_CONNHANDLE_INIT &&
        s_ble.state != BLE_HID_STATE_ADVERTISING) {
        GAPRole_SetParameter(GAPROLE_ADVERT_ENABLED, sizeof(adv_en), &adv_en);
    }
}

ble_hid_state_t ble_hid_get_state(void)
{
    return s_ble.state;
}

bool ble_hid_is_active(void)
{
    return s_ble.active;
}

bool ble_hid_is_connected(void)
{
    return (s_ble.active &&
            (s_ble.state == BLE_HID_STATE_CONNECTED || s_ble.state == BLE_HID_STATE_SUSPENDED) &&
            s_ble.conn_handle != GAP_CONNHANDLE_INIT);
}

uint8_t ble_hid_get_host_leds(void)
{
    return s_ble.host_leds;
}

bool ble_hid_radio_stop(void)
{
    if (!s_ble.stack_inited) {
        return true;
    }
    return (RFRole_Stop() == SUCCESS);
}

bool ble_hid_radio_switch_mode(uint8_t rfip_mode)
{
    if (!s_ble.stack_inited) {
        return true;
    }
    return (RFRole_SwitchMode(rfip_mode) == SUCCESS);
}

#else /* !BOARD_BLE_ENABLE || HOST_TEST: Hafif Stub */

static bool    s_stub_stack_inited = false;
static bool    s_stub_active       = false;
static uint8_t s_stub_batt_pct     = 100u;

void ble_hid_init(void)
{
    s_stub_stack_inited = false;
    s_stub_active       = false;
    s_stub_batt_pct     = 100u;
    memset(s_studio_last_ack, 0, sizeof(s_studio_last_ack));
}

bool ble_hid_stack_init(void)
{
    return false;
}

void ble_hid_set_stack_inited(bool inited)
{
    s_stub_stack_inited = inited;
}

bool ble_hid_is_stack_inited(void)
{
    return s_stub_stack_inited;
}

bool ble_hid_start(void)
{
    s_stub_active = false;
    return false;
}

void ble_hid_stop(void)
{
    s_stub_active = false;
}

void ble_hid_poll(void)
{
}

bool ble_hid_send_reports(const ble_hid_reports_t *rpts)
{
    (void)rpts;
    return false;
}

uint8_t ble_hid_send_reports_ex(const ble_hid_reports_t *rpts)
{
    (void)rpts;
    return 0u;
}

uint32_t ble_hid_cccd_epoch(void)
{
    return 0u;
}

bool ble_hid_send_release_all(void)
{
    return false;
}

bool ble_hid_update_battery(uint8_t pct)
{
    if (pct > 100u) {
        return false;
    }
    s_stub_batt_pct = pct;
    return true;
}

bool ble_hid_erase_bonds(void)
{
    return false;
}

bool ble_hid_select_slot(uint8_t slot)
{
    if (slot >= BLE_HID_SLOT_COUNT) {
        return false;
    }
    s_ble_slot = slot;
    s_ble_pairing_active = false;
    return true;
}

bool ble_hid_start_pairing(uint32_t now_ms)
{
    s_ble_pairing_until_ms = now_ms + BLE_HID_PAIRING_WINDOW_MS;
    s_ble_pairing_active   = true;
    return true;
}

void ble_hid_reconnect_request(void)
{
}

ble_hid_state_t ble_hid_get_state(void)
{
    return BLE_HID_STATE_OFF;
}

bool ble_hid_is_active(void)
{
    return s_stub_active;
}

bool ble_hid_is_connected(void)
{
    return false;
}

uint8_t ble_hid_get_host_leds(void)
{
    return 0u;
}

bool ble_hid_radio_stop(void)
{
    return true;
}

bool ble_hid_radio_switch_mode(uint8_t rfip_mode)
{
    (void)rfip_mode;
    return true;
}

#endif /* BOARD_BLE_ENABLE && !HOST_TEST */
