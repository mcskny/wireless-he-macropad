#include "usb_hid_queue.h"
#include "usb_hid_desc.h"
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

static void fill_pattern(uint8_t *buf, size_t len, uint8_t seed)
{
    size_t i;
    for (i = 0u; i < len; i++) {
        buf[i] = (uint8_t)(seed + (uint8_t)i);
    }
}

static void test_latest_wins_channel(usb_hid_latest_ch_t ch, uint16_t sz)
{
    usb_hid_queue_t q;
    uint8_t r1[16], r2[16], r3[16];
    uint8_t dma[16];
    bool start = false;
    uint16_t done_len = 0u;

    usb_hid_queue_reset(&q);
    fill_pattern(r1, sz, 0x10u);
    fill_pattern(r2, sz, 0x40u);
    fill_pattern(r3, sz, 0x90u);
    memset(dma, 0xEE, sizeof(dma));

    /* Bosta iken ilk submit hemen start=true doner */
    CHECK(usb_hid_queue_submit_latest(&q, ch, r1, sz, dma, &start));
    CHECK(start);
    CHECK(memcmp(dma, r1, sz) == 0);

    /* Mesgulken ardarda iki guncelleme: son durum (r3) kazanmali */
    CHECK(usb_hid_queue_submit_latest(&q, ch, r2, sz, dma, &start));
    CHECK(!start);
    CHECK(usb_hid_queue_submit_latest(&q, ch, r3, sz, dma, &start));
    CHECK(!start);
    /* Aktif DMA tamponu bozulmamis olmali */
    CHECK(memcmp(dma, r1, sz) == 0);

    /* ISR transfer bitimi: bekleyen r3 hemen dma'ya alinmali */
    CHECK(usb_hid_queue_on_latest_done(&q, ch, dma, &done_len));
    CHECK(done_len == sz);
    CHECK(memcmp(dma, r3, sz) == 0);

    /* Bekleyen baska rapor yok: ikinci done false ve done_len=0 donmeli */
    done_len = 99u;
    CHECK(!usb_hid_queue_on_latest_done(&q, ch, dma, &done_len));
    CHECK(done_len == 0u);

    /* Yeniden bosta: sonraki submit tekrar start=true donmeli */
    CHECK(usb_hid_queue_submit_latest(&q, ch, r2, sz, dma, &start));
    CHECK(start);
    CHECK(memcmp(dma, r2, sz) == 0);

    /* Hata ve sinir kontrolleri */
    CHECK(!usb_hid_queue_submit_latest(&q, ch, r1, (uint16_t)(sz + 1u), dma, &start));
    CHECK(!usb_hid_queue_submit_latest(&q, ch, r1, (uint16_t)(sz - 1u), dma, &start));
    CHECK(!usb_hid_queue_submit_latest(NULL, ch, r1, sz, dma, &start));
    CHECK(!usb_hid_queue_submit_latest(&q, ch, NULL, sz, dma, &start));
    CHECK(!usb_hid_queue_submit_latest(&q, ch, r1, sz, NULL, &start));
    CHECK(!usb_hid_queue_submit_latest(&q, ch, r1, sz, dma, NULL));
    CHECK(!usb_hid_queue_submit_latest(&q, USB_HID_CH_COUNT, r1, sz, dma, &start));
    CHECK(!usb_hid_queue_on_latest_done(&q, USB_HID_CH_COUNT, dma, &done_len));
}

