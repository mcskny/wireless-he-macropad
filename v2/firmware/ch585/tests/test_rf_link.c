#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "rf_link.h"
#include "rf_pairing.h"
#include "hid_nkro.h"

/* rf_dongle.c HOST_TEST kolu dogrudan derlenir (tests/Makefile degistirilmeden). */
#include "../dongle/rf_dongle.c"

/* ============================================================================
 * Test 1: 8 yuvali hizli paket zamanlayicisi, telemetri dondurma ve seq sarilmasi
 * ============================================================================ */
static void test_fast_scheduler_and_telemetry_freeze(void)
{
    rf_link_tx_t tx;
    rf_link_rx_t rx;
    uint8_t raw[PROTO_FAST_SIZE];
    int8_t axes[HALL_AXES] = { 100, -128, 0, 127 }; /* -128 -> -127 sikistirilmali */
    uint8_t pos_a[PROTO_TELEMETRY_SIZE] = { 10, 20, 30, 40, 50, 60, 70, 80, 90, 100, 110, 120 };
    uint8_t pos_b[PROTO_TELEMETRY_SIZE] = { 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99, 99 };
    unsigned i;

    rf_link_tx_init(&tx);
    rf_link_rx_init(&rx, 100u);

    rf_link_tx_set_keys(&tx, 0x2A55u);
    rf_link_tx_set_axes(&tx, axes);
    rf_link_tx_set_positions(&tx, pos_a);
    rf_link_tx_set_battery(&tx, 87u, RF_LINK_BATT_FLAG_CHARGING | RF_LINK_BATT_FLAG_USB_PRESENT, 4125u);
    rf_link_tx_add_encoder_delta(&tx, -3);

    /* seq 0..7 tam 8 yuvali dongu */
    for (i = 0u; i < 8u; i++) {
        assert(rf_link_tx_build_fast(&tx, raw));
        assert(raw[0] == (uint8_t)i);

        /* Slot 1 (TELEMETRY_0) gonderildikten hemen sonra key_pos degistirilir:
         * slot 2 ve 3 ayni dondurulmus pos_a goruntusunu kullanmalidir! */
        if (i == 1u) {
            rf_link_tx_set_positions(&tx, pos_b);
        }

        assert(rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 10u + i));
    }

    assert(rx.link_alive);
    assert(rx.rx_accepted == 8u);
    assert(rx.rx_lost == 0u);
    assert(rx.keys == 0x2A55u);

    /* Joystick eksenleri (-128 -> -127) */
    assert(rx.axes[0] == 100);
    assert(rx.axes[1] == -127);
    assert(rx.axes[2] == 0);
    assert(rx.axes[3] == 127);

    /* Telemetri: pos_a butun olarak birlesmis olmali (pos_b degil!) */
    assert(rx.telemetry_valid);
    assert(rx.telemetry_seq == 1u);
    assert(memcmp(rx.telemetry, pos_a, PROTO_TELEMETRY_SIZE) == 0);

    /* Pil / durum (slot 5) */
    assert(rx.status_valid);
    assert(rx.batt_pct == 87u);
    assert(rx.batt_flags == (RF_LINK_BATT_FLAG_CHARGING | RF_LINK_BATT_FLAG_USB_PRESENT));
    assert(rx.vbat_mv == 4125u);

    /* Enkoder (slot 6) — onaysiz modda gonderim sonrasi sifirlanmis olmali */
    assert(rx.enc_last_delta == -3);
    assert(rf_link_rx_consume_encoder_delta(&rx) == -3);
    assert(rf_link_rx_consume_encoder_delta(&rx) == 0);
    assert(tx.enc_delta == 0);

    /* Bir sonraki dongude (seq 8..15) pos_b dondurulup birlestirilmeli */
    for (i = 8u; i < 16u; i++) {
        assert(rf_link_tx_build_fast(&tx, raw));
        assert(rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 20u + i));
    }
    assert(rx.telemetry_seq == 2u);
    assert(memcmp(rx.telemetry, pos_b, PROTO_TELEMETRY_SIZE) == 0);

    /* seq 254 -> 255 -> 0 -> 1 -> 2 -> 3 sarilma testi */
    tx.seq = 254u;
    rx.synced = false;
    rf_link_tx_set_positions(&tx, pos_a);
    for (i = 0u; i < 6u; i++) {
        assert(rf_link_tx_build_fast(&tx, raw));
        assert(rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 100u + i));
    }
    assert(rx.last_seq == 3u);
    assert(rx.telemetry_seq == 3u);
    assert(memcmp(rx.telemetry, pos_a, PROTO_TELEMETRY_SIZE) == 0);
}

/* ============================================================================
 * Test 2: Enkoder onayli mod ve atlanan firsat (skip_slot)
 * ============================================================================ */
