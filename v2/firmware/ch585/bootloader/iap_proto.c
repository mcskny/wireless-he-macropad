#include "iap_proto.h"
#include <string.h>

#define IAP_STATIC_ASSERT(name, cond) \
    typedef char iap_assert_##name[(cond) ? 1 : -1]

IAP_STATIC_ASSERT(img_hdr_is_64_bytes, sizeof(iap_img_hdr_t) == IAP_IMG_HDR_SIZE);
IAP_STATIC_ASSERT(img_hdr_crc_at_60, offsetof(iap_img_hdr_t, header_crc32) == 60u);
IAP_STATIC_ASSERT(df_state_fits_page, sizeof(iap_df_state_t) <= IAP_FLASH_PAGE_SIZE);
IAP_STATIC_ASSERT(df_state_crc_at_last,
                  offsetof(iap_df_state_t, crc32) == (sizeof(iap_df_state_t) - sizeof(uint32_t)));
IAP_STATIC_ASSERT(df_req_fits_page, sizeof(iap_req_t) <= IAP_FLASH_PAGE_SIZE);
IAP_STATIC_ASSERT(df_req_crc_at_last,
                  offsetof(iap_req_t, crc32) == (sizeof(iap_req_t) - sizeof(uint32_t)));
IAP_STATIC_ASSERT(df_slots_disjoint_and_safe,
                  (IAP_STATE_DF_OFFSET >= IAP_DF_BASE) &&
                  (IAP_STATE_DF_OFFSET + IAP_FLASH_PAGE_SIZE <= IAP_REQ_DF_OFFSET) &&
                  (IAP_REQ_DF_OFFSET + IAP_FLASH_PAGE_SIZE <= IAP_STATE_B_DF_OFFSET) &&
                  (IAP_STATE_B_DF_OFFSET + IAP_FLASH_PAGE_SIZE <= IAP_DF_END));

