#include "usb_hid_queue.h"
#include "usb_hid_desc.h"
#include <string.h>

static uint16_t latest_ch_size(usb_hid_latest_ch_t ch)
{
    switch (ch) {
        case USB_HID_CH_KEYBOARD: return PROTO_HID_KEYBOARD_SIZE;
        case USB_HID_CH_CONSUMER: return PROTO_HID_CONSUMER_SIZE;
        case USB_HID_CH_GAMEPAD:  return PROTO_HID_GAMEPAD_SIZE;
        default:                  return 0u;
    }
}

static uint8_t *latest_pending_ptr(usb_hid_queue_t *q, usb_hid_latest_ch_t ch)
{
    switch (ch) {
        case USB_HID_CH_KEYBOARD: return q->kbd_pending;
        case USB_HID_CH_CONSUMER: return q->con_pending;
        case USB_HID_CH_GAMEPAD:  return q->gp_pending;
        default:                  return NULL;
    }
}

static uint8_t *latest_last_ptr(usb_hid_queue_t *q, usb_hid_latest_ch_t ch)
{
    switch (ch) {
        case USB_HID_CH_KEYBOARD: return q->kbd_last;
        case USB_HID_CH_CONSUMER: return q->con_last;
        case USB_HID_CH_GAMEPAD:  return q->gp_last;
        default:                  return NULL;
    }
}

void usb_hid_queue_reset(usb_hid_queue_t *q)
{
    if (!q) {
        return;
    }
    memset(q, 0, sizeof(*q));
}

bool usb_hid_queue_submit_latest(usb_hid_queue_t *q,
                                 usb_hid_latest_ch_t ch,
                                 const uint8_t *report,
                                 uint16_t len,
                                 uint8_t *out_dma,
                                 bool *out_start)
{
    uint16_t expected;
    uint8_t bit;
    uint8_t *last_ptr;

    if (!q || !report || !out_dma || !out_start || ch >= USB_HID_CH_COUNT) {
        return false;
    }

    expected = latest_ch_size(ch);
    if (len != expected) {
        return false;
    }

    bit = (uint8_t)(1u << (unsigned)ch);
    last_ptr = latest_last_ptr(q, ch);
    memcpy(last_ptr, report, expected);

    if ((q->busy_mask & bit) == 0u) {
        memcpy(out_dma, report, expected);
        q->busy_mask |= bit;
        q->pending_mask &= (uint8_t)~bit;
        *out_start = true;
    } else {
        memcpy(latest_pending_ptr(q, ch), report, expected);
        q->pending_mask |= bit;
        *out_start = false;
    }

    return true;
}

bool usb_hid_queue_on_latest_done(usb_hid_queue_t *q,
                                  usb_hid_latest_ch_t ch,
                                  uint8_t *out_dma,
                                  uint16_t *out_len)
{
    uint8_t bit;
    uint16_t sz;

    if (!q || !out_dma || !out_len || ch >= USB_HID_CH_COUNT) {
        return false;
    }

    bit = (uint8_t)(1u << (unsigned)ch);
    sz  = latest_ch_size(ch);

    if ((q->pending_mask & bit) != 0u) {
        memcpy(out_dma, latest_pending_ptr(q, ch), sz);
        q->pending_mask &= (uint8_t)~bit;
        q->busy_mask |= bit;
        *out_len = sz;
        return true;
    }

    q->busy_mask &= (uint8_t)~bit;
    *out_len = 0u;
    return false;
}

bool usb_hid_queue_get_last(const usb_hid_queue_t *q,
                            uint8_t iface,
                            uint8_t *out_buf,
                            uint16_t *out_len)
{
    if (!q || !out_buf || !out_len) {
        return false;
    }

    switch (iface) {
        case USB_HID_IF_KEYBOARD:
            memcpy(out_buf, q->kbd_last, PROTO_HID_KEYBOARD_SIZE);
            *out_len = PROTO_HID_KEYBOARD_SIZE;
            return true;
        case USB_HID_IF_CONSUMER:
            memcpy(out_buf, q->con_last, PROTO_HID_CONSUMER_SIZE);
            *out_len = PROTO_HID_CONSUMER_SIZE;
            return true;
        case USB_HID_IF_GAMEPAD:
            memcpy(out_buf, q->gp_last, PROTO_HID_GAMEPAD_SIZE);
            *out_len = PROTO_HID_GAMEPAD_SIZE;
            return true;
        case USB_HID_IF_VENDOR:
            memcpy(out_buf, q->ven_tx_last, PROTO_HID_VENDOR_SIZE);
            *out_len = PROTO_HID_VENDOR_SIZE;
            return true;
        default:
            return false;
    }
}

