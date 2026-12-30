#include "iap_proto.h"
#include <stdio.h>
#include <string.h>

static int g_failures = 0;

#define CHECK(cond) do { \
    if (!(cond)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
        g_failures++; \
    } \
} while (0)

/* =========================================================================
 * Sahte Code Flash (448 KB) ve DataFlash (32 KB) Ortami
 * ========================================================================= */

#define SIM_CODE_FLASH_SIZE  0x00070000u
#define SIM_DATA_FLASH_SIZE  0x00008000u

typedef struct {
    uint8_t  code[SIM_CODE_FLASH_SIZE];
    uint8_t  df[SIM_DATA_FLASH_SIZE];
    uint32_t boot_sentinel_crc;
    uint32_t df_low_sentinel_crc;
    uint32_t df_high_sentinel_crc;
    int      fail_df_write_countdown; /* >0 ise sayac 0'a inince df_write hata doner */
    bool     reject_flash_ops;
} sim_flash_t;

static sim_flash_t g_sim;

static void sim_init(void)
{
    uint32_t i;

    memset(&g_sim, 0, sizeof(g_sim));
    memset(g_sim.code, 0xFF, sizeof(g_sim.code));
    memset(g_sim.df, 0xFF, sizeof(g_sim.df));

    /* Bootloader alani (0x0000..0x1FFF) korunmali nobetci desenle doldurulur */
    for (i = 0u; i < IAP_BOOT_SIZE; i++) {
        g_sim.code[i] = (uint8_t)((i * 37u + 0x5Au) & 0xFFu);
    }
    g_sim.boot_sentinel_crc = iap_crc32(g_sim.code, IAP_BOOT_SIZE);

    /* DataFlash 0x0000..0x1FFF (flash_cfg) ve 0x7000..0x7FFF (BLE_SNV) nobetci desen */
    for (i = 0u; i < 0x2000u; i++) {
        g_sim.df[i] = (uint8_t)((i * 13u + 0xA5u) & 0xFFu);
    }
    for (i = 0x7000u; i < SIM_DATA_FLASH_SIZE; i++) {
        g_sim.df[i] = (uint8_t)((i * 29u + 0x3Cu) & 0xFFu);
    }
    g_sim.df_low_sentinel_crc  = iap_crc32(&g_sim.df[0x0000u], 0x2000u);
    g_sim.df_high_sentinel_crc = iap_crc32(&g_sim.df[0x7000u], 0x1000u);
}

static void sim_check_protected_regions(void)
{
    CHECK(iap_crc32(g_sim.code, IAP_BOOT_SIZE) == g_sim.boot_sentinel_crc);
    CHECK(iap_crc32(&g_sim.df[0x0000u], 0x2000u) == g_sim.df_low_sentinel_crc);
    CHECK(iap_crc32(&g_sim.df[0x7000u], 0x1000u) == g_sim.df_high_sentinel_crc);
}

static int sim_flash_read(uint32_t addr, void *buf, uint32_t len, void *ctx)
{
    sim_flash_t *s = (sim_flash_t *)ctx;
    if (s->reject_flash_ops || addr > SIM_CODE_FLASH_SIZE || len > (SIM_CODE_FLASH_SIZE - addr)) {
        return -1;
    }
    memcpy(buf, &s->code[addr], len);
    return 0;
}

static int sim_flash_erase(uint32_t addr, uint32_t len, void *ctx)
{
    sim_flash_t *s = (sim_flash_t *)ctx;
    if (s->reject_flash_ops || addr < IAP_APP_BASE || addr > SIM_CODE_FLASH_SIZE ||
        len > (SIM_CODE_FLASH_SIZE - addr) ||
        (addr % IAP_FLASH_SECTOR_SIZE) != 0u || (len % IAP_FLASH_SECTOR_SIZE) != 0u) {
        return -1;
    }
    memset(&s->code[addr], 0xFF, len);
    return 0;
}

static int sim_flash_write(uint32_t addr, const void *buf, uint32_t len, void *ctx)
{
    sim_flash_t *s = (sim_flash_t *)ctx;
    const uint8_t *src = (const uint8_t *)buf;
    uint32_t i;

    if (s->reject_flash_ops || addr < IAP_APP_BASE || addr > SIM_CODE_FLASH_SIZE ||
        len > (SIM_CODE_FLASH_SIZE - addr) || (addr & 3u) != 0u || (len & 3u) != 0u) {
        return -1;
    }
    /* NOR flash davranisi: yalniz 1->0 gecisi (AND) */
    for (i = 0u; i < len; i++) {
        s->code[addr + i] &= src[i];
    }
    return 0;
}

