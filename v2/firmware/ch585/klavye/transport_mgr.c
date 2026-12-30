#include "transport_mgr.h"
#include <string.h>

static bool is_radio_carrier(transport_active_t carrier)
{
    return (carrier == TRANSPORT_ACTIVE_RF24G) || (carrier == TRANSPORT_ACTIVE_BLE);
}

static transport_radio_mode_t radio_mode_for_carrier(transport_active_t carrier)
{
    if (carrier == TRANSPORT_ACTIVE_BLE) {
        return TRANSPORT_RADIO_MODE_BLE;
    }
    return TRANSPORT_RADIO_MODE_RF_FAST;
}

static transport_active_t resolve_target_carrier(const transport_mgr_t *tm, bool batt_critical)
{
    transport_active_t wireless = (tm->wireless_pref == TRANSPORT_WIRELESS_BLE)
                                      ? TRANSPORT_ACTIVE_BLE
                                      : TRANSPORT_ACTIVE_RF24G;
    if (wireless == TRANSPORT_ACTIVE_RF24G &&
        tm->hal.rf24g_start == NULL && tm->hal.ble_start != NULL) {
        wireless = TRANSPORT_ACTIVE_BLE;
    } else if (wireless == TRANSPORT_ACTIVE_BLE &&
               tm->hal.ble_start == NULL && tm->hal.rf24g_start != NULL) {
        wireless = TRANSPORT_ACTIVE_RF24G;
    }
    transport_active_t target = TRANSPORT_ACTIVE_NONE;

    switch (tm->mode) {
        case TRANSPORT_MODE_AUTO:
            target = tm->vbus_stable ? TRANSPORT_ACTIVE_USB : wireless;
            break;

        case TRANSPORT_MODE_USB:
            target = tm->vbus_stable ? TRANSPORT_ACTIVE_USB : TRANSPORT_ACTIVE_NONE;
            break;

        case TRANSPORT_MODE_RF24G:
            target = TRANSPORT_ACTIVE_RF24G;
            break;

        case TRANSPORT_MODE_BLE:
            target = TRANSPORT_ACTIVE_BLE;
            break;

        default:
            target = tm->vbus_stable ? TRANSPORT_ACTIVE_USB : wireless;
            break;
    }

    /* Kritik pil uyarisinda ve VBUS yokken radyoyu guvenle kapat (hucre korumasi) */
    if (batt_critical && !tm->vbus_stable && is_radio_carrier(target)) {
        target = TRANSPORT_ACTIVE_NONE;
    }

    return target;
}

static void stop_carrier(const transport_mgr_t *tm, transport_active_t carrier)
{
    switch (carrier) {
        case TRANSPORT_ACTIVE_USB:
            if (tm->hal.usb_stop != NULL) {
                tm->hal.usb_stop(tm->hal.ctx);
            }
            break;

        case TRANSPORT_ACTIVE_RF24G:
            if (tm->hal.rf24g_stop != NULL) {
                tm->hal.rf24g_stop(tm->hal.ctx);
            }
            break;

        case TRANSPORT_ACTIVE_BLE:
            if (tm->hal.ble_stop != NULL) {
                tm->hal.ble_stop(tm->hal.ctx);
            }
            break;

        case TRANSPORT_ACTIVE_NONE:
        default:
            break;
    }
}

static bool start_carrier(const transport_mgr_t *tm, transport_active_t carrier)
{
    switch (carrier) {
        case TRANSPORT_ACTIVE_USB:
            if (tm->hal.usb_start != NULL) {
                return tm->hal.usb_start(tm->hal.ctx);
            }
            return true;

        case TRANSPORT_ACTIVE_RF24G:
            if (tm->hal.rf24g_start != NULL) {
                return tm->hal.rf24g_start(tm->hal.ctx);
            }
            return true;

        case TRANSPORT_ACTIVE_BLE:
            if (tm->hal.ble_start != NULL) {
                return tm->hal.ble_start(tm->hal.ctx);
            }
            return true;

        case TRANSPORT_ACTIVE_NONE:
        default:
            return true;
    }
}

void transport_mgr_default_config(transport_mgr_config_t *cfg)
{
    if (cfg == NULL) {
        return;
    }
    cfg->initial_mode          = TRANSPORT_MODE_AUTO;
    cfg->initial_wireless_pref = TRANSPORT_WIRELESS_RF24G;
    cfg->vbus_debounce_ms      = TRANSPORT_DEFAULT_VBUS_DEBOUNCE_MS;
    cfg->switch_guard_ms       = TRANSPORT_DEFAULT_SWITCH_GUARD_MS;
}