static void test_encoder_reliable_and_skip_slot(void)
{
    rf_link_tx_t tx;
    uint8_t raw[PROTO_FAST_SIZE];
    proto_fast pkt;
    rf_link_rx_t rx;
    uint8_t frame[RF_LINK_CTRL_MAX_FRAME], retry[RF_LINK_CTRL_MAX_FRAME], ack[6];
    size_t n, retry_n, ack_n;
    uint16_t pending_id;

    rf_link_tx_init(&tx);
    rf_link_rx_init(&rx, 100u);
    rf_link_tx_set_encoder_reliable(&tx, true);
    rf_link_tx_add_encoder_delta(&tx, 5);
    while ((tx.seq & 7u) != 6u) {
        rf_link_tx_skip_slot(&tx);
    }
    assert(tx.skipped_slots == 6u);
    assert(rf_link_tx_build_fast(&tx, raw));
    assert(proto_fast_decode(&pkt, raw, sizeof(raw)));
    assert(memcmp(pkt.slot, (uint8_t[4]){0}, 4) == 0);
    assert(rf_link_tx_ctrl_poll(&tx, 100u, frame, sizeof(frame), &n));
    pending_id = tx.enc_pending_tx_id;
    assert(tx.enc_awaiting_ack && pending_id != 0);
    rf_link_tx_add_encoder_delta(&tx, -2);
    assert(rf_link_rx_feed_ctrl(&rx, frame, n, NULL, NULL, ack, sizeof(ack),
                                &ack_n, NULL, NULL, NULL));
    assert(ack_n == sizeof(ack) && ack[5] == RF_CTRL_STATUS_OK);
    assert(rf_link_rx_consume_encoder_delta(&rx) == 5);
    assert(rf_link_tx_ctrl_poll(&tx, 120u, retry, sizeof(retry), &retry_n));
    assert(retry_n == n && !memcmp(frame, retry, n));
    assert(rf_link_rx_feed_ctrl(&rx, retry, n, NULL, NULL, ack, sizeof(ack),
                                &ack_n, NULL, NULL, NULL));
    assert(rf_link_rx_consume_encoder_delta(&rx) == 0);
    rf_link_tx_ack_encoder(&tx, (uint16_t)(pending_id + 1u));
    assert(tx.enc_awaiting_ack);
    rf_link_tx_ack_encoder(&tx, pending_id);
    assert(!tx.enc_awaiting_ack && tx.enc_delta == -2);
    assert(rf_link_tx_ctrl_poll(&tx, 128u, frame, sizeof(frame), &n));
    assert(tx.enc_pending_tx_id != pending_id);
    assert(rf_link_rx_feed_ctrl(&rx, frame, n, NULL, NULL, ack, sizeof(ack),
                                &ack_n, NULL, NULL, NULL));
    assert(rf_link_rx_consume_encoder_delta(&rx) == -2);
}

/* ============================================================================
 * Test 3: RX seq kabul kurallari (0 tekrar, 1..127 ileri, 128..255 eski, sessizlik resync)
 * ============================================================================ */
static void test_rx_seq_rules_and_resync(void)
{
    rf_link_rx_t rx;
    proto_fast pkt;
    uint8_t raw[PROTO_FAST_SIZE];

    rf_link_rx_init(&rx, 100u);
    memset(&pkt, 0, sizeof(pkt));

    /* Ilk paket: seq=10 */
    pkt.seq = 10u;
    pkt.keys = 0x0001u;
    assert(proto_fast_encode(raw, sizeof(raw), &pkt));
    assert(rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 1000u));
    assert(rx.last_seq == 10u);

    /* diff == 0 (tekrar, kisa aralikta) -> yoksay */
    assert(!rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 1001u));
    assert(rx.rx_duplicates == 1u);

    /* diff == 5 -> kabul, kayip += 4 */
    pkt.seq = 15u;
    pkt.keys = 0x0002u;
    assert(proto_fast_encode(raw, sizeof(raw), &pkt));
    assert(rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 1002u));
    assert(rx.rx_lost == 4u);
    assert(rx.keys == 0x0002u);

    /* diff == 128 (belirsiz, kisa aralikta) -> yoksay */
    pkt.seq = (uint8_t)(15u + 128u);
    assert(proto_fast_encode(raw, sizeof(raw), &pkt));
    assert(!rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 1003u));
    assert(rx.rx_out_of_order == 1u);
    assert(rx.last_seq == 15u);

    /* diff == 254 (eski: seq 13, kisa aralikta) -> yoksay */
    pkt.seq = 13u;
    assert(proto_fast_encode(raw, sizeof(raw), &pkt));
    assert(!rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 1004u));
    assert(rx.rx_out_of_order == 2u);

    /* diff == 127 (sinir ileri: seq 142) -> kabul, kayip += 126 */
    pkt.seq = (uint8_t)(15u + 127u);
    assert(proto_fast_encode(raw, sizeof(raw), &pkt));
    assert(rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 1005u));
    assert(rx.last_seq == 142u);
    assert(rx.rx_lost == 4u + 126u);

    /* >127 firsat sessizligi (>= 16 ms): diff == 200 bile olsa yeniden eszamanla */
    pkt.seq = (uint8_t)(142u + 200u);
    pkt.keys = 0x0004u;
    assert(proto_fast_encode(raw, sizeof(raw), &pkt));
    assert(rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 1025u));
    assert(rx.resync_count == 1u);
    assert(rx.last_seq == (uint8_t)(142u + 200u));
    assert(rx.keys == 0x0004u);

    /* Bozuk uzunluk veya gecersiz tus maskesi (bit 14..15 dolu) -> decode error */
    raw[2] = 0xC0u;
    assert(!rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 1026u));
    assert(rx.rx_decode_errors == 1u);
}

