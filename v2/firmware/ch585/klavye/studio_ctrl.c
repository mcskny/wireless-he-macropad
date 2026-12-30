#include "studio_ctrl.h"
#include "rf_link.h"
#include <string.h>

static uint16_t read_u16_le(const uint8_t *p)
{
    return (uint16_t)p[0] | (uint16_t)((uint16_t)p[1] << 8);
}

static uint32_t read_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static int16_t read_i16_le(const uint8_t *p)
{
    uint32_t u = (uint32_t)p[0] | ((uint32_t)p[1] << 8);
    if (u >= 0x8000u) {
        return (int16_t)((int32_t)u - 65536);
    }
    return (int16_t)u;
}

static bool save_flash(studio_ctrl_t *sc)
{
    if (!sc->cfg_data) {
        return false;
    }
    if (sc->hooks.on_save_flash != NULL) {
        return sc->hooks.on_save_flash(sc->flash_cfg, sc->cfg_data, sc->hooks.ctx);
    }
    if (!sc->flash_cfg) {
        return false;
    }
    return flash_cfg_save(sc->flash_cfg, sc->cfg_data);
}

static void reset_staging(studio_ctrl_t *sc)
{
    memset(sc->staging, 0, sizeof(sc->staging));
    memset(sc->rx_mask, 0, sizeof(sc->rx_mask));
    sc->staging_total_len  = 0u;
    sc->staging_profile_id = 0u;
    sc->staging_active     = false;
}

static bool staging_is_complete(const uint8_t *rx_mask, uint16_t total_len)
{
    uint16_t full_bytes = (uint16_t)(total_len >> 3);
    uint8_t  rem_bits   = (uint8_t)(total_len & 7u);
    uint16_t i;

    for (i = 0u; i < full_bytes; i++) {
        if (rx_mask[i] != 0xFFu) {
            return false;
        }
    }
    if (rem_bits > 0u) {
        uint8_t mask = (uint8_t)((1u << rem_bits) - 1u);
        if ((rx_mask[full_bytes] & mask) != mask) {
            return false;
        }
    }
    return true;
}

static uint8_t handle_light_profile(studio_ctrl_t *sc, const uint8_t *data, uint8_t len)
{
    uint8_t mode;
    uint8_t brightness;
    rgb_color_t color;
    uint8_t flags;
    uint8_t speed;
    uint8_t eff_flags;
    uint8_t layer;

    if (len != 7u || !data) {
        return USB_VERR_BAD_ARG;
    }

    mode       = data[0];
    brightness = data[1];
    color.r    = data[2];
    color.g    = data[3];
    color.b    = data[4];
    flags      = data[5];
    speed      = data[6];

    if (mode > (uint8_t)RGB_MODE_STARLIGHT || speed > 100u) {
        return USB_VERR_BAD_ARG;
    }
    eff_flags = (uint8_t)((flags >> 1) & 0x03u);

    layer = 0u;
    if (sc->keys != NULL) {
        layer = sc->keys->active_layer;
    } else if (sc->cfg_data != NULL) {
        layer = sc->cfg_data->active_layer;
    }

    if (sc->rgb != NULL) {
        uint16_t decay_ms;

        rgb_sk6812_set_mode(sc->rgb, (rgb_mode_t)mode);
        rgb_sk6812_set_brightness(sc->rgb, brightness);
        rgb_sk6812_set_static_color(sc->rgb, color);
        rgb_sk6812_set_effect_flags(sc->rgb, eff_flags);
        if (speed >= 1u) {
            rgb_sk6812_set_speed(sc->rgb, speed);
            decay_ms = (uint16_t)(((uint32_t)rgb_speed_to_period_ms(speed) * 45u) / 100u);
        } else {
            decay_ms = sc->rgb->engine.reactive_decay_ms;
        }
        if (decay_ms < 120u) {
            decay_ms = 120u;
        }
        rgb_sk6812_set_reactive_colors(sc->rgb, (rgb_color_t){ 0u, 0u, 0u }, color, decay_ms);
        rgb_sk6812_set_layer(sc->rgb, layer);
        rgb_sk6812_set_power(sc->rgb, mode != (uint8_t)RGB_MODE_OFF);
    }

    if (sc->cfg_data != NULL) {
        sc->cfg_data->rgb_mode       = mode;
        sc->cfg_data->rgb_brightness = brightness;
        sc->cfg_data->rgb_r          = color.r;
        sc->cfg_data->rgb_g          = color.g;
        sc->cfg_data->rgb_b          = color.b;
    }

    if (sc->hooks.on_light_changed != NULL) {
        sc->hooks.on_light_changed(mode, brightness, color, eff_flags, speed, sc->hooks.ctx);
    }

    if ((flags & 1u) != 0u) {
        if (!save_flash(sc)) {
            return STUDIO_CTRL_ERR;
        }
    }

    return USB_VERR_OK;
}