static void test_latest_8khz_stress(void)
{
    usb_hid_queue_t q;
    uint8_t kbd_dma[PROTO_HID_KEYBOARD_SIZE];
    uint8_t con_dma[PROTO_HID_CONSUMER_SIZE];
    uint8_t gp_dma[PROTO_HID_GAMEPAD_SIZE];
    bool kbd_busy = false;
    bool con_busy = false;
    bool gp_busy = false;
    unsigned iter;

    usb_hid_queue_reset(&q);
    memset(kbd_dma, 0, sizeof(kbd_dma));
    memset(con_dma, 0, sizeof(con_dma));
    memset(gp_dma, 0, sizeof(gp_dma));

    for (iter = 0u; iter < 8000u; iter++) {
        uint8_t kbd[PROTO_HID_KEYBOARD_SIZE];
        uint8_t con[PROTO_HID_CONSUMER_SIZE];
        uint8_t gp[PROTO_HID_GAMEPAD_SIZE];
        bool start = false;
        uint16_t len = 0u;
        uint8_t tag = (uint8_t)(iter & 0xFFu);

        /* Her mikrocercevede 1..3 guncelleme simule et; en sonuncu kazanmali */
        fill_pattern(kbd, sizeof(kbd), tag);
        CHECK(usb_hid_queue_submit_latest(&q, USB_HID_CH_KEYBOARD, kbd, sizeof(kbd), kbd_dma, &start));
        if (start) {
            kbd_busy = true;
        }
        if ((iter % 3u) == 0u) {
            fill_pattern(kbd, sizeof(kbd), (uint8_t)(tag + 0x55u));
            CHECK(usb_hid_queue_submit_latest(&q, USB_HID_CH_KEYBOARD, kbd, sizeof(kbd), kbd_dma, &start));
            CHECK(!start);
        }

        fill_pattern(con, sizeof(con), tag);
        CHECK(usb_hid_queue_submit_latest(&q, USB_HID_CH_CONSUMER, con, sizeof(con), con_dma, &start));
        if (start) {
            con_busy = true;
        }

        fill_pattern(gp, sizeof(gp), tag);
        CHECK(usb_hid_queue_submit_latest(&q, USB_HID_CH_GAMEPAD, gp, sizeof(gp), gp_dma, &start));
        if (start) {
            gp_busy = true;
        }

        /* Mikrocerceve sonunda ISR done */
        if (kbd_busy) {
            if (!usb_hid_queue_on_latest_done(&q, USB_HID_CH_KEYBOARD, kbd_dma, &len)) {
                kbd_busy = false;
            } else {
                CHECK(len == PROTO_HID_KEYBOARD_SIZE);
                CHECK(memcmp(kbd_dma, kbd, sizeof(kbd)) == 0);
            }
        }
        if (con_busy) {
            if (!usb_hid_queue_on_latest_done(&q, USB_HID_CH_CONSUMER, con_dma, &len)) {
                con_busy = false;
            } else {
                CHECK(len == PROTO_HID_CONSUMER_SIZE);
                CHECK(memcmp(con_dma, con, sizeof(con)) == 0);
            }
        }
        if (gp_busy) {
            if (!usb_hid_queue_on_latest_done(&q, USB_HID_CH_GAMEPAD, gp_dma, &len)) {
                gp_busy = false;
            } else {
                CHECK(len == PROTO_HID_GAMEPAD_SIZE);
                CHECK(memcmp(gp_dma, gp, sizeof(gp)) == 0);
            }
        }
    }

    /* Kalan aktif transferleri bosalt ve temiz durumu dogrula */
    {
        uint16_t len = 0u;
        while (usb_hid_queue_on_latest_done(&q, USB_HID_CH_KEYBOARD, kbd_dma, &len)) {}
        while (usb_hid_queue_on_latest_done(&q, USB_HID_CH_CONSUMER, con_dma, &len)) {}
        while (usb_hid_queue_on_latest_done(&q, USB_HID_CH_GAMEPAD, gp_dma, &len)) {}
        CHECK(q.busy_mask == 0u);
        CHECK(q.pending_mask == 0u);
    }
}