/* ============================================================================
 * Test 4: Kopma zaman asimi (fail-safe 100 ms -> all-zero + telemetry reset)
 * ============================================================================ */
static void test_link_timeout_failsafe(void)
{
    rf_link_tx_t tx;
    rf_link_rx_t rx;
    rf_link_keymap_t km;
    uint8_t raw[PROTO_FAST_SIZE];
    uint8_t kbd[PROTO_HID_KEYBOARD_SIZE];
    uint8_t con[PROTO_HID_CONSUMER_SIZE];
    uint8_t gp[PROTO_HID_GAMEPAD_SIZE];
    int8_t axes[HALL_AXES] = { 50, -50, 25, -25 };
    uint8_t pos[PROTO_TELEMETRY_SIZE] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
    uint8_t zeros[PROTO_HID_KEYBOARD_SIZE] = {0};
    unsigned i;

    rf_link_tx_init(&tx);
    rf_link_rx_init(&rx, 100u);
    rf_link_keymap_init_default(&km);

    rf_link_tx_set_keys(&tx, 0x000Fu | RF_LINK_KEY_BIT_ENC_BTN);
    rf_link_tx_set_axes(&tx, axes);
    rf_link_tx_set_positions(&tx, pos);

    for (i = 0u; i < 4u; i++) {
        assert(rf_link_tx_build_fast(&tx, raw));
        assert(rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 500u));
    }
    /* Yarim kalan yeni telemetri dizisi icin slot 1 gonder (stage=1) */
    while ((tx.seq & 7u) != 1u) {
        assert(rf_link_tx_build_fast(&tx, raw));
        assert(rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 500u));
    }
    assert(rf_link_tx_build_fast(&tx, raw));
    assert(rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 500u));
    assert(rx.telem_rx.stage == 1u);

    /* 99 ms'de kopma yok */
    assert(!rf_link_rx_check_timeout(&rx, 599u));
    assert(rx.link_alive);

    /* 100 ms'de fail-safe devreye girer */
    assert(rf_link_rx_check_timeout(&rx, 600u));
    assert(!rx.link_alive);
    assert(!rx.synced);
    assert(rx.timeout_count == 1u);
    assert(rx.keys == 0u);
    assert(rx.axes[0] == 0 && rx.axes[1] == 0 && rx.axes[2] == 0 && rx.axes[3] == 0);
    assert(!rx.telemetry_valid);
    assert(memcmp(rx.telemetry, zeros, PROTO_TELEMETRY_SIZE) == 0);
    assert(rx.telem_rx.stage == 0u);

    /* Ikinci cagri tekrar true donmez */
    assert(!rf_link_rx_check_timeout(&rx, 700u));

    /* HID esleyici kopuk durumda all-zero uretir */
    assert(rf_link_map_to_hid(&km, &rx, 1, kbd, con, gp));
    assert(memcmp(kbd, zeros, PROTO_HID_KEYBOARD_SIZE) == 0);
    assert(memcmp(con, zeros, PROTO_HID_CONSUMER_SIZE) == 0);
    assert(memcmp(gp, zeros, PROTO_HID_GAMEPAD_SIZE) == 0);
}

/* ============================================================================
 * Test 5: Kontrol kanali TX/RX, ustel geri cekilme, zaman asimi ve 8-slot dedup
 * ============================================================================ */
typedef struct {
    unsigned apply_calls;
    uint8_t  last_type;
    uint8_t  last_layer;
    uint8_t  return_status;
} ctrl_rx_spy_t;

static uint8_t ctrl_rx_spy_cb(uint8_t type, uint16_t tx_id,
                              const uint8_t *data, uint8_t len, void *ctx)
{
    ctrl_rx_spy_t *spy = (ctrl_rx_spy_t *)ctx;
    (void)tx_id;
    spy->apply_calls++;
    spy->last_type = type;
    if (type == RF_CTRL_TYPE_ACTIVE_LAYER && len == 1u) {
        spy->last_layer = data[0];
    }
    return spy->return_status;
}

typedef struct {
    unsigned done_calls;
    uint16_t last_tx_id;
    uint8_t  last_status;
} ctrl_tx_spy_t;

static void ctrl_tx_done_cb(uint16_t tx_id, uint8_t status, void *ctx)
{
    ctrl_tx_spy_t *spy = (ctrl_tx_spy_t *)ctx;
    spy->done_calls++;
    spy->last_tx_id  = tx_id;
    spy->last_status = status;
}