bool transport_mgr_init(transport_mgr_t *tm,
                        const transport_mgr_config_t *cfg,
                        const transport_mgr_hal_t *hal,
                        uint32_t now_ms)
{
    if (tm == NULL) {
        return false;
    }

    memset(tm, 0, sizeof(*tm));

    if (cfg != NULL) {
        tm->cfg = *cfg;
    } else {
        transport_mgr_default_config(&tm->cfg);
    }

    if (hal != NULL) {
        tm->hal = *hal;
    }

    tm->mode             = tm->cfg.initial_mode;
    tm->wireless_pref    = tm->cfg.initial_wireless_pref;
    if (tm->mode == TRANSPORT_MODE_RF24G) {
        tm->wireless_pref = TRANSPORT_WIRELESS_RF24G;
    } else if (tm->mode == TRANSPORT_MODE_BLE) {
        tm->wireless_pref = TRANSPORT_WIRELESS_BLE;
    }

    tm->active           = TRANSPORT_ACTIVE_NONE;
    tm->vbus_primed      = false;
    tm->vbus_raw_prev    = false;
    tm->vbus_stable      = false;
    tm->vbus_change_ms   = now_ms;
    tm->radio_mode_valid = false;
    tm->radio_mode       = TRANSPORT_RADIO_MODE_BLE;
    tm->guard_active     = false;
    tm->wait_all_released = false;
    tm->switch_time_ms   = now_ms;
    tm->last_battery_pct = TRANSPORT_BATTERY_UNKNOWN;
    tm->initialized      = true;
    return true;
}

void transport_mgr_set_mode(transport_mgr_t *tm, transport_mode_t mode)
{
    if (tm == NULL || !tm->initialized) {
        return;
    }
    tm->mode = mode;
    if (mode == TRANSPORT_MODE_RF24G) {
        tm->wireless_pref = TRANSPORT_WIRELESS_RF24G;
    } else if (mode == TRANSPORT_MODE_BLE) {
        tm->wireless_pref = TRANSPORT_WIRELESS_BLE;
    }
    tm->start_retry_pending = false;
}

void transport_mgr_set_wireless_pref(transport_mgr_t *tm, transport_wireless_pref_t pref)
{
    if (tm == NULL || !tm->initialized) {
        return;
    }
    tm->wireless_pref       = pref;
    tm->start_retry_pending = false;
}

transport_mode_t transport_mgr_get_mode(const transport_mgr_t *tm)
{
    if (tm == NULL || !tm->initialized) {
        return TRANSPORT_MODE_AUTO;
    }
    return tm->mode;
}

transport_wireless_pref_t transport_mgr_get_wireless_pref(const transport_mgr_t *tm)
{
    if (tm == NULL || !tm->initialized) {
        return TRANSPORT_WIRELESS_RF24G;
    }
    return tm->wireless_pref;
}

transport_active_t transport_mgr_get_active(const transport_mgr_t *tm)
{
    if (tm == NULL || !tm->initialized) {
        return TRANSPORT_ACTIVE_NONE;
    }
    return tm->active;
}

bool transport_mgr_reports_allowed(const transport_mgr_t *tm)
{
    if (tm == NULL || !tm->initialized) {
        return false;
    }
    if (tm->active == TRANSPORT_ACTIVE_NONE) {
        return false;
    }
    if (tm->guard_active || tm->wait_all_released) {
        return false;
    }
    return true;
}

void transport_mgr_notify_carrier_stopped(transport_mgr_t *tm)
{
    if (tm == NULL || !tm->initialized) {
        return;
    }
    tm->active              = TRANSPORT_ACTIVE_NONE;
    tm->guard_active        = false;
    tm->wait_all_released   = false;
    tm->start_retry_pending = false;
}