static uint32_t get_u32_le(const uint8_t *p)
{
    return ((uint32_t)p[0]) |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void put_u32_le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static void put_u16_le(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
}

uint32_t iap_crc32_init(void)
{
    return 0xFFFFFFFFu;
}

uint32_t iap_crc32_update(uint32_t crc, const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    size_t i;

    if (!data && len > 0u) {
        return crc;
    }

    for (i = 0u; i < len; i++) {
        unsigned bit;
        crc ^= (uint32_t)p[i];
        for (bit = 0u; bit < 8u; bit++) {
            if ((crc & 1u) != 0u) {
                crc = (crc >> 1) ^ 0xEDB88320u;
            } else {
                crc >>= 1;
            }
        }
    }
    return crc;
}

uint32_t iap_crc32_finish(uint32_t crc)
{
    return crc ^ 0xFFFFFFFFu;
}

uint32_t iap_crc32(const void *data, size_t len)
{
    return iap_crc32_finish(iap_crc32_update(iap_crc32_init(), data, len));
}

bool iap_app_range_valid(uint32_t addr, uint32_t len)
{
    if (addr < IAP_APP_BASE || addr > IAP_APP_END) {
        return false;
    }
    if (len > (IAP_APP_END - addr)) {
        return false;
    }
    return true;
}

bool iap_df_range_valid(uint32_t offset, uint32_t len)
{
    if (offset < IAP_DF_BASE || offset > IAP_DF_END) {
        return false;
    }
    if (len > (IAP_DF_END - offset)) {
        return false;
    }
    return true;
}

static int hal_flash_read(const iap_hal_t *hal, uint32_t addr, void *buf, uint32_t len)
{
    if (!hal || !hal->flash_read || (!buf && len > 0u)) {
        return -1;
    }
    if (!iap_app_range_valid(addr, len)) {
        return -1;
    }
    return hal->flash_read(addr, buf, len, hal->ctx);
}

static int hal_flash_erase(const iap_hal_t *hal, uint32_t addr, uint32_t len)
{
    if (!hal || !hal->flash_erase || len == 0u) {
        return -1;
    }
    if (!iap_app_range_valid(addr, len)) {
        return -1;
    }
    if ((addr % IAP_FLASH_SECTOR_SIZE) != 0u || (len % IAP_FLASH_SECTOR_SIZE) != 0u) {
        return -1;
    }
    return hal->flash_erase(addr, len, hal->ctx);
}

static int hal_flash_write(const iap_hal_t *hal, uint32_t addr, const void *buf, uint32_t len)
{
    if (!hal || !hal->flash_write || !buf || len == 0u) {
        return -1;
    }
    if (!iap_app_range_valid(addr, len)) {
        return -1;
    }
    if ((addr & 3u) != 0u || (len & 3u) != 0u) {
        return -1;
    }
    return hal->flash_write(addr, buf, len, hal->ctx);
}

static int hal_df_read(const iap_hal_t *hal, uint32_t offset, void *buf, uint32_t len)
{
    if (!hal || !hal->df_read || (!buf && len > 0u)) {
        return -1;
    }
    if (!iap_df_range_valid(offset, len)) {
        return -1;
    }
    return hal->df_read(offset, buf, len, hal->ctx);
}

static int hal_df_erase(const iap_hal_t *hal, uint32_t offset, uint32_t len)
{
    if (!hal || !hal->df_erase || len == 0u) {
        return -1;
    }
    if (!iap_df_range_valid(offset, len)) {
        return -1;
    }
    return hal->df_erase(offset, len, hal->ctx);
}

static int hal_df_write(const iap_hal_t *hal, uint32_t offset, const void *buf, uint32_t len)
{
    if (!hal || !hal->df_write || !buf || len == 0u) {
        return -1;
    }
    if (!iap_df_range_valid(offset, len)) {
        return -1;
    }
    return hal->df_write(offset, buf, len, hal->ctx);
}

void iap_img_hdr_encode(const iap_img_hdr_t *hdr, uint8_t out[IAP_IMG_HDR_SIZE])
{
    uint32_t hcrc;

    if (!hdr || !out) {
        return;
    }
    put_u32_le(out + 0u,  hdr->magic);
    put_u32_le(out + 4u,  hdr->board_id);
    put_u32_le(out + 8u,  hdr->fw_ver);
    put_u32_le(out + 12u, hdr->image_size);
    put_u32_le(out + 16u, hdr->image_crc32);
    put_u32_le(out + 20u, hdr->entry_offset);
    memcpy(out + 24u, hdr->reserved, sizeof(hdr->reserved));
    hcrc = iap_crc32(out, 60u);
    put_u32_le(out + 60u, hcrc);
}

void iap_img_hdr_decode(const uint8_t in[IAP_IMG_HDR_SIZE], iap_img_hdr_t *out)
{
    if (!in || !out) {
        return;
    }
    out->magic        = get_u32_le(in + 0u);
    out->board_id     = get_u32_le(in + 4u);
    out->fw_ver       = get_u32_le(in + 8u);
    out->image_size   = get_u32_le(in + 12u);
    out->image_crc32  = get_u32_le(in + 16u);
    out->entry_offset = get_u32_le(in + 20u);
    memcpy(out->reserved, in + 24u, sizeof(out->reserved));
    out->header_crc32 = get_u32_le(in + 60u);
}

void iap_img_hdr_build(iap_img_hdr_t *hdr,
                       uint32_t board_id,
                       uint32_t fw_ver,
                       const uint8_t *payload,
                       uint32_t payload_len)
{
    uint8_t raw[IAP_IMG_HDR_SIZE];

    if (!hdr) {
        return;
    }
    memset(hdr, 0, sizeof(*hdr));
    memset(hdr->reserved, 0xFF, sizeof(hdr->reserved));
    hdr->magic        = IAP_IMG_MAGIC;
    hdr->board_id     = board_id;
    hdr->fw_ver       = fw_ver;
    hdr->image_size   = IAP_IMG_HDR_SIZE + payload_len;
    hdr->image_crc32  = (payload && payload_len > 0u) ? iap_crc32(payload, payload_len) : iap_crc32(NULL, 0u);
    hdr->entry_offset = IAP_APP_ENTRY_OFFSET;
    iap_img_hdr_encode(hdr, raw);
    hdr->header_crc32 = get_u32_le(raw + 60u);
}

static iap_status_t validate_raw_img_hdr(const uint8_t raw[IAP_IMG_HDR_SIZE],
                                         uint32_t expected_board_id,
                                         iap_img_hdr_t *out_hdr)
{
    iap_img_hdr_t hdr;
    uint32_t calc_hcrc;

    iap_img_hdr_decode(raw, &hdr);
    if (hdr.magic != IAP_IMG_MAGIC) {
        return IAP_ERR_HEADER;
    }
    calc_hcrc = iap_crc32(raw, 60u);
    if (hdr.header_crc32 != calc_hcrc) {
        return IAP_ERR_HEADER;
    }
    if (expected_board_id != IAP_BOARD_UNKNOWN && hdr.board_id != expected_board_id) {
        return IAP_ERR_BOARD_ID;
    }
    if (hdr.image_size <= IAP_IMG_HDR_SIZE || hdr.image_size > IAP_APP_MAX_SIZE) {
        return IAP_ERR_BOUNDS;
    }
    if (hdr.entry_offset != IAP_APP_ENTRY_OFFSET || (hdr.entry_offset & 3u) != 0u) {
        return IAP_ERR_HEADER;
    }
    if (out_hdr) {
        *out_hdr = hdr;
    }
    return IAP_OK;
}

iap_status_t iap_img_hdr_validate(const iap_img_hdr_t *hdr, uint32_t expected_board_id)
{
    uint8_t raw[IAP_IMG_HDR_SIZE];

    if (!hdr) {
        return IAP_ERR_BAD_ARG;
    }
    put_u32_le(raw + 0u,  hdr->magic);
    put_u32_le(raw + 4u,  hdr->board_id);
    put_u32_le(raw + 8u,  hdr->fw_ver);
    put_u32_le(raw + 12u, hdr->image_size);
    put_u32_le(raw + 16u, hdr->image_crc32);
    put_u32_le(raw + 20u, hdr->entry_offset);
    memcpy(raw + 24u, hdr->reserved, sizeof(hdr->reserved));
    put_u32_le(raw + 60u, hdr->header_crc32);

    if (hdr->header_crc32 != iap_crc32(raw, 60u)) {
        return IAP_ERR_HEADER;
    }
    return validate_raw_img_hdr(raw, expected_board_id, NULL);
}

static void encode_df_state(const iap_df_state_t *st, uint8_t out[36])
{
    uint32_t crc;

    put_u32_le(out + 0u,  st->magic);
    put_u32_le(out + 4u,  st->seq);
    put_u32_le(out + 8u,  st->board_id);
    put_u32_le(out + 12u, st->fw_ver);
    put_u32_le(out + 16u, st->image_size);
    put_u32_le(out + 20u, st->image_crc32);
    put_u32_le(out + 24u, st->boot_fail_cnt);
    put_u32_le(out + 28u, st->state);
    crc = iap_crc32(out, 32u);
    put_u32_le(out + 32u, crc);
}

static bool decode_and_check_df_state(const uint8_t in[36], iap_df_state_t *out)
{
    iap_df_state_t st;

    st.magic         = get_u32_le(in + 0u);
    st.seq           = get_u32_le(in + 4u);
    st.board_id      = get_u32_le(in + 8u);
    st.fw_ver        = get_u32_le(in + 12u);
    st.image_size    = get_u32_le(in + 16u);
    st.image_crc32   = get_u32_le(in + 20u);
    st.boot_fail_cnt = get_u32_le(in + 24u);
    st.state         = get_u32_le(in + 28u);
    st.crc32         = get_u32_le(in + 32u);

    if (st.magic != IAP_STATE_MAGIC || st.seq == IAP_DF_SEQ_INVALID) {
        return false;
    }
    if (st.state != IAP_DF_STATE_VALID && st.state != IAP_DF_STATE_UPDATING) {
        return false;
    }
    if (st.crc32 != iap_crc32(in, 32u)) {
        return false;
    }
    *out = st;
    return true;
}

static bool seq_is_newer(uint32_t candidate, uint32_t current)
{
    uint32_t diff;
    if (candidate == current) {
        return false;
    }
    diff = candidate - current;
    return (diff < 0x80000000u);
}

static uint32_t seq_next(uint32_t current)
{
    uint32_t next = current + 1u;
    if (next == 0u || next == IAP_DF_SEQ_INVALID) {
        next = 1u;
    }
    return next;
}

static uint32_t slot_to_df_offset(uint8_t slot)
{
    return (slot == 1u) ? IAP_STATE_B_DF_OFFSET : IAP_STATE_DF_OFFSET;
}

typedef struct {
    bool           io_error;
    bool           has_valid;
    uint8_t        active_slot;
    uint32_t       active_seq;
    iap_df_state_t active_state;
} df_scan_t;

static void scan_df_states(const iap_hal_t *hal, df_scan_t *sc)
{
    uint8_t buf[36];
    iap_df_state_t cand;
    bool a_ok = false;
    uint32_t a_seq = 0u;

    memset(sc, 0, sizeof(*sc));
    sc->active_slot = 0xFFu;

    if (hal_df_read(hal, IAP_STATE_DF_OFFSET, buf, sizeof(buf)) != 0) {
        sc->io_error = true;
        return;
    }
    if (decode_and_check_df_state(buf, &cand)) {
        a_ok = true;
        a_seq = cand.seq;
        sc->has_valid    = true;
        sc->active_slot  = 0u;
        sc->active_seq   = a_seq;
        sc->active_state = cand;
    }

    if (hal_df_read(hal, IAP_STATE_B_DF_OFFSET, buf, sizeof(buf)) != 0) {
        sc->io_error = true;
        return;
    }
    if (decode_and_check_df_state(buf, &cand)) {
        if (!a_ok || seq_is_newer(cand.seq, a_seq)) {
            sc->has_valid    = true;
            sc->active_slot  = 1u;
            sc->active_seq   = cand.seq;
            sc->active_state = cand;
        }
    }
}

static bool write_df_state_slot(const iap_hal_t *hal,
                                uint8_t target_slot,
                                const iap_df_state_t *st)
{
    uint32_t off = slot_to_df_offset(target_slot);
    uint8_t raw[36];
    uint8_t verify[36];

    encode_df_state(st, raw);
    if (hal_df_erase(hal, off, IAP_FLASH_PAGE_SIZE) != 0) {
        return false;
    }
    if (hal_df_write(hal, off, raw, sizeof(raw)) != 0) {
        return false;
    }
    memset(verify, 0, sizeof(verify));
    if (hal_df_read(hal, off, verify, sizeof(verify)) != 0) {
        return false;
    }
    return (memcmp(raw, verify, sizeof(raw)) == 0);
}

static bool check_and_clear_df_req(const iap_hal_t *hal,
                                   uint32_t self_board_id,
                                   bool *out_io_error)
{
    uint8_t buf[16];
    iap_req_t req;
    bool valid = false;

    *out_io_error = false;
    if (hal_df_read(hal, IAP_REQ_DF_OFFSET, buf, sizeof(buf)) != 0) {
        *out_io_error = true;
        return false;
    }

    req.magic    = get_u32_le(buf + 0u);
    req.board_id = get_u32_le(buf + 4u);
    req.flags    = get_u32_le(buf + 8u);
    req.crc32    = get_u32_le(buf + 12u);

    if (req.magic == IAP_REQ_MAGIC) {
        if (req.crc32 == iap_crc32(buf, 12u)) {
            if (req.board_id == IAP_BOARD_UNKNOWN ||
                self_board_id == IAP_BOARD_UNKNOWN ||
                req.board_id == self_board_id) {
                valid = true;
            }
        } else if (req.board_id == 0xFFFFFFFFu &&
                   req.flags == 0xFFFFFFFFu &&
                   req.crc32 == 0xFFFFFFFFu) {
            /* Yaliniz ham 32-bit magic (0x49415031) yazilan durumla geriye donuk uyum */
            valid = true;
        }
    }

    if (valid) {
        if (hal_df_erase(hal, IAP_REQ_DF_OFFSET, IAP_FLASH_PAGE_SIZE) != 0) {
            *out_io_error = true;
        }
    }
    return valid;
}

bool iap_req_write(const iap_hal_t *hal, uint32_t board_id)
{
    uint8_t raw[16];
    uint8_t verify[16];

    if (!hal) {
        return false;
    }
    put_u32_le(raw + 0u, IAP_REQ_MAGIC);
    put_u32_le(raw + 4u, board_id);
    put_u32_le(raw + 8u, 0u);
    put_u32_le(raw + 12u, iap_crc32(raw, 12u));

    if (hal_df_erase(hal, IAP_REQ_DF_OFFSET, IAP_FLASH_PAGE_SIZE) != 0) {
        return false;
    }
    if (hal_df_write(hal, IAP_REQ_DF_OFFSET, raw, sizeof(raw)) != 0) {
        return false;
    }
    memset(verify, 0, sizeof(verify));
    if (hal_df_read(hal, IAP_REQ_DF_OFFSET, verify, sizeof(verify)) != 0) {
        return false;
    }
    return (memcmp(raw, verify, sizeof(raw)) == 0);
}

static iap_status_t verify_app_image_in_flash(const iap_hal_t *hal,
                                              uint32_t expected_board_id,
                                              uint32_t expected_size,
                                              uint32_t expected_crc32,
                                              iap_img_hdr_t *out_hdr,
                                              uint32_t *out_calc_crc32)
{
    uint8_t raw_hdr[IAP_IMG_HDR_SIZE];
    uint8_t chunk[256];
    uint8_t entry_word_raw[4];
    iap_img_hdr_t hdr;
    iap_status_t st;
    uint32_t remaining;
    uint32_t addr;
    uint32_t crc;
    uint32_t entry_word;

    if (hal_flash_read(hal, IAP_APP_BASE, raw_hdr, sizeof(raw_hdr)) != 0) {
        return IAP_ERR_IO;
    }

    st = validate_raw_img_hdr(raw_hdr, expected_board_id, &hdr);
    if (st != IAP_OK) {
        return st;
    }

    if (expected_size != 0u && hdr.image_size != expected_size) {
        return IAP_ERR_BAD_ARG;
    }
    if (expected_crc32 != 0u && hdr.image_crc32 != expected_crc32) {
        return IAP_ERR_CRC;
    }

    if (hal_flash_read(hal, IAP_APP_BASE + hdr.entry_offset, entry_word_raw, 4u) != 0) {
        return IAP_ERR_IO;
    }
    entry_word = get_u32_le(entry_word_raw);
    if (entry_word == 0xFFFFFFFFu || entry_word == 0x00000000u) {
        return IAP_ERR_HEADER;
    }

    crc = iap_crc32_init();
    addr = IAP_APP_BASE + IAP_IMG_HDR_SIZE;
    remaining = hdr.image_size - IAP_IMG_HDR_SIZE;

    while (remaining > 0u) {
        uint32_t take = (remaining > sizeof(chunk)) ? (uint32_t)sizeof(chunk) : remaining;
        if (hal_flash_read(hal, addr, chunk, take) != 0) {
            return IAP_ERR_IO;
        }
        crc = iap_crc32_update(crc, chunk, take);
        addr += take;
        remaining -= take;
    }
    crc = iap_crc32_finish(crc);

    if (out_calc_crc32) {
        *out_calc_crc32 = crc;
    }
    if (crc != hdr.image_crc32) {
        return IAP_ERR_CRC;
    }
    if (out_hdr) {
        *out_hdr = hdr;
    }
    return IAP_OK;
}

bool iap_boot_decide(const iap_hal_t *hal,
                     uint32_t self_board_id,
                     bool boot_pin_active,
                     iap_boot_decision_t *out)
{
    bool req_io_err = false;
    bool has_req;
    df_scan_t sc;
    iap_img_hdr_t hdr;
    iap_status_t vst;

    if (!out) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    out->stay_in_iap = true;
    out->reason      = IAP_REASON_NO_VALID_STATE;

    if (!hal) {
        out->reason = IAP_REASON_IO_ERROR;
        return false;
    }

    has_req = check_and_clear_df_req(hal, self_board_id, &req_io_err);
    out->cleared_req = has_req && !req_io_err;

    scan_df_states(hal, &sc);
    if (sc.has_valid) {
        out->has_df_state = true;
        out->df_state     = sc.active_state;
    }

    if (has_req) {
        out->stay_in_iap = true;
        out->reason      = IAP_REASON_DF_REQ;
        return true;
    }

    if (boot_pin_active) {
        out->stay_in_iap = true;
        out->reason      = IAP_REASON_BOOT_PIN;
        return true;
    }

    if (req_io_err || sc.io_error) {
        out->stay_in_iap = true;
        out->reason      = IAP_REASON_IO_ERROR;
        return false;
    }

    if (!sc.has_valid) {
        out->stay_in_iap = true;
        out->reason      = IAP_REASON_NO_VALID_STATE;
        return true;
    }

    if (sc.active_state.state != IAP_DF_STATE_VALID) {
        out->stay_in_iap = true;
        out->reason      = IAP_REASON_UPDATING;
        return true;
    }

    if (self_board_id != IAP_BOARD_UNKNOWN &&
        sc.active_state.board_id != self_board_id) {
        out->stay_in_iap = true;
        out->reason      = IAP_REASON_BOARD_MISMATCH;
        return true;
    }

    vst = verify_app_image_in_flash(hal,
                                    self_board_id,
                                    sc.active_state.image_size,
                                    sc.active_state.image_crc32,
                                    &hdr,
                                    NULL);
    if (vst != IAP_OK) {
        out->stay_in_iap = true;
        out->reason      = (vst == IAP_ERR_BOARD_ID) ? IAP_REASON_BOARD_MISMATCH : IAP_REASON_BAD_IMAGE;
        return true;
    }

    out->stay_in_iap = false;
    out->reason      = IAP_REASON_BOOT_APP;
    out->entry_addr  = IAP_APP_BASE + hdr.entry_offset;
    return true;
}

bool iap_ctx_init(iap_ctx_t *ctx, const iap_hal_t *hal, uint32_t board_id)
{
    df_scan_t sc;

    if (!ctx || !hal || !hal->flash_read || !hal->flash_erase || !hal->flash_write ||
        !hal->df_read || !hal->df_erase || !hal->df_write) {
        return false;
    }

    memset(ctx, 0, sizeof(*ctx));
    ctx->hal         = *hal;
    ctx->board_id    = board_id;
    ctx->state       = IAP_SESS_IDLE;
    ctx->active_slot = 0xFFu;

    scan_df_states(&ctx->hal, &sc);
    if (!sc.io_error && sc.has_valid) {
        ctx->has_active_state = true;
        ctx->active_slot      = sc.active_slot;
        ctx->active_seq       = sc.active_seq;
        ctx->active_state     = sc.active_state;
    }
    return true;
}

static bool mark_df_state(iap_ctx_t *ctx,
                          uint32_t df_state_val,
                          uint32_t fw_ver,
                          uint32_t image_size,
                          uint32_t image_crc32)
{
    uint8_t target_slot;
    uint32_t next_s;
    iap_df_state_t st;

    if (ctx->has_active_state && ctx->active_slot == 0u) {
        target_slot = 1u;
    } else {
        target_slot = 0u;
    }
    next_s = ctx->has_active_state ? seq_next(ctx->active_seq) : 1u;

    memset(&st, 0, sizeof(st));
    st.magic         = IAP_STATE_MAGIC;
    st.seq           = next_s;
    st.board_id      = ctx->board_id;
    st.fw_ver        = fw_ver;
    st.image_size    = image_size;
    st.image_crc32   = image_crc32;
    st.boot_fail_cnt = 0u;
    st.state         = df_state_val;

    if (!write_df_state_slot(&ctx->hal, target_slot, &st)) {
        return false;
    }

    ctx->has_active_state = true;
    ctx->active_slot      = target_slot;
    ctx->active_seq       = next_s;
    ctx->active_state     = st;
    return true;
}

static void init_rsp(uint8_t rsp[IAP_HID_PKT_SIZE], uint8_t seq, uint8_t subcmd, iap_status_t st)
{
    memset(rsp, 0, IAP_HID_PKT_SIZE);
    rsp[0] = IAP_HID_MAGIC;
    rsp[1] = IAP_HID_VERSION;
    rsp[2] = IAP_HID_CMD_RSP;
    rsp[3] = seq;
    rsp[4] = subcmd;
    rsp[5] = (uint8_t)st;
}

static void handle_info(const iap_ctx_t *ctx, uint8_t seq, uint8_t rsp[IAP_HID_PKT_SIZE])
{
    bool valid_img = ctx->has_active_state && (ctx->active_state.state == IAP_DF_STATE_VALID);

    init_rsp(rsp, seq, IAP_SUBCMD_INFO, IAP_OK);
    rsp[6] = IAP_HID_VERSION;
    rsp[7] = (uint8_t)(ctx->board_id & 0xFFu);
    put_u32_le(rsp + 8u,  IAP_APP_BASE);
    put_u32_le(rsp + 12u, IAP_APP_END);
    put_u32_le(rsp + 16u, IAP_FLASH_SECTOR_SIZE);
    put_u32_le(rsp + 20u, IAP_FLASH_PAGE_SIZE);
    rsp[24] = (uint8_t)ctx->state;
    rsp[25] = valid_img ? 1u : 0u;
    put_u32_le(rsp + 26u, valid_img ? ctx->active_state.fw_ver : 0u);
    put_u32_le(rsp + 30u, valid_img ? ctx->active_state.image_size : 0u);
    put_u32_le(rsp + 34u, ctx->has_active_state ? ctx->active_state.boot_fail_cnt : 0u);
}

static void handle_enter(const iap_ctx_t *ctx,
                         const uint8_t req[IAP_HID_PKT_SIZE],
                         uint8_t rsp[IAP_HID_PKT_SIZE])
{
    uint8_t seq = req[3];

    if (req[4] != (uint8_t)'I' || req[5] != (uint8_t)'A' ||
        req[6] != (uint8_t)'P' || req[7] != (uint8_t)'!') {
        init_rsp(rsp, seq, req[4], IAP_ERR_BAD_ARG);
        return;
    }
    if (req[8] != 0x00u) {
        init_rsp(rsp, seq, IAP_SUBCMD_ENTER, IAP_ERR_UNSUPPORTED);
        return;
    }

    init_rsp(rsp, seq, IAP_SUBCMD_ENTER, IAP_OK);
    put_u16_le(rsp + 6u, 0u); /* bootloader zaten IAP modunda, reboot gecikmesi 0 */
    rsp[8] = (uint8_t)(ctx->board_id & 0xFFu);
}

static void handle_erase(iap_ctx_t *ctx,
                         const uint8_t req[IAP_HID_PKT_SIZE],
                         uint8_t rsp[IAP_HID_PKT_SIZE])
{
    uint8_t seq = req[3];
    uint32_t addr = get_u32_le(req + 5u);
    uint32_t len  = get_u32_le(req + 9u);
    uint32_t req_board_id = get_u32_le(req + 13u);

    if (ctx->board_id != IAP_BOARD_UNKNOWN && req_board_id != ctx->board_id) {
        init_rsp(rsp, seq, IAP_SUBCMD_ERASE, IAP_ERR_BOARD_ID);
        return;
    }
    if (len == 0u) {
        init_rsp(rsp, seq, IAP_SUBCMD_ERASE, IAP_ERR_BAD_ARG);
        return;
    }
    if (!iap_app_range_valid(addr, len)) {
        init_rsp(rsp, seq, IAP_SUBCMD_ERASE, IAP_ERR_BOUNDS);
        return;
    }
    if ((addr % IAP_FLASH_SECTOR_SIZE) != 0u || (len % IAP_FLASH_SECTOR_SIZE) != 0u) {
        init_rsp(rsp, seq, IAP_SUBCMD_ERASE, IAP_ERR_ALIGN);
        return;
    }

    /* Fail-closed: Flash silinmeden once DataFlash durumu UPDATING yapilir. */
    if (!ctx->has_active_state || ctx->active_state.state != IAP_DF_STATE_UPDATING) {
        if (!mark_df_state(ctx, IAP_DF_STATE_UPDATING, 0u, 0u, 0u)) {
            init_rsp(rsp, seq, IAP_SUBCMD_ERASE, IAP_ERR_IO);
            return;
        }
    }

    ctx->state         = IAP_SESS_UPDATING;
    ctx->bytes_written = 0u;
    memset(&ctx->verified_hdr, 0, sizeof(ctx->verified_hdr));

    if (hal_flash_erase(&ctx->hal, addr, len) != 0) {
        init_rsp(rsp, seq, IAP_SUBCMD_ERASE, IAP_ERR_IO);
        return;
    }

    init_rsp(rsp, seq, IAP_SUBCMD_ERASE, IAP_OK);
    put_u32_le(rsp + 6u, addr);
    put_u32_le(rsp + 10u, len);
}

static void handle_write(iap_ctx_t *ctx,
                         const uint8_t req[IAP_HID_PKT_SIZE],
                         uint8_t rsp[IAP_HID_PKT_SIZE])
{
    uint8_t seq = req[3];
    uint32_t addr = get_u32_le(req + 5u);
    uint8_t len   = req[9];
    uint32_t aligned_len;
    uint8_t buf[IAP_WRITE_MAX_CHUNK + 4u];

    if (ctx->state != IAP_SESS_UPDATING && ctx->state != IAP_SESS_VERIFIED) {
        init_rsp(rsp, seq, IAP_SUBCMD_WRITE, IAP_ERR_STATE);
        return;
    }
    if (len == 0u || len > IAP_WRITE_MAX_CHUNK) {
        init_rsp(rsp, seq, IAP_SUBCMD_WRITE, IAP_ERR_BAD_ARG);
        return;
    }
    if (!iap_app_range_valid(addr, (uint32_t)len)) {
        init_rsp(rsp, seq, IAP_SUBCMD_WRITE, IAP_ERR_BOUNDS);
        return;
    }
    if ((addr & 3u) != 0u) {
        init_rsp(rsp, seq, IAP_SUBCMD_WRITE, IAP_ERR_ALIGN);
        return;
    }

    aligned_len = (((uint32_t)len) + 3u) & ~3u;
    if (!iap_app_range_valid(addr, aligned_len)) {
        init_rsp(rsp, seq, IAP_SUBCMD_WRITE, IAP_ERR_BOUNDS);
        return;
    }

    ctx->state = IAP_SESS_UPDATING;
    memset(buf, 0xFF, sizeof(buf));
    memcpy(buf, req + IAP_WRITE_HDR_SIZE, len);

    if (hal_flash_write(&ctx->hal, addr, buf, aligned_len) != 0) {
        init_rsp(rsp, seq, IAP_SUBCMD_WRITE, IAP_ERR_IO);
        return;
    }

    ctx->bytes_written += (uint32_t)len;
    init_rsp(rsp, seq, IAP_SUBCMD_WRITE, IAP_OK);
    put_u32_le(rsp + 6u, addr);
    rsp[10] = len;
}

static void handle_verify(iap_ctx_t *ctx,
                          const uint8_t req[IAP_HID_PKT_SIZE],
                          uint8_t rsp[IAP_HID_PKT_SIZE])
{
    uint8_t seq = req[3];
    uint32_t exp_size  = get_u32_le(req + 5u);
    uint32_t exp_crc32 = get_u32_le(req + 9u);
    iap_img_hdr_t hdr;
    uint32_t calc_crc = 0u;
    iap_status_t st;

    if (ctx->state != IAP_SESS_UPDATING && ctx->state != IAP_SESS_VERIFIED) {
        init_rsp(rsp, seq, IAP_SUBCMD_VERIFY, IAP_ERR_STATE);
        return;
    }

    st = verify_app_image_in_flash(&ctx->hal, ctx->board_id, exp_size, exp_crc32, &hdr, &calc_crc);
    if (st != IAP_OK) {
        ctx->state = IAP_SESS_UPDATING;
        init_rsp(rsp, seq, IAP_SUBCMD_VERIFY, st);
        put_u32_le(rsp + 6u, calc_crc);
        return;
    }

    ctx->verified_hdr = hdr;
    ctx->state        = IAP_SESS_VERIFIED;
    init_rsp(rsp, seq, IAP_SUBCMD_VERIFY, IAP_OK);
    put_u32_le(rsp + 6u,  calc_crc);
    put_u32_le(rsp + 10u, hdr.image_size);
    put_u32_le(rsp + 14u, hdr.fw_ver);
}

static void handle_commit(iap_ctx_t *ctx,
                          const uint8_t req[IAP_HID_PKT_SIZE],
                          uint8_t rsp[IAP_HID_PKT_SIZE])
{
    uint8_t seq = req[3];
    iap_img_hdr_t hdr;
    iap_status_t st;

    if (ctx->state != IAP_SESS_VERIFIED) {
        init_rsp(rsp, seq, IAP_SUBCMD_COMMIT, IAP_ERR_STATE);
        return;
    }

    /* Commit oncesi son kez baslik + CRC dogrula */
    st = verify_app_image_in_flash(&ctx->hal,
                                   ctx->board_id,
                                   ctx->verified_hdr.image_size,
                                   ctx->verified_hdr.image_crc32,
                                   &hdr,
                                   NULL);
    if (st != IAP_OK) {
        ctx->state = IAP_SESS_UPDATING;
        init_rsp(rsp, seq, IAP_SUBCMD_COMMIT, st);
        return;
    }

    if (!mark_df_state(ctx, IAP_DF_STATE_VALID, hdr.fw_ver, hdr.image_size, hdr.image_crc32)) {
        init_rsp(rsp, seq, IAP_SUBCMD_COMMIT, IAP_ERR_IO);
        return;
    }

    ctx->state = IAP_SESS_COMMITTED;
    init_rsp(rsp, seq, IAP_SUBCMD_COMMIT, IAP_OK);
    put_u32_le(rsp + 6u, ctx->active_seq);
}

static void handle_reboot(iap_ctx_t *ctx,
                          const uint8_t req[IAP_HID_PKT_SIZE],
                          uint8_t rsp[IAP_HID_PKT_SIZE])
{
    uint8_t seq = req[3];

    ctx->reboot_requested = true;
    ctx->reboot_mode      = req[5];
    init_rsp(rsp, seq, IAP_SUBCMD_REBOOT, IAP_OK);
    rsp[6] = ctx->reboot_mode;
}

bool iap_proto_handle_packet(iap_ctx_t *ctx,
                             const uint8_t req[IAP_HID_PKT_SIZE],
                             uint8_t rsp[IAP_HID_PKT_SIZE])
{
    uint8_t seq;
    uint8_t subcmd;

    if (!ctx || !req || !rsp) {
        return false;
    }

    seq    = req[3];
    subcmd = req[4];

    if (req[0] != IAP_HID_MAGIC || req[1] != IAP_HID_VERSION) {
        init_rsp(rsp, seq, subcmd, IAP_ERR_BAD_HEADER);
        return true;
    }
    if (req[2] != IAP_HID_CMD_REQ) {
        init_rsp(rsp, seq, subcmd, IAP_ERR_UNKNOWN_CMD);
        return true;
    }

    switch (subcmd) {
        case IAP_SUBCMD_INFO:
            handle_info(ctx, seq, rsp);
            return true;
        case IAP_SUBCMD_ERASE:
            handle_erase(ctx, req, rsp);
            return true;
        case IAP_SUBCMD_WRITE:
            handle_write(ctx, req, rsp);
            return true;
        case IAP_SUBCMD_VERIFY:
            handle_verify(ctx, req, rsp);
            return true;
        case IAP_SUBCMD_COMMIT:
            handle_commit(ctx, req, rsp);
            return true;
        case IAP_SUBCMD_REBOOT:
            handle_reboot(ctx, req, rsp);
            return true;
        case IAP_SUBCMD_ENTER:
            handle_enter(ctx, req, rsp);
            return true;
        default:
            init_rsp(rsp, seq, subcmd, IAP_ERR_UNKNOWN_CMD);
            return true;
    }
}