static void test_control_channel_retry_and_dedup(void)
{
    rf_link_tx_t tx;
    rf_link_rx_t rx;
    ctrl_tx_spy_t tx_spy;
    ctrl_rx_spy_t rx_spy;
    uint8_t frame[RF_LINK_CTRL_MAX_FRAME];
    uint8_t rsp[RF_LINK_CTRL_MAX_FRAME];
    size_t frame_len = 0u, rsp_len = 0u;
    uint16_t tx_id = 0u, rx_tx_id = 0u;
    uint8_t rx_status = 0u;
    bool is_ack = false;
    uint8_t layer_arg = 2u;
    uint8_t big_payload[PROTO_CONTROL_MAX_DATA];
    unsigned i;

    memset(&tx_spy, 0, sizeof(tx_spy));
    memset(&rx_spy, 0, sizeof(rx_spy));
    rx_spy.return_status = RF_CTRL_STATUS_OK;

    rf_link_tx_init(&tx);
    rf_link_tx_config_ctrl(&tx, 5u, 20u, 64u, ctrl_tx_done_cb, &tx_spy);
    rf_link_rx_init(&rx, 100u);

    /* Rezerve kontrol dilimi kontrolu */
    assert(rf_link_tx_is_ctrl_slot(&tx)); /* seq == 0 */
    rf_link_tx_skip_slot(&tx);
    assert(!rf_link_tx_is_ctrl_slot(&tx)); /* seq == 1 */

    /* 1) Enqueue + ilk gonderim + tekrar (dedup) + ACK */
    assert(rf_link_tx_ctrl_enqueue(&tx, RF_CTRL_TYPE_ACTIVE_LAYER, &layer_arg, 1u, &tx_id));
    assert(tx_id == 1u);
    assert(rf_link_tx_ctrl_pending(&tx) == 1u);

    /* Ilk deneme t=100 */
    assert(rf_link_tx_ctrl_poll(&tx, 100u, frame, sizeof(frame), &frame_len));
    assert(frame_len == PROTO_CONTROL_HEADER_SIZE + 1u);

    /* Backoff dolmadan (t=119, 20ms) tekrar gondermez */
    assert(!rf_link_tx_ctrl_poll(&tx, 119u, frame, sizeof(frame), &frame_len));

    /* Aliciya ilk teslim */
    assert(rf_link_rx_feed_ctrl(&rx, frame, frame_len, ctrl_rx_spy_cb, &rx_spy,
                                rsp, sizeof(rsp), &rsp_len, &is_ack, &rx_tx_id, &rx_status));
    assert(!is_ack);
    assert(rx_tx_id == tx_id);
    assert(rx_status == RF_CTRL_STATUS_OK);
    assert(rx_spy.apply_calls == 1u);
    assert(rx_spy.last_layer == 2u);
    assert(rsp_len == PROTO_CONTROL_HEADER_SIZE + 1u);

    /* 2. deneme t=120 (backoff=20ms) -> aliciya ayni transaction_id tekrar gelince
     * callback IKINCİ KEZ cagrilmamali, ayni status ile yanit donmeli! */
    assert(rf_link_tx_ctrl_poll(&tx, 120u, frame, sizeof(frame), &frame_len));
    assert(rf_link_rx_feed_ctrl(&rx, frame, frame_len, ctrl_rx_spy_cb, &rx_spy,
                                rsp, sizeof(rsp), &rsp_len, &is_ack, &rx_tx_id, &rx_status));
    assert(rx_spy.apply_calls == 1u); /* TEKRAR UYGULANMADI! */
    assert(rx.ctrl_rx_duplicates == 1u);
    assert(rx_status == RF_CTRL_STATUS_OK);

    /* Yanit (type=5 APP_RESULT) gonderici tarafindaki RX'ten gecip ACK olarak islenir */
    {
        rf_link_rx_t tx_side_rx;
        rf_link_rx_init(&tx_side_rx, 100u);
        assert(rf_link_rx_feed_ctrl(&tx_side_rx, rsp, rsp_len, NULL, NULL,
                                    NULL, 0u, NULL, &is_ack, &rx_tx_id, &rx_status));
        assert(is_ack);
        assert(rx_tx_id == tx_id);
        assert(rf_link_tx_ctrl_on_ack(&tx, rx_tx_id, rx_status));
        assert(rf_link_tx_ctrl_pending(&tx) == 0u);
        assert(tx_spy.done_calls == 1u);
        assert(tx_spy.last_tx_id == tx_id);
        assert(tx_spy.last_status == RF_CTRL_STATUS_OK);
    }

    /* 2) Maksimum 246 B yuk (251 B toplam) + ustel geri cekilme + 5 deneme sonrasi zaman asimi */
    memset(big_payload, 0xA5, sizeof(big_payload));
    assert(rf_link_tx_ctrl_enqueue(&tx, RF_CTRL_TYPE_PROFILE_CHUNK, big_payload,
                                   PROTO_CONTROL_MAX_DATA, &tx_id));
    /* Deneme 1: t=1000, bekleme=20
     * Deneme 2: t=1020, bekleme=40
     * Deneme 3: t=1060, bekleme=80
     * Deneme 4: t=1140, bekleme=160
     * Deneme 5: t=1300, bekleme=320
     * Zaman asimi: t=1620 */
    {
        const uint32_t expected_times[5] = { 1000u, 1020u, 1060u, 1140u, 1300u };
        for (i = 0u; i < 5u; i++) {
            if (i > 0u) {
                assert(!rf_link_tx_ctrl_poll(&tx, expected_times[i] - 1u, frame, sizeof(frame), &frame_len));
            }
            assert(rf_link_tx_ctrl_poll(&tx, expected_times[i], frame, sizeof(frame), &frame_len));
            assert(frame_len == RF_LINK_CTRL_MAX_FRAME);
        }
        assert(!rf_link_tx_ctrl_poll(&tx, 1619u, frame, sizeof(frame), &frame_len));
        assert(!rf_link_tx_ctrl_poll(&tx, 1620u, frame, sizeof(frame), &frame_len));
        assert(tx.ctrl_timeouts == 1u);
        assert(rf_link_tx_ctrl_pending(&tx) == 0u);
        assert(tx_spy.done_calls == 2u);
        assert(tx_spy.last_tx_id == tx_id);
        assert(tx_spy.last_status == RF_CTRL_STATUS_TIMEOUT);
    }

    /* 3) 8 slotluk halka dedup onbellegi testi */
    rf_link_rx_init(&rx, 100u);
    rx_spy.apply_calls = 0u;
    for (i = 1u; i <= RF_LINK_CTRL_DEDUP_SLOTS; i++) {
        uint8_t d = (uint8_t)i;
        rx_spy.return_status = (uint8_t)(i & 3u);
        assert(proto_control_encode(frame, sizeof(frame), &frame_len,
                                    RF_CTRL_TYPE_STUDIO_CMD, (uint16_t)(100u + i), &d, 1u));
        assert(rf_link_rx_feed_ctrl(&rx, frame, frame_len, ctrl_rx_spy_cb, &rx_spy,
                                    rsp, sizeof(rsp), &rsp_len, &is_ack, &rx_tx_id, &rx_status));
        assert(rx_status == (uint8_t)(i & 3u));
    }
    assert(rx_spy.apply_calls == RF_LINK_CTRL_DEDUP_SLOTS);

    /* 8 ID'nin hepsi tekrar geldiginde uygulanmamali ve eski status donmeli */
    rx_spy.return_status = RF_CTRL_STATUS_BUSY;
    for (i = 1u; i <= RF_LINK_CTRL_DEDUP_SLOTS; i++) {
        uint8_t d = (uint8_t)i;
        assert(proto_control_encode(frame, sizeof(frame), &frame_len,
                                    RF_CTRL_TYPE_STUDIO_CMD, (uint16_t)(100u + i), &d, 1u));
        assert(rf_link_rx_feed_ctrl(&rx, frame, frame_len, ctrl_rx_spy_cb, &rx_spy,
                                    rsp, sizeof(rsp), &rsp_len, &is_ack, &rx_tx_id, &rx_status));
        assert(rx_status == (uint8_t)(i & 3u));
    }
    assert(rx_spy.apply_calls == RF_LINK_CTRL_DEDUP_SLOTS);
    assert(rx.ctrl_rx_duplicates == RF_LINK_CTRL_DEDUP_SLOTS);
}

