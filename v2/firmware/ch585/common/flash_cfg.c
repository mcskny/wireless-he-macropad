#include "flash_cfg.h"
#include <string.h>

/* C99 uyumlu derleme zamani sinir ve yerlesim denetimleri */
#define FLASH_CFG_STATIC_ASSERT(name, cond) \
    typedef char flash_cfg_assert_##name[(cond) ? 1 : -1]

FLASH_CFG_STATIC_ASSERT(slot_a_in_safe_range,
                        (FLASH_CFG_SLOT_A_OFFSET + FLASH_CFG_SLOT_SIZE) <= FLASH_CFG_SAFE_LIMIT);
FLASH_CFG_STATIC_ASSERT(slot_b_in_safe_range,
                        (FLASH_CFG_SLOT_B_OFFSET + FLASH_CFG_SLOT_SIZE) <= FLASH_CFG_SAFE_LIMIT);
FLASH_CFG_STATIC_ASSERT(slots_disjoint,
                        (FLASH_CFG_SLOT_A_OFFSET + FLASH_CFG_SLOT_SIZE) <= FLASH_CFG_SLOT_B_OFFSET);
FLASH_CFG_STATIC_ASSERT(record_fits_in_slot,
                        sizeof(flash_cfg_record_t) <= FLASH_CFG_SLOT_SIZE);
FLASH_CFG_STATIC_ASSERT(crc32_is_last_aligned_field,
                        offsetof(flash_cfg_record_t, crc32) ==
                            (sizeof(flash_cfg_record_t) - sizeof(uint32_t)));
FLASH_CFG_STATIC_ASSERT(rf_bond_ext_fits_reserved,
                        14u <= sizeof(((flash_cfg_data_t *)0)->reserved));

#define FLASH_CFG_RF_OWN_ADDR_OFF      0u
#define FLASH_CFG_RF_CHANNEL_MAP_OFF   6u
#define FLASH_CFG_RF_PAIRED_EPOCH_OFF  10u

static void write_le32(uint8_t *dst, uint32_t v)
{
    dst[0] = (uint8_t)(v & 0xFFu);
    dst[1] = (uint8_t)((v >> 8) & 0xFFu);
    dst[2] = (uint8_t)((v >> 16) & 0xFFu);
    dst[3] = (uint8_t)((v >> 24) & 0xFFu);
}

static uint32_t read_le32(const uint8_t *src)
{
    return ((uint32_t)src[0]) |
           ((uint32_t)src[1] << 8) |
           ((uint32_t)src[2] << 16) |
           ((uint32_t)src[3] << 24);
}

static bool range_is_safe(uint32_t offset, uint32_t len)
{
    if (offset > FLASH_CFG_SAFE_LIMIT) {
        return false;
    }
    if (len > (FLASH_CFG_SAFE_LIMIT - offset)) {
        return false;
    }
    return true;
}

static uint32_t slot_to_offset(uint8_t slot)
{
    return (slot == FLASH_CFG_SLOT_B) ? FLASH_CFG_SLOT_B_OFFSET : FLASH_CFG_SLOT_A_OFFSET;
}

static bool seq_is_newer(uint32_t candidate, uint32_t current)
{
    uint32_t diff;
    if (candidate == current) {
        return false;
    }
    /* 0xFFFFFFFF silinmis flash anlamindadir; wrap durumunda dahi atlaniyor. */
    diff = candidate - current;
    return (diff < 0x80000000u);
}

static uint32_t seq_next(uint32_t current)
{
    uint32_t next = current + 1u;
    if (next == 0u || next == FLASH_CFG_SEQ_INVALID) {
        next = 1u;
    }
    return next;
}