static void test_get_last(void)
{
    usb_hid_queue_t q;
    uint8_t kbd1[PROTO_HID_KEYBOARD_SIZE];
    uint8_t kbd2[PROTO_HID_KEYBOARD_SIZE];
    uint8_t con[PROTO_HID_CONSUMER_SIZE];
    uint8_t gp[PROTO_HID_GAMEPAD_SIZE];
    uint8_t ven[PROTO_HID_VENDOR_SIZE];
    uint8_t dma[PROTO_HID_VENDOR_SIZE];
    uint8_t out[PROTO_HID_VENDOR_SIZE];
    uint16_t out_len = 0u;
    bool start = false;

    usb_hid_queue_reset(&q);
    fill_pattern(kbd1, sizeof(kbd1), 0x01u);
    fill_pattern(kbd2, sizeof(kbd2), 0x22u);
    fill_pattern(con, sizeof(con), 0x44u);
    fill_pattern(gp, sizeof(gp), 0x66u);
    fill_pattern(ven, sizeof(ven), 0x88u);

    CHECK(usb_hid_queue_submit_latest(&q, USB_HID_CH_KEYBOARD, kbd1, sizeof(kbd1), dma, &start));
    /* Mesgulken gelen kbd2 hemen get_last'a yansimali */
    CHECK(usb_hid_queue_submit_latest(&q, USB_HID_CH_KEYBOARD, kbd2, sizeof(kbd2), dma, &start));
    CHECK(usb_hid_queue_submit_latest(&q, USB_HID_CH_CONSUMER, con, sizeof(con), dma, &start));
    CHECK(usb_hid_queue_submit_latest(&q, USB_HID_CH_GAMEPAD, gp, sizeof(gp), dma, &start));
    CHECK(usb_hid_queue_vendor_tx_push(&q, ven, dma, &start));

    CHECK(usb_hid_queue_get_last(&q, USB_HID_IF_KEYBOARD, out, &out_len));
    CHECK(out_len == PROTO_HID_KEYBOARD_SIZE && memcmp(out, kbd2, sizeof(kbd2)) == 0);

    CHECK(usb_hid_queue_get_last(&q, USB_HID_IF_CONSUMER, out, &out_len));
    CHECK(out_len == PROTO_HID_CONSUMER_SIZE && memcmp(out, con, sizeof(con)) == 0);

    CHECK(usb_hid_queue_get_last(&q, USB_HID_IF_GAMEPAD, out, &out_len));
    CHECK(out_len == PROTO_HID_GAMEPAD_SIZE && memcmp(out, gp, sizeof(gp)) == 0);

    CHECK(usb_hid_queue_get_last(&q, USB_HID_IF_VENDOR, out, &out_len));
    CHECK(out_len == PROTO_HID_VENDOR_SIZE && memcmp(out, ven, sizeof(ven)) == 0);

    /* Gecersiz IF ve NULL kontrolleri */
    CHECK(!usb_hid_queue_get_last(&q, 4u, out, &out_len));
    CHECK(!usb_hid_queue_get_last(&q, 255u, out, &out_len));
    CHECK(!usb_hid_queue_get_last(NULL, USB_HID_IF_KEYBOARD, out, &out_len));
    CHECK(!usb_hid_queue_get_last(&q, USB_HID_IF_KEYBOARD, NULL, &out_len));
    CHECK(!usb_hid_queue_get_last(&q, USB_HID_IF_KEYBOARD, out, NULL));
}