/* ============================================================================
 * Test 6: Eslestirme durum makinesi (Adim 20: rf_pairing)
 * ============================================================================ */
static void test_pairing_state_machine(void)
{
    rf_pairing_t kbd_p, dng_p;
    const uint8_t kbd_addr[6] = { 0x11, 0x22, 0x33, 0x44, 0x55, 0x01 };
    const uint8_t dng_addr[6] = { 0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0x02 };
    const uint8_t zero_addr[6] = { 0 };
    rf_pair_bond_t saved;

    rf_pairing_init(&kbd_p, RF_PAIR_ROLE_DEVICE, kbd_addr, NULL);
    rf_pairing_init(&dng_p, RF_PAIR_ROLE_HOST, dng_addr, NULL);

    assert(kbd_p.state == PAIR_IDLE);
    assert(dng_p.state == PAIR_IDLE);
    assert(!rf_pairing_has_bond(&kbd_p));

    /* Eslestirme baslat: device -> PAIR_ADVERTISING, host -> PAIR_SCANNING */
    assert(rf_pairing_start(&kbd_p, 1000u, 0u)); /* varsayilan 30 s */
    assert(rf_pairing_start(&dng_p, 1000u, 30000u));
    assert(kbd_p.state == PAIR_ADVERTISING);
    assert(dng_p.state == PAIR_SCANNING);
    assert(rf_pairing_is_active_window(&kbd_p));
    assert(rf_pairing_is_active_window(&dng_p));

    /* 29999 ms'de pencere hala acik */
    assert(!rf_pairing_step(&dng_p, 30999u));
    assert(dng_p.state == PAIR_SCANNING);

    /* 30000 ms'de zaman asimi -> bag yoksa PAIR_IDLE */
    assert(rf_pairing_step(&dng_p, 31000u));
    assert(dng_p.state == PAIR_IDLE);
    assert(dng_p.pair_timeout_count == 1u);

    /* Gecersiz dev_id (7) veya sifir peer_addr reddedilir */
    assert(!rf_pairing_on_bound_event(&kbd_p, true, 7u, dng_addr, 0x1FFFFFFFu, 5000u));
    assert(!rf_pairing_on_bound_event(&kbd_p, true, 0u, zero_addr, 0x1FFFFFFFu, 5000u));
    assert(kbd_p.state == PAIR_ADVERTISING);

    /* Gecerli eslesme olayi -> PAIR_BOUND + bond_dirty */
    assert(rf_pairing_on_bound_event(&kbd_p, true, 2u, dng_addr, 0x0F0F0F0Fu, 5500u));
    assert(kbd_p.state == PAIR_BOUND);
    assert(rf_pairing_has_bond(&kbd_p));
    assert(kbd_p.bond.dev_id == 2u);
    assert(kbd_p.bond.channel_map == 0x0F0F0F0Fu);
    assert(kbd_p.bond.paired_epoch == 1u);
    assert(memcmp(kbd_p.bond.peer_addr, dng_addr, 6u) == 0);
    assert(rf_pairing_consume_bond_dirty(&kbd_p));
    assert(!rf_pairing_consume_bond_dirty(&kbd_p));

    /* Baglanti kopmasi -> PAIR_LOST, ama bag kaydi korunur */
    assert(rf_pairing_on_bound_event(&kbd_p, false, 7u, NULL, 0u, 8000u));
    assert(kbd_p.state == PAIR_LOST);
    assert(kbd_p.lost_count == 1u);
    assert(rf_pairing_has_bond(&kbd_p));

    /* Kayitli bag ile yeniden eslestirme acilip zaman asimina ugrarsa eski bag korunur (PAIR_LOST) */
    assert(rf_pairing_start(&kbd_p, 9000u, 1000u));
    assert(kbd_p.state == PAIR_ADVERTISING);
    assert(rf_pairing_step(&kbd_p, 10000u));
    assert(kbd_p.state == PAIR_LOST);
    assert(rf_pairing_has_bond(&kbd_p));

    /* Kalici bag kaydi ile sifirdan init */
    saved = kbd_p.bond;
    rf_pairing_init(&kbd_p, RF_PAIR_ROLE_DEVICE, kbd_addr, &saved);
    assert(rf_pairing_has_bond(&kbd_p));
    assert(kbd_p.bond.dev_id == 2u);
    assert(kbd_p.bond.paired_epoch == 1u);

    /* Bagi temizle */
    rf_pairing_clear_bond(&kbd_p);
    assert(!rf_pairing_has_bond(&kbd_p));
    assert(kbd_p.state == PAIR_IDLE);
    assert(kbd_p.bond.dev_id == RF_PAIR_DEV_ID_INVALID);
    assert(rf_pairing_consume_bond_dirty(&kbd_p));
}