uint32_t flash_cfg_crc32(const void *data, size_t len)
{
    const uint8_t *p = (const uint8_t *)data;
    uint32_t crc = 0xFFFFFFFFu;
    size_t i;

    if (!data && len > 0u) {
        return 0u;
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

    return crc ^ 0xFFFFFFFFu;
}

void flash_cfg_data_init_defaults(flash_cfg_data_t *data)
{
    unsigned i;

    if (!data) {
        return;
    }
    memset(data, 0, sizeof(*data));
    data->active_layer       = 0u;
    data->transport_mode     = FLASH_CFG_TRANSPORT_AUTO;
    data->rgb_mode           = 0u;
    data->rgb_brightness     = 128u;
    data->rgb_r              = 255u;
    data->rgb_g              = 255u;
    data->rgb_b              = 255u;
    data->rf_paired          = 0u;
    data->rf_dev_id          = 0u;
    data->vbat_cal_offset_mv = 0;
    data->ble_slot           = 0u;
    data->lighting_idle_code = 0u;
    for (i = 0u; i < FLASH_CFG_PROFILE_BANKS; i++) {
        data->banks[i].valid          = 0u;
        data->banks[i].active_layer   = 0u;
        data->banks[i].rgb_mode       = 3u; /* RGB_MODE_LAYER_COLOR */
        data->banks[i].rgb_brightness = 128u;
        data->banks[i].rgb_r          = 255u;
        data->banks[i].rgb_g          = 255u;
        data->banks[i].rgb_b          = 255u;
        data->banks[i].rgb_flags      = 0u;
        data->banks[i].rgb_speed      = 0u;
        data->banks[i].pad            = 0u;
    }
}

bool flash_cfg_set_rf_bond_ext(flash_cfg_data_t *data,
                               const uint8_t own_addr[6],
                               uint32_t channel_map,
                               uint32_t paired_epoch)
{
    if (!data) {
        return false;
    }

    if (own_addr) {
        memcpy(&data->reserved[FLASH_CFG_RF_OWN_ADDR_OFF], own_addr, 6u);
    } else {
        memset(&data->reserved[FLASH_CFG_RF_OWN_ADDR_OFF], 0, 6u);
    }
    write_le32(&data->reserved[FLASH_CFG_RF_CHANNEL_MAP_OFF], channel_map);
    write_le32(&data->reserved[FLASH_CFG_RF_PAIRED_EPOCH_OFF], paired_epoch);
    return true;
}

bool flash_cfg_get_rf_bond_ext(const flash_cfg_data_t *data,
                               uint8_t out_own_addr[6],
                               uint32_t *out_channel_map,
                               uint32_t *out_paired_epoch)
{
    if (!data) {
        if (out_own_addr) {
            memset(out_own_addr, 0, 6u);
        }
        if (out_channel_map) {
            *out_channel_map = 0u;
        }
        if (out_paired_epoch) {
            *out_paired_epoch = 0u;
        }
        return false;
    }

    if (out_own_addr) {
        memcpy(out_own_addr, &data->reserved[FLASH_CFG_RF_OWN_ADDR_OFF], 6u);
    }
    if (out_channel_map) {
        *out_channel_map = read_le32(&data->reserved[FLASH_CFG_RF_CHANNEL_MAP_OFF]);
    }
    if (out_paired_epoch) {
        *out_paired_epoch = read_le32(&data->reserved[FLASH_CFG_RF_PAIRED_EPOCH_OFF]);
    }
    return true;
}

static void copy_data_canonical(flash_cfg_data_t *dst, const flash_cfg_data_t *src)
{
    unsigned i;

    /* Hedef sifirlanmis kabul edilir; gizli struct padding baytlari daima 0 kalir. */
    memcpy(dst->hall_profile, src->hall_profile, sizeof(dst->hall_profile));
    dst->active_layer       = src->active_layer;
    dst->transport_mode     = src->transport_mode;
    dst->rgb_mode           = src->rgb_mode;
    dst->rgb_brightness     = src->rgb_brightness;
    dst->rgb_r              = src->rgb_r;
    dst->rgb_g              = src->rgb_g;
    dst->rgb_b              = src->rgb_b;
    dst->rf_paired          = src->rf_paired;
    memcpy(dst->rf_peer_addr, src->rf_peer_addr, sizeof(dst->rf_peer_addr));
    dst->rf_dev_id          = src->rf_dev_id;
    dst->vbat_cal_offset_mv = src->vbat_cal_offset_mv;
    memcpy(dst->reserved, src->reserved, sizeof(dst->reserved));
    dst->ble_slot           = src->ble_slot;
    dst->lighting_idle_code = src->lighting_idle_code;
    dst->pad_ext[0]         = 0u;
    dst->pad_ext[1]         = 0u;
    for (i = 0u; i < FLASH_CFG_PROFILE_BANKS; i++) {
        dst->banks[i].valid          = src->banks[i].valid;
        dst->banks[i].active_layer   = src->banks[i].active_layer;
        dst->banks[i].rgb_mode       = src->banks[i].rgb_mode;
        dst->banks[i].rgb_brightness = src->banks[i].rgb_brightness;
        dst->banks[i].rgb_r          = src->banks[i].rgb_r;
        dst->banks[i].rgb_g          = src->banks[i].rgb_g;
        dst->banks[i].rgb_b          = src->banks[i].rgb_b;
        dst->banks[i].rgb_flags      = src->banks[i].rgb_flags;
        dst->banks[i].rgb_speed      = src->banks[i].rgb_speed;
        dst->banks[i].pad            = 0u;
    }
}

bool flash_cfg_record_is_valid(const flash_cfg_record_t *rec)
{
    uint32_t expected_crc;

    if (!rec) {
        return false;
    }
    if (rec->magic != FLASH_CFG_MAGIC) {
        return false;
    }
    if (rec->version != FLASH_CFG_VERSION) {
        return false;
    }
    if (rec->payload_len != (uint16_t)sizeof(flash_cfg_data_t)) {
        return false;
    }
    if (rec->seq == FLASH_CFG_SEQ_INVALID) {
        return false;
    }
    expected_crc = flash_cfg_crc32(rec, offsetof(flash_cfg_record_t, crc32));
    return (rec->crc32 == expected_crc);
}

bool flash_cfg_init(flash_cfg_t *cfg, const flash_cfg_hal_t *hal)
{
    if (!cfg || !hal || !hal->read || !hal->erase || !hal->write) {
        return false;
    }
    /* IRQ kilit cifti birlikte verilmeli ya da birlikte bos birakilmali */
    if ((hal->irq_lock == NULL) != (hal->irq_unlock == NULL)) {
        return false;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->hal         = *hal;
    cfg->active_slot = FLASH_CFG_SLOT_NONE;
    cfg->active_seq  = 0u;
    cfg->has_valid   = false;
    cfg->probed      = false;
    return true;
}

/* Slotu okur; G/Ç hatasi, gecersiz/bos kayit ve gecerli kayit ayri sonuclardir. */
static flash_slot_status_t read_slot_checked(const flash_cfg_hal_t *hal, uint8_t slot,
                                             flash_cfg_record_t *out)
{
    uint32_t off = slot_to_offset(slot);
    if (!range_is_safe(off, (uint32_t)sizeof(*out))) {
        return FLASH_SLOT_IO_ERROR;
    }
    memset(out, 0, sizeof(*out));
    if (hal->read(off, out, (uint32_t)sizeof(*out), hal->ctx) != 0) {
        return FLASH_SLOT_IO_ERROR;
    }
    return flash_cfg_record_is_valid(out) ? FLASH_SLOT_VALID : FLASH_SLOT_INVALID;
}

typedef struct {
    flash_slot_status_t st_a;
    flash_slot_status_t st_b;
    uint8_t  slot;      /* secilen saglam slot veya _NONE */
    uint32_t seq;
} slot_scan_t;

/* Iki slotu da okur (silme/yazma yok). out_data NULL olabilir. */
static void scan_slots(const flash_cfg_hal_t *hal, slot_scan_t *sc, flash_cfg_data_t *out_data)
{
    flash_cfg_record_t rec;
    uint32_t a_seq = 0u;

    sc->slot = FLASH_CFG_SLOT_NONE;
    sc->seq  = 0u;

    sc->st_a = read_slot_checked(hal, FLASH_CFG_SLOT_A, &rec);
    if (sc->st_a == FLASH_SLOT_VALID) {
        a_seq = rec.seq;
        sc->slot = FLASH_CFG_SLOT_A;
        sc->seq  = a_seq;
        if (out_data) {
            memset(out_data, 0, sizeof(*out_data));
            copy_data_canonical(out_data, &rec.data);
        }
    }

    sc->st_b = read_slot_checked(hal, FLASH_CFG_SLOT_B, &rec);
    if (sc->st_b == FLASH_SLOT_VALID) {
        if (sc->st_a != FLASH_SLOT_VALID || seq_is_newer(rec.seq, a_seq)) {
            sc->slot = FLASH_CFG_SLOT_B;
            sc->seq  = rec.seq;
            if (out_data) {
                memset(out_data, 0, sizeof(*out_data));
                copy_data_canonical(out_data, &rec.data);
            }
        }
    }
}

static bool scan_has_io_error(const slot_scan_t *sc)
{
    return (sc->st_a == FLASH_SLOT_IO_ERROR) || (sc->st_b == FLASH_SLOT_IO_ERROR);
}

static void apply_scan(flash_cfg_t *cfg, const slot_scan_t *sc)
{
    cfg->active_slot = sc->slot;
    cfg->active_seq  = (sc->slot == FLASH_CFG_SLOT_NONE) ? 0u : sc->seq;
    cfg->has_valid   = (sc->slot != FLASH_CFG_SLOT_NONE);
    /* Keşif yalniz iki slot da G/Ç hatasiz okunduysa guvenilirdir. */
    cfg->probed      = !scan_has_io_error(sc);
}

bool flash_cfg_load(flash_cfg_t *cfg, flash_cfg_data_t *out_data)
{
    slot_scan_t sc;
    flash_cfg_data_t tmp;

    if (!cfg || !out_data || !cfg->hal.read) {
        return false;
    }

    scan_slots(&cfg->hal, &sc, &tmp);

    if (sc.slot == FLASH_CFG_SLOT_NONE) {
        /* Ikisi de bos/bozuk veya G/Ç hatasi: varsayilan yuklenmeli, probed ancak
         * iki slot da hatasiz okunduysa true olur (G/Ç hatasinda false). */
        apply_scan(cfg, &sc);
        return false;
    }

    *out_data = tmp;
    /* Bir slot VALID, digeri IO_ERROR ise VALID kullanilir ama probed=false kalir;
     * save oncesi yeniden kesif yapilir. */
    apply_scan(cfg, &sc);
    return true;
}

bool flash_cfg_save(flash_cfg_t *cfg, const flash_cfg_data_t *data)
{
    flash_cfg_record_t rec;
    flash_cfg_record_t verify_rec;
    uint8_t target_slot;
    uint32_t target_off;
    uint32_t new_seq;
    uint32_t irq_key = 0u;
    int rc_erase;
    int rc_write;
    int rc_read;

    if (!cfg || !data || !cfg->hal.read || !cfg->hal.erase || !cfg->hal.write) {
        return false;
    }

    /* Ilk yazmadan once iki slot da kesfedilir (okumadan silme yok). */
    if (!cfg->probed) {
        slot_scan_t sc;
        scan_slots(&cfg->hal, &sc, NULL);
        if (scan_has_io_error(&sc)) {
            /* Sagliga emin olunamayan slot varken silme/yazma yapma. */
            return false;
        }
        apply_scan(cfg, &sc);
    }

    /* Ping-pong: aktif slotun karsisindakine yaz; gecerli slot yoksa A'ya yaz */
    if (cfg->has_valid && cfg->active_slot == FLASH_CFG_SLOT_A) {
        target_slot = FLASH_CFG_SLOT_B;
    } else {
        target_slot = FLASH_CFG_SLOT_A;
    }
    target_off = slot_to_offset(target_slot);

    if (!range_is_safe(target_off, FLASH_CFG_SLOT_SIZE) ||
        !range_is_safe(target_off, (uint32_t)sizeof(rec))) {
        return false;
    }

    new_seq = cfg->has_valid ? seq_next(cfg->active_seq) : 1u;

    memset(&rec, 0, sizeof(rec));
    rec.magic       = FLASH_CFG_MAGIC;
    rec.version     = FLASH_CFG_VERSION;
    rec.payload_len = (uint16_t)sizeof(flash_cfg_data_t);
    rec.seq         = new_seq;
    copy_data_canonical(&rec.data, data);
    rec.crc32       = flash_cfg_crc32(&rec, offsetof(flash_cfg_record_t, crc32));

    if (cfg->hal.irq_lock) {
        irq_key = cfg->hal.irq_lock(cfg->hal.ctx);
    }

    rc_erase = cfg->hal.erase(target_off, FLASH_CFG_SLOT_SIZE, cfg->hal.ctx);
    rc_write = (rc_erase == 0)
               ? cfg->hal.write(target_off, &rec, (uint32_t)sizeof(rec), cfg->hal.ctx)
               : -1;
    memset(&verify_rec, 0, sizeof(verify_rec));
    rc_read  = (rc_write == 0)
               ? cfg->hal.read(target_off, &verify_rec, (uint32_t)sizeof(verify_rec), cfg->hal.ctx)
               : -1;

    if (cfg->hal.irq_unlock) {
        cfg->hal.irq_unlock(irq_key, cfg->hal.ctx);
    }

    if (rc_erase != 0 || rc_write != 0 || rc_read != 0) {
        return false;
    }
    if (memcmp(&rec, &verify_rec, sizeof(rec)) != 0) {
        return false;
    }
    if (!flash_cfg_record_is_valid(&verify_rec)) {
        return false;
    }

    cfg->active_slot = target_slot;
    cfg->active_seq  = new_seq;
    cfg->has_valid   = true;
    return true;
}

#ifndef HOST_TEST
#include "CH58x_common.h"

/* ISP585.h 4-bayt hizali RAM tamponu gerektirir; hizasiz veya const kaynaklar
 * icin 256 baytlik (EEPROM_PAGE_SIZE) hizali gecici tampon kullanilir. */
static int ch585_flash_read(uint32_t offset, void *buf, uint32_t len, void *ctx)
{
    uint8_t *dst = (uint8_t *)buf;
    __attribute__((aligned(4))) uint8_t tmp[EEPROM_PAGE_SIZE];
    uint32_t done = 0u;
    (void)ctx;

    if (!buf && len > 0u) {
        return -1;
    }
    if (!range_is_safe(offset, len)) {
        return -1;
    }
    if (len == 0u) {
        return 0;
    }

    if (((uintptr_t)dst & 3u) == 0u) {
        return (EEPROM_READ(offset, dst, len) == 0u) ? 0 : -1;
    }

    while (done < len) {
        uint32_t chunk = len - done;
        if (chunk > sizeof(tmp)) {
            chunk = (uint32_t)sizeof(tmp);
        }
        if (EEPROM_READ(offset + done, tmp, chunk) != 0u) {
            return -1;
        }
        memcpy(dst + done, tmp, chunk);
        done += chunk;
    }
    return 0;
}

static int ch585_flash_erase(uint32_t offset, uint32_t len, void *ctx)
{
    (void)ctx;

    if (!range_is_safe(offset, len)) {
        return -1;
    }
    if (len == 0u || (len % EEPROM_BLOCK_SIZE) != 0u || (offset % EEPROM_BLOCK_SIZE) != 0u) {
        return -1;
    }
    return (EEPROM_ERASE(offset, len) == 0u) ? 0 : -1;
}

static int ch585_flash_write(uint32_t offset, const void *buf, uint32_t len, void *ctx)
{
    const uint8_t *src = (const uint8_t *)buf;
    __attribute__((aligned(4))) uint8_t tmp[EEPROM_PAGE_SIZE];
    uint32_t done = 0u;
    (void)ctx;

    if (!buf && len > 0u) {
        return -1;
    }
    if (!range_is_safe(offset, len)) {
        return -1;
    }

    while (done < len) {
        uint32_t chunk = len - done;
        if (chunk > sizeof(tmp)) {
            chunk = (uint32_t)sizeof(tmp);
        }
        memcpy(tmp, src + done, chunk);
        if (EEPROM_WRITE(offset + done, tmp, chunk) != 0u) {
            return -1;
        }
        done += chunk;
    }
    return 0;
}

static uint32_t ch585_irq_lock(void *ctx)
{
    uint32_t key = 0u;
    (void)ctx;
    SYS_DisableAllIrq(&key);
    return key;
}

static void ch585_irq_unlock(uint32_t key, void *ctx)
{
    (void)ctx;
    SYS_RecoverIrq(key);
}

static const flash_cfg_hal_t s_ch585_flash_hal = {
    .read       = ch585_flash_read,
    .erase      = ch585_flash_erase,
    .write      = ch585_flash_write,
    .irq_lock   = ch585_irq_lock,
    .irq_unlock = ch585_irq_unlock,
    .ctx        = NULL
};

const flash_cfg_hal_t *flash_cfg_ch585_hal(void)
{
    return &s_ch585_flash_hal;
}
#endif /* !HOST_TEST */