static void test_vendor_tx_fifo(void)
{
    usb_hid_queue_t q;
    uint8_t pkt[PROTO_HID_VENDOR_SIZE];
    uint8_t dma[PROTO_HID_VENDOR_SIZE];
    bool start = false;
    unsigned i;

    usb_hid_queue_reset(&q);
    CHECK(usb_hid_queue_vendor_tx_free(&q) == USB_HID_VENDOR_TX_SLOTS);
    CHECK(usb_hid_queue_vendor_tx_free(NULL) == 0u);

    /* 1. paket aktif DMA'ya gider (start=true), 8 kuyruk yuvasi bos kalir */
    fill_pattern(pkt, sizeof(pkt), 0x00u);
    CHECK(usb_hid_queue_vendor_tx_push(&q, pkt, dma, &start));
    CHECK(start);
    CHECK(q.ven_tx_busy);
    CHECK(memcmp(dma, pkt, sizeof(pkt)) == 0);
    CHECK(usb_hid_queue_vendor_tx_free(&q) == USB_HID_VENDOR_TX_SLOTS);

    /* Sonraki 8 paket kuyruga alinir */
    for (i = 1u; i <= USB_HID_VENDOR_TX_SLOTS; i++) {
        fill_pattern(pkt, sizeof(pkt), (uint8_t)i);
        CHECK(usb_hid_queue_vendor_tx_push(&q, pkt, dma, &start));
        CHECK(!start);
        CHECK(usb_hid_queue_vendor_tx_free(&q) == (USB_HID_VENDOR_TX_SLOTS - i));
    }
    CHECK(usb_hid_queue_vendor_tx_free(&q) == 0u);

    /* Tasma: 10. paket reddedilir, ven_tx_dropped++ ve ven_tx_last degismez */
    {
        uint8_t prev_last[PROTO_HID_VENDOR_SIZE];
        uint16_t last_len = 0u;
        CHECK(usb_hid_queue_get_last(&q, USB_HID_IF_VENDOR, prev_last, &last_len));
        CHECK(last_len == PROTO_HID_VENDOR_SIZE);

        fill_pattern(pkt, sizeof(pkt), 0x99u);
        CHECK(!usb_hid_queue_vendor_tx_push(&q, pkt, dma, &start));
        CHECK(!start);
        CHECK(q.ven_tx_dropped == 1u);

        CHECK(usb_hid_queue_get_last(&q, USB_HID_IF_VENDOR, pkt, &last_len));
        CHECK(memcmp(pkt, prev_last, sizeof(prev_last)) == 0);
    }

    /* FIFO sirasi ile cekme */
    for (i = 1u; i <= USB_HID_VENDOR_TX_SLOTS; i++) {
        uint8_t expected[PROTO_HID_VENDOR_SIZE];
        fill_pattern(expected, sizeof(expected), (uint8_t)i);
        CHECK(usb_hid_queue_vendor_tx_done(&q, dma));
        CHECK(q.ven_tx_busy);
        CHECK(memcmp(dma, expected, sizeof(expected)) == 0);
        CHECK(usb_hid_queue_vendor_tx_free(&q) == i);
    }

    /* Kuyruk bosalinca done false doner ve busy temizlenir */
    CHECK(!usb_hid_queue_vendor_tx_done(&q, dma));
    CHECK(!q.ven_tx_busy);
    CHECK(usb_hid_queue_vendor_tx_free(&q) == USB_HID_VENDOR_TX_SLOTS);

    /* Halka kuyruk sarma testi (wrap-around) */
    for (i = 0u; i < 16u; i++) {
        fill_pattern(pkt, sizeof(pkt), (uint8_t)(0xA0u + i));
        CHECK(usb_hid_queue_vendor_tx_push(&q, pkt, dma, &start));
        CHECK(start);
        CHECK(memcmp(dma, pkt, sizeof(pkt)) == 0);
        CHECK(!usb_hid_queue_vendor_tx_done(&q, dma));
    }
}

static void test_vendor_rx_fifo(void)
{
    usb_hid_queue_t q;
    uint8_t short_pkt[5] = { 0x57u, 0x01u, 0x10u, 0x22u, 0xAAu };
    uint8_t full_pkt[PROTO_HID_VENDOR_SIZE];
    uint8_t out[PROTO_HID_VENDOR_SIZE];
    unsigned i;

    usb_hid_queue_reset(&q);
    CHECK(usb_hid_queue_vendor_rx_has_space(&q));
    CHECK(!usb_hid_queue_vendor_rx_has_space(NULL));
    CHECK(!usb_hid_queue_vendor_rx_pop(&q, out));

    /* Slot 0: kisa paket sifir dolgulu olmali */
    CHECK(usb_hid_queue_vendor_rx_push(&q, short_pkt, sizeof(short_pkt)));
    CHECK(usb_hid_queue_vendor_rx_has_space(&q));

    /* Slot 1..3: tam 64 B paketler */
    for (i = 1u; i < USB_HID_VENDOR_RX_SLOTS; i++) {
        fill_pattern(full_pkt, sizeof(full_pkt), (uint8_t)(0x30u + i));
        CHECK(usb_hid_queue_vendor_rx_push(&q, full_pkt, sizeof(full_pkt)));
        if (i + 1u < USB_HID_VENDOR_RX_SLOTS) {
            CHECK(usb_hid_queue_vendor_rx_has_space(&q));
        }
    }

    /* 4 slot dolunca has_space() == false */
    CHECK(!usb_hid_queue_vendor_rx_has_space(&q));

    /* Tasma: 5. paket reddedilir ve ven_rx_dropped++ */
    CHECK(!usb_hid_queue_vendor_rx_push(&q, full_pkt, sizeof(full_pkt)));
    CHECK(q.ven_rx_dropped == 1u);

    /* FIFO sirasi ve sifir dolgu dogrulamasi */
    memset(out, 0xFF, sizeof(out));
    CHECK(usb_hid_queue_vendor_rx_pop(&q, out));
    CHECK(memcmp(out, short_pkt, sizeof(short_pkt)) == 0);
    for (i = sizeof(short_pkt); i < PROTO_HID_VENDOR_SIZE; i++) {
        CHECK(out[i] == 0u);
    }
    CHECK(usb_hid_queue_vendor_rx_has_space(&q));

    for (i = 1u; i < USB_HID_VENDOR_RX_SLOTS; i++) {
        uint8_t expected[PROTO_HID_VENDOR_SIZE];
        fill_pattern(expected, sizeof(expected), (uint8_t)(0x30u + i));
        CHECK(usb_hid_queue_vendor_rx_pop(&q, out));
        CHECK(memcmp(out, expected, sizeof(expected)) == 0);
    }
    CHECK(!usb_hid_queue_vendor_rx_pop(&q, out));
}