/* ============================================================================
 * Test 7: Dongle HID esleyici (katman 0 = a..l, katman degisimi, enkoder, gamepad)
 * ============================================================================ */
static void test_dongle_hid_mapper(void)
{
    rf_link_rx_t rx;
    rf_link_keymap_t km;
    proto_fast pkt;
    uint8_t raw[PROTO_FAST_SIZE];
    uint8_t kbd[PROTO_HID_KEYBOARD_SIZE];
    uint8_t con[PROTO_HID_CONSUMER_SIZE];
    uint8_t gp[PROTO_HID_GAMEPAD_SIZE];
    unsigned k;

    rf_link_rx_init(&rx, 100u);
    rf_link_keymap_init_default(&km);

    /* Tum 12 fiziksel tus basili (katman 0: 'a'..'l' = 0x04..0x0F) + joystick eksenleri */
    memset(&pkt, 0, sizeof(pkt));
    pkt.seq     = 0u; /* PROTO_JOYSTICK */
    pkt.keys    = 0x0FFFu;
    pkt.slot[0] = (uint8_t)(int8_t)-100;
    pkt.slot[1] = (uint8_t)(int8_t)50;
    pkt.slot[2] = (uint8_t)(int8_t)127;
    pkt.slot[3] = (uint8_t)(int8_t)-127;
    assert(proto_fast_encode(raw, sizeof(raw), &pkt));
    assert(rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 10u));

    assert(rf_link_map_to_hid(&km, &rx, 1, kbd, con, gp));
    assert(hid_nkro_keyboard_count(kbd) == 12u);
    for (k = 0u; k < HALL_KEYS; k++) {
        assert(hid_nkro_keyboard_has_usage(kbd, (uint8_t)(0x04u + k)));
    }
    /* Enkoder CW -> Volume Up (0x00E9) */
    assert(((uint16_t)con[0] | ((uint16_t)con[1] << 8)) == RF_HID_CONSUMER_VOL_UP);
    /* Gamepad X, Y, Z, Rx=0, Ry=0, Rz */
    assert((int8_t)gp[0] == -100);
    assert((int8_t)gp[1] == 50);
    assert((int8_t)gp[2] == 127);
    assert(gp[3] == 0u && gp[4] == 0u);
    assert((int8_t)gp[5] == -127);

    /* Enkoder CCW -> Volume Down, delta=0 + enc_btn -> Mute */
    assert(rf_link_map_to_hid(&km, &rx, -2, kbd, con, gp));
    assert(((uint16_t)con[0] | ((uint16_t)con[1] << 8)) == RF_HID_CONSUMER_VOL_DOWN);

    pkt.seq  = 1u;
    pkt.keys = RF_LINK_KEY_BIT_ENC_BTN | RF_LINK_KEY_BIT_LAYER | 0x0001u;
    assert(proto_fast_encode(raw, sizeof(raw), &pkt));
    assert(rf_link_rx_feed_fast(&rx, raw, sizeof(raw), 11u));
    assert(rf_link_map_to_hid(&km, &rx, 0, kbd, con, gp));
    /* Layer dugmesi yukselen kenarda katman 0 -> 1 (F1 = 0x3A) */
    assert(km.active_layer == 1u);
    assert(hid_nkro_keyboard_has_usage(kbd, 0x3Au));
    assert(!hid_nkro_keyboard_has_usage(kbd, 0x04u));
    assert(((uint16_t)con[0] | ((uint16_t)con[1] << 8)) == RF_HID_CONSUMER_MUTE);
}