static int sim_df_read(uint32_t offset, void *buf, uint32_t len, void *ctx)
{
    sim_flash_t *s = (sim_flash_t *)ctx;
    if (offset > SIM_DATA_FLASH_SIZE || len > (SIM_DATA_FLASH_SIZE - offset)) {
        return -1;
    }
    memcpy(buf, &s->df[offset], len);
    return 0;
}

static int sim_df_erase(uint32_t offset, uint32_t len, void *ctx)
{
    sim_flash_t *s = (sim_flash_t *)ctx;
    if (offset < IAP_DF_BASE || offset > IAP_DF_END || len > (IAP_DF_END - offset)) {
        return -1;
    }
    memset(&s->df[offset], 0xFF, len);
    return 0;
}

static int sim_df_write(uint32_t offset, const void *buf, uint32_t len, void *ctx)
{
    sim_flash_t *s = (sim_flash_t *)ctx;
    const uint8_t *src = (const uint8_t *)buf;
    uint32_t i;

    if (offset < IAP_DF_BASE || offset > IAP_DF_END || len > (IAP_DF_END - offset)) {
        return -1;
    }
    if (s->fail_df_write_countdown > 0) {
        s->fail_df_write_countdown--;
        if (s->fail_df_write_countdown == 0) {
            return -1;
        }
    }
    for (i = 0u; i < len; i++) {
        s->df[offset + i] &= src[i];
    }
    return 0;
}

static iap_hal_t sim_hal(void)
{
    iap_hal_t h = {
        .flash_read  = sim_flash_read,
        .flash_erase = sim_flash_erase,
        .flash_write = sim_flash_write,
        .df_read     = sim_df_read,
        .df_erase    = sim_df_erase,
        .df_write    = sim_df_write,
        .ctx         = &g_sim
    };
    return h;
}

/* =========================================================================
 * Paket Yardimcilari
 * ========================================================================= */