static uint8_t handle_active_layer(studio_ctrl_t *sc, const uint8_t *data, uint8_t len)
{
    uint8_t layer;

    if ((len != 1u && len != 2u) || !data) {
        return USB_VERR_BAD_ARG;
    }

    layer = data[0];
    if (layer >= HALL_LAYERS || !sc->keys) {
        return USB_VERR_BAD_ARG;
    }
    if (!key_pipeline_set_layer(sc->keys, layer)) {
        return USB_VERR_BAD_ARG;
    }

    if (sc->cfg_data != NULL) {
        sc->cfg_data->active_layer = layer;
    }
    if (sc->rgb != NULL) {
        rgb_sk6812_set_layer(sc->rgb, layer);
    }
    if (sc->hooks.on_layer_changed != NULL) {
        sc->hooks.on_layer_changed(layer, sc->hooks.ctx);
    }

    if (len == 2u && (data[1] & 1u) != 0u) {
        if (!save_flash(sc)) {
            return STUDIO_CTRL_ERR;
        }
    }

    return USB_VERR_OK;
}

static uint8_t handle_studio_op(studio_ctrl_t *sc, const uint8_t *data, uint8_t len)
{
    uint8_t op;

    if (len < 1u || !data) {
        return USB_VERR_BAD_ARG;
    }

    op = data[0];
    switch (op) {
        case STUDIO_OP_SAVE:
            if (len != 1u) {
                return USB_VERR_BAD_ARG;
            }
            if (sc->cfg_data != NULL && sc->keys != NULL) {
                memcpy(sc->cfg_data->hall_profile, sc->keys->profile, HALL_PROFILE_SIZE);
                sc->cfg_data->active_layer = sc->keys->active_layer;
            }
            if (!save_flash(sc)) {
                return STUDIO_CTRL_ERR;
            }
            return USB_VERR_OK;

        case STUDIO_OP_SET_TRANSPORT: {
            uint8_t mode;
            if (len != 2u && len != 3u) {
                return USB_VERR_BAD_ARG;
            }
            mode = data[1];
            if (mode > FLASH_CFG_TRANSPORT_BLE) {
                return USB_VERR_BAD_ARG;
            }
            if (sc->tm != NULL) {
                transport_mgr_set_mode(sc->tm, transport_mgr_from_flash_mode(mode));
            }
            if (sc->cfg_data != NULL) {
                sc->cfg_data->transport_mode = mode;
            }
            if (len == 3u && (data[2] & 1u) != 0u) {
                if (!save_flash(sc)) {
                    return STUDIO_CTRL_ERR;
                }
            }
            return USB_VERR_OK;
        }

        case STUDIO_OP_RECALIBRATE_REST:
            if (len != 1u) {
                return USB_VERR_BAD_ARG;
            }
            if (sc->hooks.on_recalibrate_rest == NULL) {
                return USB_VERR_UNSUPPORTED;
            }
            if (!sc->hooks.on_recalibrate_rest(sc->hooks.ctx)) {
                return USB_VERR_BAD_ARG;
            }
            return USB_VERR_OK;

        case STUDIO_OP_SET_VBAT_CAL: {
            int16_t off;
            if (len != 3u && len != 4u) {
                return USB_VERR_BAD_ARG;
            }
            off = read_i16_le(data + 1u);
            if (off < STUDIO_CTRL_VBAT_CAL_MIN_MV || off > STUDIO_CTRL_VBAT_CAL_MAX_MV) {
                return USB_VERR_BAD_ARG;
            }
            if (sc->cfg_data != NULL) {
                sc->cfg_data->vbat_cal_offset_mv = off;
            }
            if (len == 4u && (data[3] & 1u) != 0u) {
                if (!save_flash(sc)) {
                    return STUDIO_CTRL_ERR;
                }
            }
            return USB_VERR_OK;
        }

        case STUDIO_OP_FACTORY_RESET:
            if (len != 1u) {
                return USB_VERR_BAD_ARG;
            }
            reset_staging(sc);
            if (sc->cfg_data != NULL) {
                flash_cfg_data_init_defaults(sc->cfg_data);
                sc->cfg_data->rgb_mode       = (uint8_t)RGB_MODE_LAYER_COLOR;
                sc->cfg_data->rgb_brightness = 128u;
            }
            if (sc->keys != NULL) {
                if (!key_pipeline_init_default(sc->keys,
                                               sc->rest_adc,
                                               sc->press_delta,
                                               sc->act_pct,
                                               sc->hyst_pct,
                                               sc->ema_shift)) {
                    return STUDIO_CTRL_ERR;
                }
                if (sc->cfg_data != NULL) {
                    memcpy(sc->cfg_data->hall_profile, sc->keys->profile, HALL_PROFILE_SIZE);
                    sc->cfg_data->active_layer = sc->keys->active_layer;
                }
            }
            if (sc->rgb != NULL) {
                rgb_sk6812_set_mode(sc->rgb, RGB_MODE_LAYER_COLOR);
                rgb_sk6812_set_brightness(sc->rgb, 128u);
                rgb_sk6812_set_layer(sc->rgb, 0u);
                rgb_sk6812_set_power(sc->rgb, true);
            }
            if (sc->tm != NULL) {
                transport_mgr_set_mode(sc->tm, TRANSPORT_MODE_AUTO);
            }
            if (sc->hooks.on_layer_changed != NULL) {
                sc->hooks.on_layer_changed(0u, sc->hooks.ctx);
            }
            if (!save_flash(sc)) {
                return STUDIO_CTRL_ERR;
            }
            return USB_VERR_OK;

        case STUDIO_OP_ENTER_IAP:
            if (len != 1u) {
                return USB_VERR_BAD_ARG;
            }
            if (sc->hooks.on_enter_iap == NULL) {
                return USB_VERR_UNSUPPORTED;
            }
            if (!sc->hooks.on_enter_iap(sc->hooks.ctx)) {
                return STUDIO_CTRL_ERR;
            }
            return USB_VERR_OK;

        default:
            return USB_VERR_UNSUPPORTED;
    }
}