static void test_dma_frame_lengths(void)
{
    uint8_t payload[RF_LINK_CTRL_MAX_FRAME] = {1, RF_CTRL_TYPE_STUDIO_CMD};
    uint8_t dma[264];
    const uint8_t *decoded;
    uint8_t len;
    bool is_ctrl;
    for (size_t n = PROTO_CONTROL_HEADER_SIZE; n <= sizeof(payload); ++n) {
        payload[4] = (uint8_t)(n - PROTO_CONTROL_HEADER_SIZE);
        size_t total = rf_link_dma_pack(dma, sizeof(dma), 6, true, payload, n);
        assert(total == 4u + n + (n == PROTO_FAST_SIZE));
        assert(dma[1] + 2u == total && !dma[2] && !dma[3]);
        assert(rf_link_dma_unpack(dma, total, &decoded, &len, &is_ctrl));
        assert(is_ctrl && len == n && !memcmp(decoded, payload, n));
        assert(!rf_link_dma_unpack(dma, total - 1u, &decoded, &len, &is_ctrl));
    }
    size_t total = rf_link_dma_pack(dma, sizeof(dma), 2, false, payload, PROTO_FAST_SIZE);
    assert(total == 11u && dma[1] == 9u);
    assert(rf_link_dma_unpack(dma, total, &decoded, &len, &is_ctrl));
    assert(!is_ctrl && len == PROTO_FAST_SIZE);
}

static void test_expired_window_and_saved_peer(void)
{
    rf_pairing_t p;
    uint8_t peer[6] = {1}, other[6] = {2};
    rf_pairing_init(&p, RF_PAIR_ROLE_HOST, NULL, NULL);
    assert(!rf_pairing_on_bound_event(&p, true, 1, peer, 0, 0));
    assert(rf_pairing_start(&p, UINT32_MAX - 5u, 10u));
    assert(!rf_pairing_on_bound_event(&p, true, 1, peer, 0, 4u));
    assert(p.state == PAIR_IDLE);
    assert(rf_pairing_start(&p, 10u, 10u));
    assert(rf_pairing_on_bound_event(&p, true, 1, peer, 0, 19u));
    assert(rf_pairing_on_bound_event(&p, false, 1, NULL, 0, 20u));
    assert(!rf_pairing_on_bound_event(&p, true, 1, other, 0, 21u));
    assert(rf_pairing_on_bound_event(&p, true, 1, peer, 0, 22u));
}

static void test_telemetry_duplicate_and_profile(void)
{
    rf_link_rx_t rx;
    uint8_t fast[PROTO_FAST_SIZE] = {1};
    rf_link_rx_init(&rx, 0);
    assert(rf_link_rx_feed_fast(&rx, fast, sizeof(fast), 0));
    assert(!rf_link_rx_feed_fast(&rx, fast, sizeof(fast), 0));
    fast[0] = 2u;
    assert(rf_link_rx_feed_fast(&rx, fast, sizeof(fast), 0));
    fast[0] = 3u;
    assert(rf_link_rx_feed_fast(&rx, fast, sizeof(fast), 0));
    assert(!rx.telemetry_valid);
    rf_link_keymap_t km;
    uint8_t profile[HALL_PROFILE_SIZE] = {0};
    profile[4] = 0x16;
    profile[5] = 0x02;
    profile[10] = 75;
    profile[11] = 0x40;
    rf_link_keymap_init_default(&km);
    assert(rf_link_keymap_load_hall_profile(&km, profile));
    assert(km.key_usage[0][0] == 0x16 && km.key_mod[0][0] == 0x02);
}

/* K-17: studio_bridge <-> rf_dongle_send_ctrl tx_id esleme koprusu senaryosu.
 * main.c send_rf_ctrl() ham proto cercevesini cozer, rf_dongle_send_ctrl(type,data,len,&tx_id)
 * ile kuyruklar ve tx_id -> bridge istegi eslemesini tutar; ctrl_done_cb bu esleme uzerinden
 * studio_bridge_on_rf_ctrl_result()'a yonlendirilir. Burada ayni akis rf_link_tx ile dogrulanir. */