static void test_queue_reset(void)
{
    usb_hid_queue_t q;
    uint8_t kbd[PROTO_HID_KEYBOARD_SIZE];
    uint8_t ven[PROTO_HID_VENDOR_SIZE];
    uint8_t dma[PROTO_HID_VENDOR_SIZE];
    uint8_t out[PROTO_HID_VENDOR_SIZE];
    uint16_t out_len = 0u;
    bool start = false;
    unsigned i;

    usb_hid_queue_reset(&q);
    fill_pattern(kbd, sizeof(kbd), 0x55u);
    fill_pattern(ven, sizeof(ven), 0x77u);

    CHECK(usb_hid_queue_submit_latest(&q, USB_HID_CH_KEYBOARD, kbd, sizeof(kbd), dma, &start));
    CHECK(usb_hid_queue_submit_latest(&q, USB_HID_CH_KEYBOARD, kbd, sizeof(kbd), dma, &start));
    for (i = 0u; i < USB_HID_VENDOR_TX_SLOTS + 2u; i++) {
        (void)usb_hid_queue_vendor_tx_push(&q, ven, dma, &start);
    }
    for (i = 0u; i < USB_HID_VENDOR_RX_SLOTS + 1u; i++) {
        (void)usb_hid_queue_vendor_rx_push(&q, ven, sizeof(ven));
    }

    CHECK(q.busy_mask != 0u);
    CHECK(q.pending_mask != 0u);
    CHECK(q.ven_tx_dropped > 0u);
    CHECK(q.ven_rx_dropped > 0u);

    usb_hid_queue_reset(&q);
    usb_hid_queue_reset(NULL);

    CHECK(q.busy_mask == 0u);
    CHECK(q.pending_mask == 0u);
    CHECK(q.ven_tx_count == 0u);
    CHECK(!q.ven_tx_busy);
    CHECK(q.ven_tx_dropped == 0u);
    CHECK(q.ven_rx_count == 0u);
    CHECK(q.ven_rx_dropped == 0u);
    CHECK(usb_hid_queue_vendor_tx_free(&q) == USB_HID_VENDOR_TX_SLOTS);
    CHECK(usb_hid_queue_vendor_rx_has_space(&q));
    CHECK(!usb_hid_queue_vendor_rx_pop(&q, out));

    CHECK(usb_hid_queue_get_last(&q, USB_HID_IF_KEYBOARD, out, &out_len));
    for (i = 0u; i < out_len; i++) {
        CHECK(out[i] == 0u);
    }
}

int main(void)
{
    test_latest_wins_channel(USB_HID_CH_KEYBOARD, PROTO_HID_KEYBOARD_SIZE);
    test_latest_wins_channel(USB_HID_CH_CONSUMER, PROTO_HID_CONSUMER_SIZE);
    test_latest_wins_channel(USB_HID_CH_GAMEPAD, PROTO_HID_GAMEPAD_SIZE);
    test_latest_8khz_stress();
    test_get_last();
    test_vendor_tx_fifo();
    test_vendor_rx_fifo();
    test_queue_reset();

    if (g_failures != 0) {
        fprintf(stderr, "test_usb_hid_queue: %d FAILURE(S)\n", g_failures);
        return 1;
    }
    printf("test_usb_hid_queue: ALL PASSED\n");
    return 0;
}