static uint8_t handle_profile_chunk(studio_ctrl_t *sc, const uint8_t *data, uint8_t len)
{
    uint8_t profile_id;
    uint16_t total_len;
    uint16_t offset;
    uint8_t chunk_len;
    uint16_t i;

    if (len < 5u || !data) {
        reset_staging(sc);
        return USB_VERR_BAD_ARG;
    }

    profile_id = data[0];
    total_len  = read_u16_le(data + 1u);
    offset     = read_u16_le(data + 3u);
    chunk_len  = (uint8_t)(len - 5u);

    if (total_len != STUDIO_CTRL_STAGING_SIZE) {
        reset_staging(sc);
        return USB_VERR_BAD_ARG;
    }
    if (chunk_len == 0u || ((uint32_t)offset + (uint32_t)chunk_len) > (uint32_t)total_len) {
        reset_staging(sc);
        return USB_VERR_BAD_ARG;
    }

    /*
     * Yeni oturum baslatma veya ayni profil icin offset 0'dan yeniden baslama:
     * (rx_mask[0] & 1u) != 0 iken offset == 0 gelmesi yarida kalmis aktarimin
     * sifirlandigini gosterir; boylece sira disi (out-of-order) gelen offset 0
     * parcasi onceki parcalari silmez.
     */
    if (!sc->staging_active ||
        sc->staging_profile_id != profile_id ||
        sc->staging_total_len != total_len ||
        (offset == 0u && (sc->rx_mask[0] & 1u) != 0u)) {
        reset_staging(sc);
        sc->staging_active     = true;
        sc->staging_profile_id = profile_id;
        sc->staging_total_len  = total_len;
    }

    memcpy(sc->staging + offset, data + 5u, chunk_len);
    for (i = 0u; i < (uint16_t)chunk_len; i++) {
        uint16_t pos = (uint16_t)(offset + i);
        sc->rx_mask[pos >> 3] |= (uint8_t)(1u << (pos & 7u));
    }

    if (!staging_is_complete(sc->rx_mask, sc->staging_total_len)) {
        return USB_VERR_OK;
    }

    /* Tum 772 bayt alindi: CRC-32 ve profil dogrulamasi */
    {
        uint32_t calc_crc = flash_cfg_crc32(sc->staging, HALL_PROFILE_SIZE);
        uint32_t expected_crc = read_u32_le(sc->staging + HALL_PROFILE_SIZE);
        uint8_t target_layer;

        if (calc_crc != expected_crc) {
            reset_staging(sc);
            return USB_VERR_BAD_ARG;
        }
        if (!hall_core_validate_profile(sc->staging)) {
            reset_staging(sc);
            return USB_VERR_BAD_ARG;
        }

        target_layer = (sc->keys != NULL) ? sc->keys->active_layer : 0u;
        if (sc->keys != NULL) {
            if (!key_pipeline_load_profile(sc->keys, sc->staging, target_layer)) {
                reset_staging(sc);
                return USB_VERR_BAD_ARG;
            }
        }
        if (sc->cfg_data != NULL) {
            memcpy(sc->cfg_data->hall_profile, sc->staging, HALL_PROFILE_SIZE);
            if (sc->keys != NULL) {
                sc->cfg_data->active_layer = sc->keys->active_layer;
            }
        }
        reset_staging(sc);

        if (!save_flash(sc)) {
            return STUDIO_CTRL_ERR;
        }
    }

    return USB_VERR_OK;
}