bool usb_hid_queue_vendor_tx_push(usb_hid_queue_t *q,
                                  const uint8_t pkt[PROTO_HID_VENDOR_SIZE],
                                  uint8_t *out_dma,
                                  bool *out_start)
{
    if (!q || !pkt || !out_dma || !out_start) {
        return false;
    }

    if (!q->ven_tx_busy && q->ven_tx_count == 0u) {
        memcpy(q->ven_tx_last, pkt, PROTO_HID_VENDOR_SIZE);
        memcpy(out_dma, pkt, PROTO_HID_VENDOR_SIZE);
        q->ven_tx_busy = true;
        *out_start = true;
        return true;
    }

    if (q->ven_tx_count >= USB_HID_VENDOR_TX_SLOTS) {
        q->ven_tx_dropped++;
        *out_start = false;
        return false;
    }

    memcpy(q->ven_tx_last, pkt, PROTO_HID_VENDOR_SIZE);
    memcpy(q->ven_tx_buf[q->ven_tx_head], pkt, PROTO_HID_VENDOR_SIZE);
    q->ven_tx_head = (uint8_t)((q->ven_tx_head + 1u) % USB_HID_VENDOR_TX_SLOTS);
    q->ven_tx_count++;
    *out_start = false;
    return true;
}

bool usb_hid_queue_vendor_tx_done(usb_hid_queue_t *q,
                                  uint8_t *out_dma)
{
    if (!q || !out_dma) {
        return false;
    }

    if (q->ven_tx_count > 0u) {
        memcpy(out_dma, q->ven_tx_buf[q->ven_tx_tail], PROTO_HID_VENDOR_SIZE);
        q->ven_tx_tail = (uint8_t)((q->ven_tx_tail + 1u) % USB_HID_VENDOR_TX_SLOTS);
        q->ven_tx_count--;
        q->ven_tx_busy = true;
        return true;
    }

    q->ven_tx_busy = false;
    return false;
}

bool usb_hid_queue_vendor_rx_push(usb_hid_queue_t *q,
                                  const uint8_t *pkt,
                                  uint16_t len)
{
    uint16_t copy_len;

    if (!q || !pkt) {
        return false;
    }
    if (q->ven_rx_count >= USB_HID_VENDOR_RX_SLOTS) {
        q->ven_rx_dropped++;
        return false;
    }

    copy_len = (len > PROTO_HID_VENDOR_SIZE) ? PROTO_HID_VENDOR_SIZE : len;
    memset(q->ven_rx_buf[q->ven_rx_head], 0, PROTO_HID_VENDOR_SIZE);
    if (copy_len > 0u) {
        memcpy(q->ven_rx_buf[q->ven_rx_head], pkt, copy_len);
    }
    q->ven_rx_head = (uint8_t)((q->ven_rx_head + 1u) % USB_HID_VENDOR_RX_SLOTS);
    q->ven_rx_count++;
    return true;
}

bool usb_hid_queue_vendor_rx_pop(usb_hid_queue_t *q,
                                 uint8_t out[PROTO_HID_VENDOR_SIZE])
{
    if (!q || !out || q->ven_rx_count == 0u) {
        return false;
    }

    memcpy(out, q->ven_rx_buf[q->ven_rx_tail], PROTO_HID_VENDOR_SIZE);
    q->ven_rx_tail = (uint8_t)((q->ven_rx_tail + 1u) % USB_HID_VENDOR_RX_SLOTS);
    q->ven_rx_count--;
    return true;
}

bool usb_hid_queue_vendor_rx_has_space(const usb_hid_queue_t *q)
{
    if (!q) {
        return false;
    }
    return q->ven_rx_count < USB_HID_VENDOR_RX_SLOTS;
}

unsigned usb_hid_queue_vendor_tx_free(const usb_hid_queue_t *q)
{
    if (!q) {
        return 0u;
    }
    if (q->ven_tx_count >= USB_HID_VENDOR_TX_SLOTS) {
        return 0u;
    }
    return (unsigned)(USB_HID_VENDOR_TX_SLOTS - q->ven_tx_count);
}