static void put_u32_le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xFFu);
    p[1] = (uint8_t)((v >> 8) & 0xFFu);
    p[2] = (uint8_t)((v >> 16) & 0xFFu);
    p[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint32_t get_u32_le(const uint8_t *p)
{
    return ((uint32_t)p[0]) |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static void make_pkt(uint8_t req[IAP_HID_PKT_SIZE], uint8_t seq, uint8_t subcmd)
{
    memset(req, 0, IAP_HID_PKT_SIZE);
    req[0] = IAP_HID_MAGIC;
    req[1] = IAP_HID_VERSION;
    req[2] = IAP_HID_CMD_REQ;
    req[3] = seq;
    req[4] = subcmd;
}

static void build_test_image(uint8_t *img_buf,
                             uint32_t payload_len,
                             uint32_t board_id,
                             uint32_t fw_ver,
                             uint8_t seed)
{
    iap_img_hdr_t hdr;
    uint32_t i;

    for (i = 0u; i < payload_len; i++) {
        img_buf[IAP_IMG_HDR_SIZE + i] = (uint8_t)((i * 19u + seed) & 0xFFu);
    }
    /* Ilk komut word'u 0x00000000 veya 0xFFFFFFFF olmamali (or. RISC-V j instruction) */
    if (payload_len >= 4u) {
        img_buf[IAP_IMG_HDR_SIZE + 0u] = 0x6Fu;
        img_buf[IAP_IMG_HDR_SIZE + 1u] = 0x00u;
        img_buf[IAP_IMG_HDR_SIZE + 2u] = 0x40u;
        img_buf[IAP_IMG_HDR_SIZE + 3u] = 0x00u;
    }

    iap_img_hdr_build(&hdr, board_id, fw_ver, img_buf + IAP_IMG_HDR_SIZE, payload_len);
    iap_img_hdr_encode(&hdr, img_buf);
}

static void upload_image_via_proto(iap_ctx_t *ctx,
                                   const uint8_t *img,
                                   uint32_t total_len,
                                   uint32_t board_id,
                                   bool do_verify,
                                   bool do_commit)
{
    uint8_t req[IAP_HID_PKT_SIZE];
    uint8_t rsp[IAP_HID_PKT_SIZE];
    uint32_t erase_len;
    uint32_t off;
    uint8_t seq = 1u;

    erase_len = ((total_len + IAP_FLASH_SECTOR_SIZE - 1u) / IAP_FLASH_SECTOR_SIZE) *
                IAP_FLASH_SECTOR_SIZE;

    make_pkt(req, seq++, IAP_SUBCMD_ERASE);
    put_u32_le(req + 5u, IAP_APP_BASE);
    put_u32_le(req + 9u, erase_len);
    put_u32_le(req + 13u, board_id);
    CHECK(iap_proto_handle_packet(ctx, req, rsp));
    CHECK(rsp[2] == IAP_HID_CMD_RSP);
    CHECK(rsp[5] == IAP_OK);

    for (off = 0u; off < total_len; off += IAP_WRITE_MAX_CHUNK) {
        uint32_t rem = total_len - off;
        uint8_t chunk = (rem > IAP_WRITE_MAX_CHUNK) ? IAP_WRITE_MAX_CHUNK : (uint8_t)rem;
        make_pkt(req, seq++, IAP_SUBCMD_WRITE);
        put_u32_le(req + 5u, IAP_APP_BASE + off);
        req[9] = chunk;
        memcpy(req + IAP_WRITE_HDR_SIZE, img + off, chunk);
        CHECK(iap_proto_handle_packet(ctx, req, rsp));
        CHECK(rsp[5] == IAP_OK);
    }

    if (do_verify) {
        iap_img_hdr_t hdr;
        iap_img_hdr_decode(img, &hdr);
        make_pkt(req, seq++, IAP_SUBCMD_VERIFY);
        put_u32_le(req + 5u, hdr.image_size);
        put_u32_le(req + 9u, hdr.image_crc32);
        CHECK(iap_proto_handle_packet(ctx, req, rsp));
        CHECK(rsp[5] == IAP_OK);
        CHECK(get_u32_le(rsp + 6u) == hdr.image_crc32);
    }

    if (do_commit) {
        make_pkt(req, seq++, IAP_SUBCMD_COMMIT);
        CHECK(iap_proto_handle_packet(ctx, req, rsp));
        CHECK(rsp[5] == IAP_OK);
    }
}

/* =========================================================================
 * Test Senaryolari
 * ========================================================================= */

static void test_crc32_and_range_checks(void)
{
    const char *vec = "123456789";

    CHECK(iap_crc32(vec, 9u) == 0xCBF43926u);

    CHECK(!iap_app_range_valid(0x00000000u, 4096u));
    CHECK(!iap_app_range_valid(0x00001000u, 4096u));
    CHECK(!iap_app_range_valid(0x00001FFCu, 8u));
    CHECK(iap_app_range_valid(0x00002000u, 4096u));
    CHECK(iap_app_range_valid(0x0006F000u, 4096u));
    CHECK(!iap_app_range_valid(0x0006FF00u, 512u));
    CHECK(!iap_app_range_valid(0xFFFFFFFFu, 0x1000u));
    CHECK(!iap_app_range_valid(0x00002000u, 0xFFFFFFFFu));

    CHECK(!iap_df_range_valid(0x0000u, 256u));
    CHECK(!iap_df_range_valid(0x5F00u, 512u));
    CHECK(iap_df_range_valid(0x6000u, 256u));
    CHECK(iap_df_range_valid(0x6100u, 256u));
    CHECK(!iap_df_range_valid(0x6F00u, 512u));
    CHECK(!iap_df_range_valid(0x7000u, 256u));
}

static void test_bounds_and_alignment_rejection(void)
{
    iap_hal_t hal = sim_hal();
    iap_ctx_t ctx;
    uint8_t req[IAP_HID_PKT_SIZE];
    uint8_t rsp[IAP_HID_PKT_SIZE];

    sim_init();
    CHECK(iap_ctx_init(&ctx, &hal, IAP_BOARD_KEYBOARD));

    /* Bootloader bolgesine (0x0000 ve 0x1000) ERASE reddi */
    make_pkt(req, 1u, IAP_SUBCMD_ERASE);
    put_u32_le(req + 5u, 0x00000000u);
    put_u32_le(req + 9u, 4096u);
    put_u32_le(req + 13u, IAP_BOARD_KEYBOARD);
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_ERR_BOUNDS);
    CHECK(ctx.state == IAP_SESS_IDLE);

    make_pkt(req, 2u, IAP_SUBCMD_ERASE);
    put_u32_le(req + 5u, 0x00001000u);
    put_u32_le(req + 9u, 4096u);
    put_u32_le(req + 13u, IAP_BOARD_KEYBOARD);
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_ERR_BOUNDS);

    /* APP sonu tasmasi (0x6FF00 + 512 ve hizali 0x6F000 + 8192) */
    make_pkt(req, 3u, IAP_SUBCMD_ERASE);
    put_u32_le(req + 5u, 0x0006FF00u);
    put_u32_le(req + 9u, 512u);
    put_u32_le(req + 13u, IAP_BOARD_KEYBOARD);
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_ERR_BOUNDS);

    make_pkt(req, 3u, IAP_SUBCMD_ERASE);
    put_u32_le(req + 5u, 0x0006F000u);
    put_u32_le(req + 9u, 8192u);
    put_u32_le(req + 13u, IAP_BOARD_KEYBOARD);
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_ERR_BOUNDS);

    /* Hizasiz ERASE reddi */
    make_pkt(req, 4u, IAP_SUBCMD_ERASE);
    put_u32_le(req + 5u, 0x00002100u);
    put_u32_le(req + 9u, 4096u);
    put_u32_le(req + 13u, IAP_BOARD_KEYBOARD);
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_ERR_ALIGN);

    /* Yanlis board_id ile ERASE reddi */
    make_pkt(req, 5u, IAP_SUBCMD_ERASE);
    put_u32_le(req + 5u, IAP_APP_BASE);
    put_u32_le(req + 9u, 4096u);
    put_u32_le(req + 13u, IAP_BOARD_DONGLE);
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_ERR_BOARD_ID);
    CHECK(ctx.state == IAP_SESS_IDLE);

    /* Gecerli ERASE sonrasinda WRITE sinir/hizalama reddi */
    make_pkt(req, 6u, IAP_SUBCMD_ERASE);
    put_u32_le(req + 5u, IAP_APP_BASE);
    put_u32_le(req + 9u, 4096u);
    put_u32_le(req + 13u, IAP_BOARD_KEYBOARD);
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_OK);

    make_pkt(req, 7u, IAP_SUBCMD_WRITE);
    put_u32_le(req + 5u, 0x00001000u);
    req[9] = 16u;
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_ERR_BOUNDS);

    /* 0x6FF00 + 52 icerde olmalidir, 0x6FFF0 + 32 ise tasma nedeniyle reddedilmelidir */
    make_pkt(req, 8u, IAP_SUBCMD_WRITE);
    put_u32_le(req + 5u, 0x0006FF00u);
    req[9] = 52u;
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_OK);

    make_pkt(req, 8u, IAP_SUBCMD_WRITE);
    put_u32_le(req + 5u, 0x0006FFF0u);
    req[9] = 32u;
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_ERR_BOUNDS);

    /* Tam 0x6FF00 + 512 durumu icin 512 > 52 ayri RED + u32 tasma reddi */
    make_pkt(req, 9u, IAP_SUBCMD_WRITE);
    put_u32_le(req + 5u, 0x0006FF00u);
    req[9] = 53u; /* > IAP_WRITE_MAX_CHUNK */
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_ERR_BAD_ARG);

    make_pkt(req, 10u, IAP_SUBCMD_WRITE);
    put_u32_le(req + 5u, 0xFFFFFFFFu);
    req[9] = 16u;
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_ERR_BOUNDS);

    make_pkt(req, 11u, IAP_SUBCMD_WRITE);
    put_u32_le(req + 5u, IAP_APP_BASE + 2u);
    req[9] = 8u;
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_ERR_ALIGN);

    sim_check_protected_regions();
}