bool studio_ctrl_init(studio_ctrl_t *sc,
                      key_pipeline_t *keys,
                      rgb_sk6812_t *rgb,
                      flash_cfg_t *flash_cfg,
                      flash_cfg_data_t *cfg_data,
                      transport_mgr_t *tm,
                      uint16_t rest_adc,
                      int16_t press_delta,
                      uint8_t act_pct,
                      uint8_t hyst_pct,
                      uint8_t ema_shift,
                      const studio_ctrl_hooks_t *hooks)
{
    if (!sc) {
        return false;
    }

    memset(sc, 0, sizeof(*sc));
    sc->keys        = keys;
    sc->rgb         = rgb;
    sc->flash_cfg   = flash_cfg;
    sc->cfg_data    = cfg_data;
    sc->tm          = tm;
    sc->rest_adc    = rest_adc;
    sc->press_delta = press_delta;
    sc->act_pct     = act_pct;
    sc->hyst_pct    = hyst_pct;
    sc->ema_shift   = ema_shift;

    if (hooks != NULL) {
        sc->hooks = *hooks;
    }

    return true;
}

static bool dedup_lookup(const studio_ctrl_t *sc,
                         uint8_t type,
                         uint16_t tx_id,
                         uint8_t *out_status)
{
    unsigned i;

    for (i = 0u; i < STUDIO_CTRL_DEDUP_SLOTS; i++) {
        if (sc->dedup[i].valid &&
            sc->dedup[i].tx_id == tx_id &&
            sc->dedup[i].type == type) {
            *out_status = sc->dedup[i].status;
            return true;
        }
    }
    return false;
}

static void dedup_store(studio_ctrl_t *sc,
                        uint8_t type,
                        uint16_t tx_id,
                        uint8_t status)
{
    studio_ctrl_dedup_t *slot = &sc->dedup[sc->dedup_next];
    slot->valid  = true;
    slot->tx_id  = tx_id;
    slot->type   = type;
    slot->status = status;
    sc->dedup_next = (uint8_t)((sc->dedup_next + 1u) % STUDIO_CTRL_DEDUP_SLOTS);
}

bool studio_ctrl_handle(studio_ctrl_t *sc,
                        uint8_t type,
                        uint16_t tx_id,
                        const uint8_t *data,
                        uint8_t len,
                        uint8_t *out_status)
{
    uint8_t status;

    if (!sc) {
        if (out_status != NULL) {
            *out_status = USB_VERR_BAD_ARG;
        }
        return false;
    }

    if (tx_id != 0u && dedup_lookup(sc, type, tx_id, &status)) {
        if (out_status != NULL) {
            *out_status = status;
        }
        return (status == USB_VERR_OK);
    }

    if (len > 0u && !data) {
        status = USB_VERR_BAD_ARG;
    } else {
        switch (type) {
            case STUDIO_CTRL_TYPE_LIGHT_PROFILE:
                status = handle_light_profile(sc, data, len);
                break;

            case STUDIO_CTRL_TYPE_ACTIVE_LAYER:
                status = handle_active_layer(sc, data, len);
                break;

            case STUDIO_CTRL_TYPE_STUDIO_OP:
                status = handle_studio_op(sc, data, len);
                break;

            case STUDIO_CTRL_TYPE_PROFILE_CHUNK:
                status = handle_profile_chunk(sc, data, len);
                break;

            default:
                status = USB_VERR_UNSUPPORTED;
                break;
        }
    }

    if (tx_id != 0u) {
        dedup_store(sc, type, tx_id, status);
    }

    if (out_status != NULL) {
        *out_status = status;
    }
    return (status == USB_VERR_OK);
}

bool studio_ctrl_on_usb(uint8_t type,
                        uint16_t tx_id,
                        const uint8_t *data,
                        uint8_t len,
                        uint8_t *out_status,
                        void *ctx)
{
    return studio_ctrl_handle((studio_ctrl_t *)ctx, type, tx_id, data, len, out_status);
}

uint8_t studio_ctrl_on_rf(uint8_t type,
                          uint16_t tx_id,
                          const uint8_t *data,
                          uint8_t len,
                          void *ctx)
{
    uint8_t status = USB_VERR_BAD_ARG;
    (void)studio_ctrl_handle((studio_ctrl_t *)ctx, type, tx_id, data, len, &status);
    switch (status) {
        case USB_VERR_OK:
            return RF_CTRL_STATUS_OK;
        case USB_VERR_BAD_ARG:
            return RF_CTRL_STATUS_BAD_ARG;
        case USB_VERR_UNSUPPORTED:
            return RF_CTRL_STATUS_UNSUPPORTED;
        default:
            return RF_CTRL_STATUS_BUSY;
    }
}