transport_step_result_t transport_mgr_step(transport_mgr_t *tm,
                                           const transport_inputs_t *in)
{
    transport_step_result_t res;
    transport_active_t target;

    memset(&res, 0, sizeof(res));

    if (tm == NULL || !tm->initialized || in == NULL) {
        res.suppress_reports = true;
        return res;
    }

    /* 1. VBUS kararlik filtresi (ilk ornekte acilis durumunu dogrudan kilitle) */
    if (!tm->vbus_primed) {
        tm->vbus_primed    = true;
        tm->vbus_raw_prev  = in->vbus_present;
        tm->vbus_stable    = in->vbus_present;
        tm->vbus_change_ms = in->now_ms;
    } else if (in->vbus_present != tm->vbus_raw_prev) {
        tm->vbus_raw_prev  = in->vbus_present;
        tm->vbus_change_ms = in->now_ms;
        if (tm->cfg.vbus_debounce_ms == 0u) {
            tm->vbus_stable = in->vbus_present;
        }
    } else if (tm->vbus_stable != in->vbus_present &&
               (uint32_t)(in->now_ms - tm->vbus_change_ms) >= tm->cfg.vbus_debounce_ms) {
        tm->vbus_stable = in->vbus_present;
    }

    /* 2. Hedef tasiyici karari */
    target = resolve_target_carrier(tm, in->batt_critical);
    res.prev_active = tm->active;

    /* 3. Guvenli mod gecisi */
    if (target != tm->active) {
        if (tm->active == TRANSPORT_ACTIVE_NONE &&
            tm->start_retry_pending &&
            tm->last_failed_target == target &&
            (uint32_t)(in->now_ms - tm->start_retry_ms) < TRANSPORT_DEFAULT_START_RETRY_MS) {
            /* Baslatma basarisizligi sonrasi bekleme (backoff): start_carrier cagirma */
            res.switched         = false;
            res.suppress_reports = true;
        } else {
            transport_active_t prev = tm->active;
            bool start_ok;

            /* Adim 1: Eski tasiyiciya bos (tum tuslar serbest) raporu sinyalle ve durdur */
            if (prev != TRANSPORT_ACTIVE_NONE) {
                if (tm->hal.flush_release != NULL) {
                    tm->hal.flush_release(prev, tm->hal.ctx);
                }
                tm->flush_count++;
                res.flush_release_prev = true;
                stop_carrier(tm, prev);
            }

            /* Adim 2: Radyo gecis sirasi: once RFRole_Stop(), sonra RFRole_SwitchMode() */
            if (is_radio_carrier(prev)) {
                if (tm->hal.radio_stop != NULL) {
                    (void)tm->hal.radio_stop(tm->hal.ctx);
                }
            }

            if (is_radio_carrier(target)) {
                transport_radio_mode_t want_radio = radio_mode_for_carrier(target);

                /* Baska bir radyo kipinden gelmiyorsak ve radyo daha once farkli kipte
                 * birakildiysa guvenlik icin once RFRole_Stop() uygula */
                if (!is_radio_carrier(prev) &&
                    tm->radio_mode_valid &&
                    tm->radio_mode != want_radio &&
                    tm->hal.radio_stop != NULL) {
                    (void)tm->hal.radio_stop(tm->hal.ctx);
                }

                if (tm->hal.radio_switch_mode != NULL) {
                    (void)tm->hal.radio_switch_mode(want_radio, tm->hal.ctx);
                }
                tm->radio_mode       = want_radio;
                tm->radio_mode_valid = true;
            }

            /* Adim 3: Yeni tasiyiciyi baslat */
            start_ok = start_carrier(tm, target);
            if (start_ok) {
                tm->active              = target;
                tm->start_retry_pending = false;
                tm->switch_count++;
                res.switched = true;

                /* Adim 4: Ghost-key / takili tus korumasi.
                 * Soguk acilista (prev==NONE) ve hic tus basili degilse gecikme eklenmez;
                 * tasiyicilar arasi her geciste veya tus basiliyken koruma acilir. */
                tm->switch_time_ms = in->now_ms;
                if (target != TRANSPORT_ACTIVE_NONE) {
                    tm->guard_active      = (prev != TRANSPORT_ACTIVE_NONE && tm->cfg.switch_guard_ms > 0u);
                    tm->wait_all_released = (in->keys_held_mask != 0u);
                } else {
                    tm->guard_active      = false;
                    tm->wait_all_released = false;
                }
            } else {
                tm->active              = TRANSPORT_ACTIVE_NONE;
                tm->start_retry_pending = true;
                tm->last_failed_target  = target;
                tm->start_retry_ms      = in->now_ms;
                tm->guard_active        = false;
                tm->wait_all_released   = false;
                res.switched            = (prev != TRANSPORT_ACTIVE_NONE);
            }
        }
    }

    /* 4. Koruma penceresi ve serbest kalma guncellemesi */
    if (tm->guard_active) {
        if ((uint32_t)(in->now_ms - tm->switch_time_ms) >= tm->cfg.switch_guard_ms) {
            tm->guard_active = false;
        }
    }
    if (tm->wait_all_released && in->keys_held_mask == 0u) {
        tm->wait_all_released = false;
    }

    /* 5. Pil yuzdesi degisim bildirimi */
    if (in->battery_pct <= 100u && in->battery_pct != tm->last_battery_pct) {
        tm->last_battery_pct = in->battery_pct;
        res.battery_changed  = true;
    } else if (res.switched && is_radio_carrier(tm->active) &&
               in->battery_pct <= 100u) {
        /* Yeni kablosuz oturum acildiginda mevcut pil degerini ilk kez ilet */
        tm->last_battery_pct = in->battery_pct;
        res.battery_changed  = true;
    }

    res.active           = tm->active;
    res.suppress_reports = !transport_mgr_reports_allowed(tm);
    return res;
}

transport_mode_t transport_mgr_from_flash_mode(uint8_t flash_mode)
{
    switch (flash_mode) {
        case 1u:  /* FLASH_CFG_TRANSPORT_RF24 */
            return TRANSPORT_MODE_RF24G;
        case 2u:  /* FLASH_CFG_TRANSPORT_BLE */
            return TRANSPORT_MODE_BLE;
        case 0u:  /* FLASH_CFG_TRANSPORT_AUTO */
        default:
            return TRANSPORT_MODE_AUTO;
    }
}

uint8_t transport_mgr_to_flash_mode(transport_mode_t mode)
{
    switch (mode) {
        case TRANSPORT_MODE_RF24G:
            return 1u; /* FLASH_CFG_TRANSPORT_RF24 */
        case TRANSPORT_MODE_BLE:
            return 2u; /* FLASH_CFG_TRANSPORT_BLE */
        case TRANSPORT_MODE_AUTO:
        case TRANSPORT_MODE_USB:
        default:
            return 0u; /* FLASH_CFG_TRANSPORT_AUTO */
    }
}