static void test_full_iap_flow_and_boot_decisions(void)
{
    iap_hal_t hal = sim_hal();
    iap_ctx_t ctx;
    iap_boot_decision_t dec;
    uint8_t img[4200];
    uint8_t req[IAP_HID_PKT_SIZE];
    uint8_t rsp[IAP_HID_PKT_SIZE];
    uint32_t img_len = IAP_IMG_HDR_SIZE + 1025u; /* 4'e bolunmeyen payload testi */

    sim_init();

    /* 1. Bos flash: fail-closed -> IAP'de kal */
    CHECK(iap_boot_decide(&hal, IAP_BOARD_KEYBOARD, false, &dec));
    CHECK(dec.stay_in_iap);
    CHECK(dec.reason == IAP_REASON_NO_VALID_STATE);

    /* 2. INFO -> ERASE -> WRITE -> VERIFY -> COMMIT -> REBOOT */
    CHECK(iap_ctx_init(&ctx, &hal, IAP_BOARD_KEYBOARD));
    make_pkt(req, 1u, IAP_SUBCMD_INFO);
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_OK);
    CHECK(rsp[7] == IAP_BOARD_KEYBOARD);
    CHECK(get_u32_le(rsp + 8u) == IAP_APP_BASE);
    CHECK(get_u32_le(rsp + 12u) == IAP_APP_END);
    CHECK(rsp[25] == 0u); /* henuz aktif gecerli slot yok */

    build_test_image(img, 1025u, IAP_BOARD_KEYBOARD, 0x00020100u, 0x11u);
    upload_image_via_proto(&ctx, img, img_len, IAP_BOARD_KEYBOARD, true, true);
    CHECK(ctx.state == IAP_SESS_COMMITTED);

    make_pkt(req, 99u, IAP_SUBCMD_REBOOT);
    req[5] = 0u;
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_OK);
    CHECK(ctx.reboot_requested);

    /* 3. Gecerli imajla normal acilis -> 0x00002040 APP'ye atla */
    CHECK(iap_boot_decide(&hal, IAP_BOARD_KEYBOARD, false, &dec));
    CHECK(!dec.stay_in_iap);
    CHECK(dec.reason == IAP_REASON_BOOT_APP);
    CHECK(dec.entry_addr == IAP_APP_BASE + IAP_IMG_HDR_SIZE);

    /* 4. PB22 aktif LOW iken gecerli imaja ragmen IAP'de kal */
    CHECK(iap_boot_decide(&hal, IAP_BOARD_KEYBOARD, true, &dec));
    CHECK(dec.stay_in_iap);
    CHECK(dec.reason == IAP_REASON_BOOT_PIN);

    /* 5. DataFlash 0x6100 enter_iap_req -> IAP'de kalir VE istegi temizler */
    CHECK(iap_req_write(&hal, IAP_BOARD_KEYBOARD));
    CHECK(iap_boot_decide(&hal, IAP_BOARD_KEYBOARD, false, &dec));
    CHECK(dec.stay_in_iap);
    CHECK(dec.reason == IAP_REASON_DF_REQ);
    CHECK(dec.cleared_req);

    /* Temizlendigi icin bir sonraki acilista tekrar APP'ye atlar */
    CHECK(iap_boot_decide(&hal, IAP_BOARD_KEYBOARD, false, &dec));
    CHECK(!dec.stay_in_iap);
    CHECK(dec.reason == IAP_REASON_BOOT_APP);

    /* 6. Yanlis board_id ile acilis denemesi -> fail-closed */
    CHECK(iap_boot_decide(&hal, IAP_BOARD_DONGLE, false, &dec));
    CHECK(dec.stay_in_iap);
    CHECK(dec.reason == IAP_REASON_BOARD_MISMATCH);

    /* 7. Flash'ta 1 bit bozulma -> CRC hatasi -> fail-closed */
    g_sim.code[IAP_APP_BASE + IAP_IMG_HDR_SIZE + 500u] ^= 0x01u;
    CHECK(iap_boot_decide(&hal, IAP_BOARD_KEYBOARD, false, &dec));
    CHECK(dec.stay_in_iap);
    CHECK(dec.reason == IAP_REASON_BAD_IMAGE);

    sim_check_protected_regions();
}