#define BRIDGE_MAP_N 4u
typedef struct {
    uint16_t rf_id[BRIDGE_MAP_N];
    uint16_t bridge_id[BRIDGE_MAP_N];
    unsigned used;
    unsigned resolved;
    uint16_t last_bridge_id;
    uint8_t  last_status;
} bridge_map_t;

static void bridge_map_done_cb(uint16_t rf_id, uint8_t status, void *ctx)
{
    bridge_map_t *m = (bridge_map_t *)ctx;
    unsigned i;
    for (i = 0u; i < m->used; i++) {
        if (m->rf_id[i] == rf_id) {
            m->last_bridge_id = m->bridge_id[i];
            m->last_status    = status;
            m->resolved++;
            m->rf_id[i] = 0u;
            return;
        }
    }
}

static void test_studio_bridge_txid_mapping(void)
{
    rf_link_tx_t tx;
    bridge_map_t map;
    uint8_t frame[RF_LINK_CTRL_MAX_FRAME];
    size_t frame_len = 0u;
    uint16_t id_a = 0u, id_b = 0u;
    uint8_t arg = 1u;
    uint32_t t = 100u;

    memset(&map, 0, sizeof(map));
    rf_link_tx_init(&tx);
    rf_link_tx_config_ctrl(&tx, 1u, 20u, 64u, bridge_map_done_cb, &map);

    /* Iki istek: kendi tx_id'leri benzersiz; bridge kimligi 0x100/0x200 esleniyor */
    assert(rf_link_tx_ctrl_enqueue(&tx, RF_CTRL_TYPE_ACTIVE_LAYER, &arg, 1u, &id_a));
    map.rf_id[0] = id_a; map.bridge_id[0] = 0x100u; map.used = 1u;
    assert(rf_link_tx_ctrl_pending(&tx) == 1u);
    assert(rf_link_tx_ctrl_poll(&tx, t, frame, sizeof(frame), &frame_len));
    /* ACK'i dogrudan uygula: eslenmis bridge kimligi durum koduyla donmeli */
    assert(rf_link_tx_ctrl_on_ack(&tx, id_a, RF_CTRL_STATUS_OK));
    assert(map.resolved == 1u && map.last_bridge_id == 0x100u && map.last_status == RF_CTRL_STATUS_OK);

    /* Ikinci istek: yanit gelmez -> zaman asimi, yine dogru bridge kimligine */
    assert(rf_link_tx_ctrl_enqueue(&tx, RF_CTRL_TYPE_ACTIVE_LAYER, &arg, 1u, &id_b));
    assert(id_b != id_a);
    map.rf_id[1] = id_b; map.bridge_id[1] = 0x200u; map.used = 2u;
    {
        unsigned k;
        for (k = 0u; k < 40u && map.resolved < 2u; k++) {
            t += 25u;
            (void)rf_link_tx_ctrl_poll(&tx, t, frame, sizeof(frame), &frame_len);
        }
    }
    assert(map.resolved == 2u);
    assert(map.last_bridge_id == 0x200u && map.last_status == RF_CTRL_STATUS_TIMEOUT);
    assert(rf_link_tx_ctrl_pending(&tx) == 0u);
}

/* Ö-2 / Ö-3: ilklendirilmemis rf_dongle_poll cikisi sifirlar; set_local_layer sinirlari. */
static void test_dongle_uninit_poll_and_local_layer(void)
{
    rf_dongle_hid_out_t out;

    rf_dongle_deinit();
    memset(&out, 0xA5, sizeof(out));
    rf_dongle_poll(0u, &out);
    {
        const uint8_t *b = (const uint8_t *)&out;
        size_t i;
        for (i = 0u; i < sizeof(out); i++) {
            assert(b[i] == 0u);
        }
    }
    rf_dongle_poll(0u, NULL); /* NULL guvenli */

    /* !s_initialized: gecerli katman bile reddedilir */
    assert(!rf_dongle_set_local_layer(0u));
    assert(!rf_dongle_set_local_layer(3u));

    assert(rf_dongle_init(NULL, false));
    assert(rf_dongle_set_local_layer(0u));
    assert(rf_dongle_set_local_layer(1u));
    assert(rf_dongle_set_local_layer(2u));
    assert(rf_dongle_set_local_layer(3u));
    assert(!rf_dongle_set_local_layer(4u));
    assert(!rf_dongle_set_local_layer(255u));
    rf_dongle_deinit();
    assert(!rf_dongle_set_local_layer(0u));
}

int main(void)
{
    test_fast_scheduler_and_telemetry_freeze();
    test_encoder_reliable_and_skip_slot();
    test_rx_seq_rules_and_resync();
    test_link_timeout_failsafe();
    test_control_channel_retry_and_dedup();
    test_pairing_state_machine();
    test_dongle_hid_mapper();
    test_dma_frame_lengths();
    test_expired_window_and_saved_peer();
    test_telemetry_duplicate_and_profile();
    test_studio_bridge_txid_mapping();
    test_dongle_uninit_poll_and_local_layer();
    printf("test_rf_link: TUM TESTLER GECTI (12/12)\n");
    return 0;
}
