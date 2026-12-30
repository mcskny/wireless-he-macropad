#include <stdio.h>
#include <string.h>
#include "ble_hid.h"
#include "rf_link.h"

/* Host birim testi: BLE Studio Control cerceve isleyici (ble_hid.c) */

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg)                                                      \
    do {                                                                      \
        if (cond) {                                                           \
            g_pass++;                                                         \
        } else {                                                              \
            g_fail++;                                                         \
            fprintf(stderr, "HATA [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
        }                                                                     \
    } while (0)

typedef struct {
    unsigned calls;
    uint8_t  last_type;
    uint16_t last_tx_id;
    uint8_t  last_len;
    bool     last_data_was_null;
    uint8_t  last_data[BLE_STUDIO_MAX_DATA_LEN];
    uint8_t  next_status;
} mock_studio_ctx_t;

static uint8_t mock_studio_cb(uint8_t type, uint16_t tx_id,
                              const uint8_t *data, uint8_t len,
                              void *ctx)
{
    mock_studio_ctx_t *m = (mock_studio_ctx_t *)ctx;

    m->calls++;
    m->last_type          = type;
    m->last_tx_id         = tx_id;
    m->last_len           = len;
    m->last_data_was_null = (data == NULL);
    memset(m->last_data, 0, sizeof(m->last_data));
    if (data != NULL && len > 0u) {
        size_t n = (len <= BLE_STUDIO_MAX_DATA_LEN) ? len : BLE_STUDIO_MAX_DATA_LEN;
        memcpy(m->last_data, data, n);
    }
    return m->next_status;
}

static void test_null_callback_returns_unsupported(void)
{
    uint8_t frame[7] = {
        BLE_STUDIO_PROTO_VERSION,
        RF_CTRL_TYPE_ACTIVE_LAYER,
        0x34u, 0x12u, /* tx_id = 0x1234 */
        2u,
        2u, 1u        /* katman=2, save=1 */
    };
    uint8_t ack[BLE_STUDIO_ACK_SIZE] = {0xAAu, 0xAAu, 0xAAu, 0xAAu};

    ble_hid_init();
    ble_hid_set_studio_cb(NULL, NULL);

    CHECK(BLE_STUDIO_STATUS_OK == RF_CTRL_STATUS_OK, "STATUS_OK sabit eslesmesi");
    CHECK(BLE_STUDIO_STATUS_BAD_ARG == RF_CTRL_STATUS_BAD_ARG, "STATUS_BAD_ARG sabit eslesmesi");
    CHECK(BLE_STUDIO_STATUS_UNSUPPORTED == RF_CTRL_STATUS_UNSUPPORTED,
          "STATUS_UNSUPPORTED sabit eslesmesi");
    CHECK(BLE_STUDIO_STATUS_BUSY == RF_CTRL_STATUS_BUSY, "STATUS_BUSY sabit eslesmesi");

    CHECK(ble_hid_handle_studio_frame(frame, sizeof(frame), ack),
          "NULL cb ile gecerli cerceve ACK uretmeli");
    CHECK(ack[0] == BLE_STUDIO_PROTO_VERSION, "ACK[0] = 0x01");
    CHECK(ack[1] == 0x34u, "ACK[1] = tx_id_lo (0x34)");
    CHECK(ack[2] == 0x12u, "ACK[2] = tx_id_hi (0x12)");
    CHECK(ack[3] == RF_CTRL_STATUS_UNSUPPORTED, "ACK[3] = RF_CTRL_STATUS_UNSUPPORTED (0x02)");

    /* out_ack == NULL iken de cokmemeli */
    CHECK(ble_hid_handle_studio_frame(frame, sizeof(frame), NULL),
          "out_ack == NULL guvenli olmali");
}

static void test_valid_layer_rgb_and_profile_chunks(void)
{
    mock_studio_ctx_t mock;
    uint8_t ack[BLE_STUDIO_ACK_SIZE];

    memset(&mock, 0, sizeof(mock));
    mock.next_status = RF_CTRL_STATUS_OK;
    ble_hid_set_studio_cb(mock_studio_cb, &mock);

    /* 1) Gecerli katman secimi (type=2, len=2: layer=3, persist=1, tx_id=0x0001) */
    {
        const uint8_t frame[7] = {
            0x01u, RF_CTRL_TYPE_ACTIVE_LAYER, 0x01u, 0x00u, 2u, 3u, 1u
        };
        memset(ack, 0xFF, sizeof(ack));
        CHECK(ble_hid_handle_studio_frame(frame, sizeof(frame), ack), "katman cercevesi kabul");
        CHECK(mock.calls == 1u, "katman callback 1 kez cagrilmali");
        CHECK(mock.last_type == RF_CTRL_TYPE_ACTIVE_LAYER, "katman type=2");
        CHECK(mock.last_tx_id == 0x0001u, "katman tx_id=0x0001");
        CHECK(mock.last_len == 2u, "katman data_len=2");
        CHECK(mock.last_data[0] == 3u && mock.last_data[1] == 1u, "katman payload eslesmeli");
        CHECK(ack[0] == 0x01u && ack[1] == 0x01u && ack[2] == 0x00u && ack[3] == RF_CTRL_STATUS_OK,
              "katman 4 B ACK dogru olmali");
    }

    /* 2) Gecerli RGB isik profili (type=1, len=7, tx_id=0xBEEF) */
    {
        const uint8_t frame[12] = {
            0x01u, RF_CTRL_TYPE_LIGHT_PROFILE, 0xEFu, 0xBEu, 7u,
            0x01u, 0xC8u, 0x11u, 0x22u, 0x33u, 0x01u, 0x00u
        };
        memset(ack, 0xFF, sizeof(ack));
        CHECK(ble_hid_handle_studio_frame(frame, sizeof(frame), ack), "RGB cercevesi kabul");
        CHECK(mock.calls == 2u, "RGB callback 2. cagri");
        CHECK(mock.last_type == RF_CTRL_TYPE_LIGHT_PROFILE, "RGB type=1");
        CHECK(mock.last_tx_id == 0xBEEFu, "RGB tx_id=0xBEEF");
        CHECK(mock.last_len == 7u, "RGB data_len=7");
        CHECK(memcmp(mock.last_data, &frame[5], 7u) == 0, "RGB 7 B payload eslesmeli");
        CHECK(ack[0] == 0x01u && ack[1] == 0xEFu && ack[2] == 0xBEu && ack[3] == RF_CTRL_STATUS_OK,
              "RGB 4 B ACK dogru olmali");
    }

    /* 3) Gecerli profil parcasi (type=4, ATT_MTU=23 uyumlu 20 B toplam: 5 B hdr + 15 B data) */
    {
        const uint8_t frame[20] = {
            0x01u, RF_CTRL_TYPE_PROFILE_CHUNK, 0x0Au, 0x00u, 15u,
            0x00u,             /* profile_id = 0 */
            0x04u, 0x03u,      /* total_len = 772 (LE) */
            0x10u, 0x00u,      /* offset = 16 (LE) */
            0xA0u, 0xA1u, 0xA2u, 0xA3u, 0xA4u,
            0xA5u, 0xA6u, 0xA7u, 0xA8u, 0xA9u
        };
        memset(ack, 0xFF, sizeof(ack));
        CHECK(ble_hid_handle_studio_frame(frame, sizeof(frame), ack), "profil parca cercevesi kabul");
        CHECK(mock.calls == 3u, "profil parca callback 3. cagri");
        CHECK(mock.last_type == RF_CTRL_TYPE_PROFILE_CHUNK, "profil parca type=4");
        CHECK(mock.last_tx_id == 0x000Au, "profil parca tx_id=0x000A");
        CHECK(mock.last_len == 15u, "profil parca data_len=15");
        CHECK(memcmp(mock.last_data, &frame[5], 15u) == 0, "profil parca payload eslesmeli");
        CHECK(ack[0] == 0x01u && ack[1] == 0x0Au && ack[2] == 0x00u && ack[3] == RF_CTRL_STATUS_OK,
              "profil parca 4 B ACK dogru olmali");
    }

    /* 4) Maksimum uzunluklu profil parca cercevesi (246 B data, toplam 251 B) */
    {
        uint8_t big_frame[BLE_STUDIO_HEADER_SIZE + BLE_STUDIO_MAX_DATA_LEN];
        unsigned i;

        big_frame[0] = BLE_STUDIO_PROTO_VERSION;
        big_frame[1] = RF_CTRL_TYPE_PROFILE_CHUNK;
        big_frame[2] = 0xFEu;
        big_frame[3] = 0xCAu;
        big_frame[4] = (uint8_t)BLE_STUDIO_MAX_DATA_LEN;
        for (i = 0u; i < BLE_STUDIO_MAX_DATA_LEN; i++) {
            big_frame[BLE_STUDIO_HEADER_SIZE + i] = (uint8_t)(i ^ 0x5Au);
        }
        memset(ack, 0xFF, sizeof(ack));
        CHECK(ble_hid_handle_studio_frame(big_frame, sizeof(big_frame), ack),
              "251 B maksimum cerceve kabul");
        CHECK(mock.calls == 4u, "maksimum cerceve callback 4. cagri");
        CHECK(mock.last_tx_id == 0xCAFEu, "maksimum cerceve tx_id=0xCAFE");
        CHECK(mock.last_len == BLE_STUDIO_MAX_DATA_LEN, "maksimum data_len=246");
        CHECK(memcmp(mock.last_data, &big_frame[5], BLE_STUDIO_MAX_DATA_LEN) == 0,
              "246 B payload birebir aktarilmali");
        CHECK(ack[0] == 0x01u && ack[1] == 0xFEu && ack[2] == 0xCAu && ack[3] == RF_CTRL_STATUS_OK,
              "maksimum cerceve ACK dogru");
    }

    /* 5) 0 uzunluklu yuk + callback hata status yayilimi (BAD_ARG / BUSY) */
    {
        const uint8_t frame[5] = { 0x01u, RF_CTRL_TYPE_STUDIO_CMD, 0x77u, 0x88u, 0u };
        mock.next_status = RF_CTRL_STATUS_BAD_ARG;
        CHECK(ble_hid_handle_studio_frame(frame, sizeof(frame), ack), "len=0 cerceve kabul");
        CHECK(mock.calls == 5u && mock.last_len == 0u && mock.last_data_was_null,
              "len=0 icin data=NULL gecilmeli");
        CHECK(ack[0] == 0x01u && ack[1] == 0x77u && ack[2] == 0x88u &&
              ack[3] == RF_CTRL_STATUS_BAD_ARG,
              "callback BAD_ARG durumu ACK[3]'e yansimali");

        mock.next_status = RF_CTRL_STATUS_BUSY;
        CHECK(ble_hid_handle_studio_frame(frame, sizeof(frame), ack), "BUSY status cercevesi kabul");
        CHECK(ack[3] == RF_CTRL_STATUS_BUSY, "callback BUSY durumu ACK[3]'e yansimali");
    }

    /* 6) ble_hid_init() kayitli studio callback'i silmemeli */
    {
        const uint8_t frame[6] = { 0x01u, RF_CTRL_TYPE_ACTIVE_LAYER, 0x05u, 0x00u, 1u, 0u };
        unsigned prev_calls = mock.calls;
        mock.next_status = RF_CTRL_STATUS_OK;
        ble_hid_init();
        CHECK(ble_hid_handle_studio_frame(frame, sizeof(frame), ack),
              "ble_hid_init() sonrasi cerceve islenmeli");
        CHECK(mock.calls == prev_calls + 1u && ack[3] == RF_CTRL_STATUS_OK,
              "ble_hid_init() kayitli callback'i korumali");
    }

    ble_hid_set_studio_cb(NULL, NULL);
}

static void test_malformed_frames_rejected(void)
{
    mock_studio_ctx_t mock;
    uint8_t ack[BLE_STUDIO_ACK_SIZE] = {0x5Au, 0x5Au, 0x5Au, 0x5Au};
    const uint8_t sentinel[BLE_STUDIO_ACK_SIZE] = {0x5Au, 0x5Au, 0x5Au, 0x5Au};

    memset(&mock, 0, sizeof(mock));
    mock.next_status = RF_CTRL_STATUS_OK;
    ble_hid_set_studio_cb(mock_studio_cb, &mock);

    /* NULL girdi ve 5 B'den kisa cerceveler */
    CHECK(!ble_hid_handle_studio_frame(NULL, 5u, ack), "NULL girdi reddedilmeli");
    CHECK(!ble_hid_handle_studio_frame(sentinel, 0u, ack), "0 B cerceve reddedilmeli");
    CHECK(!ble_hid_handle_studio_frame(sentinel, 4u, ack), "4 B eksik baslik reddedilmeli");

    /* Bozuk versiyonlar (0x00, 0x02, 0xFF) */
    {
        const uint8_t bad_v0[6]  = { 0x00u, 2u, 1u, 0u, 1u, 0u };
        const uint8_t bad_v2[6]  = { 0x02u, 2u, 1u, 0u, 1u, 0u };
        const uint8_t bad_vff[6] = { 0xFFu, 2u, 1u, 0u, 1u, 0u };
        CHECK(!ble_hid_handle_studio_frame(bad_v0, sizeof(bad_v0), ack), "ver=0x00 reddedilmeli");
        CHECK(!ble_hid_handle_studio_frame(bad_v2, sizeof(bad_v2), ack), "ver=0x02 reddedilmeli");
        CHECK(!ble_hid_handle_studio_frame(bad_vff, sizeof(bad_vff), ack), "ver=0xFF reddedilmeli");
    }

    /* Eksik payload uzunlugu (header data_len=4 ama toplam 8 B yerine 7 B) */
    {
        const uint8_t short_payload[7] = { 0x01u, 2u, 0x10u, 0x00u, 4u, 0xAAu, 0xBBu };
        CHECK(!ble_hid_handle_studio_frame(short_payload, sizeof(short_payload), ack),
              "eksik payload uzunlugu reddedilmeli");
    }

    /* Fazla (trailing) bayt */
    {
        const uint8_t trailing[7] = { 0x01u, 2u, 0x11u, 0x00u, 1u, 0x02u, 0x99u };
        CHECK(!ble_hid_handle_studio_frame(trailing, sizeof(trailing), ack),
              "fazla baytli cerceve reddedilmeli");
    }

    /* data_len > 246 (247) */
    {
        uint8_t oversize[BLE_STUDIO_HEADER_SIZE + 247u];
        memset(oversize, 0, sizeof(oversize));
        oversize[0] = BLE_STUDIO_PROTO_VERSION;
        oversize[1] = RF_CTRL_TYPE_PROFILE_CHUNK;
        oversize[2] = 0x20u;
        oversize[3] = 0x00u;
        oversize[4] = 247u;
        CHECK(!ble_hid_handle_studio_frame(oversize, sizeof(oversize), ack),
              "data_len=247 (>246) reddedilmeli");
    }

    CHECK(mock.calls == 0u, "bozuk cercevelerde callback hic cagrilmamali");
    CHECK(memcmp(ack, sentinel, sizeof(ack)) == 0,
          "reddedilen cercevelerde out_ack bozulmamali");

    ble_hid_set_studio_cb(NULL, NULL);
}

int main(void)
{
    test_null_callback_returns_unsupported();
    test_valid_layer_rgb_and_profile_chunks();
    test_malformed_frames_rejected();

    printf("test_ble_studio: %d gecti, %d hata\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