static void test_power_loss_and_ab_pingpong(void)
{
    iap_hal_t hal = sim_hal();
    iap_ctx_t ctx;
    iap_boot_decision_t dec;
    uint8_t img_v1[1024];
    uint8_t img_v2[1536];
    uint8_t req[IAP_HID_PKT_SIZE];
    uint8_t rsp[IAP_HID_PKT_SIZE];

    sim_init();

    /* Ilk gecerli v1 imajini yukle (ERASE -> Slot A seq=1, COMMIT -> Slot B seq=2) */
    CHECK(iap_ctx_init(&ctx, &hal, IAP_BOARD_DONGLE));
    build_test_image(img_v1, 512u, IAP_BOARD_DONGLE, 0x00010000u, 0x33u);
    upload_image_via_proto(&ctx, img_v1, IAP_IMG_HDR_SIZE + 512u, IAP_BOARD_DONGLE, true, true);
    CHECK(ctx.active_slot == 1u);
    CHECK(ctx.active_seq == 2u);

    CHECK(iap_boot_decide(&hal, IAP_BOARD_DONGLE, false, &dec));
    CHECK(!dec.stay_in_iap);

    /* Yarida kesilme 1: v2 icin ERASE + WRITE yap ama VERIFY/COMMIT olmadan reset! */
    CHECK(iap_ctx_init(&ctx, &hal, IAP_BOARD_DONGLE));
    build_test_image(img_v2, 768u, IAP_BOARD_DONGLE, 0x00020000u, 0x77u);
    upload_image_via_proto(&ctx, img_v2, IAP_IMG_HDR_SIZE + 768u, IAP_BOARD_DONGLE, false, false);

    /* Slot A'da seq=3 UPDATING var -> fail-closed! */
    CHECK(iap_boot_decide(&hal, IAP_BOARD_DONGLE, false, &dec));
    CHECK(dec.stay_in_iap);
    CHECK(dec.reason == IAP_REASON_UPDATING);

    /* COMMIT dogrudan VERIFY olmadan reddedilmeli */
    make_pkt(req, 10u, IAP_SUBCMD_COMMIT);
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_ERR_STATE);

    /* Yarida kesilme 2: VERIFY yap ama COMMIT olmadan reset -> hala fail-closed */
    {
        iap_img_hdr_t h2;
        iap_img_hdr_decode(img_v2, &h2);
        make_pkt(req, 11u, IAP_SUBCMD_VERIFY);
        put_u32_le(req + 5u, h2.image_size);
        put_u32_le(req + 9u, h2.image_crc32);
        CHECK(iap_proto_handle_packet(&ctx, req, rsp));
        CHECK(rsp[5] == IAP_OK);
    }
    CHECK(iap_boot_decide(&hal, IAP_BOARD_DONGLE, false, &dec));
    CHECK(dec.stay_in_iap);
    CHECK(dec.reason == IAP_REASON_UPDATING);

    /* Simdi COMMIT yap -> Slot B'ye seq=4 VALID yazilir ve acilis basarili olur */
    make_pkt(req, 12u, IAP_SUBCMD_COMMIT);
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_OK);
    CHECK(ctx.active_slot == 1u);
    CHECK(ctx.active_seq == 4u);

    CHECK(iap_boot_decide(&hal, IAP_BOARD_DONGLE, false, &dec));
    CHECK(!dec.stay_in_iap);
    CHECK(dec.df_state.fw_ver == 0x00020000u);

    /* Bozuk CRC ile VERIFY reddi ve ENTER ("IAP!") uyumu */
    make_pkt(req, 13u, IAP_SUBCMD_ENTER);
    req[4] = (uint8_t)'I';
    req[5] = (uint8_t)'A';
    req[6] = (uint8_t)'P';
    req[7] = (uint8_t)'!';
    req[8] = 0x00u;
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[2] == IAP_HID_CMD_RSP);
    CHECK(rsp[5] == IAP_OK);
    CHECK(rsp[8] == IAP_BOARD_DONGLE);

    /* Yeniden ERASE + bozuk veri + VERIFY -> IAP_ERR_CRC */
    upload_image_via_proto(&ctx, img_v2, IAP_IMG_HDR_SIZE + 768u, IAP_BOARD_DONGLE, false, false);
    g_sim.code[IAP_APP_BASE + IAP_IMG_HDR_SIZE + 10u] ^= 0xFFu;
    make_pkt(req, 14u, IAP_SUBCMD_VERIFY);
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_ERR_CRC);
    make_pkt(req, 15u, IAP_SUBCMD_COMMIT);
    CHECK(iap_proto_handle_packet(&ctx, req, rsp));
    CHECK(rsp[5] == IAP_ERR_STATE);

    CHECK(iap_boot_decide(&hal, IAP_BOARD_DONGLE, false, &dec));
    CHECK(dec.stay_in_iap);

    sim_check_protected_regions();
}

int main(void)
{
    test_crc32_and_range_checks();
    test_bounds_and_alignment_rejection();
    test_full_iap_flow_and_boot_decisions();
    test_power_loss_and_ab_pingpong();

    if (g_failures != 0) {
        fprintf(stderr, "test_iap_proto FAILED (%d failures)\n", g_failures);
        return 1;
    }
    printf("test_iap_proto PASS\n");
    return 0;
}
