#include "rf_pairing.h"
#include <string.h>

static bool addr_is_nonzero(const uint8_t addr[RF_PAIR_ADDR_LEN])
{
    unsigned i;
    if (!addr) {
        return false;
    }
    for (i = 0u; i < RF_PAIR_ADDR_LEN; i++) {
        if (addr[i] != 0u) {
            return true;
        }
    }
    return false;
}

static bool bond_is_structurally_valid(const rf_pair_bond_t *b)
{
    if (!b || !b->valid) {
        return false;
    }
    if (b->dev_id > RF_PAIR_DEV_ID_MAX) {
        return false;
    }
    return addr_is_nonzero(b->peer_addr);
}

void rf_pairing_init(rf_pairing_t *p,
                     rf_pair_role_t role,
                     const uint8_t own_addr[RF_PAIR_ADDR_LEN],
                     const rf_pair_bond_t *saved_bond)
{
    if (!p) {
        return;
    }
    memset(p, 0, sizeof(*p));
    p->role              = role;
    p->state             = PAIR_IDLE;
    p->bond.dev_id       = RF_PAIR_DEV_ID_INVALID;
    p->bond.channel_map  = RF_PAIR_DEFAULT_CH_MAP;
    p->window_timeout_ms = RF_PAIR_DEFAULT_TIMEOUT_MS;

    if (own_addr) {
        memcpy(p->bond.own_addr, own_addr, RF_PAIR_ADDR_LEN);
    }

    if (bond_is_structurally_valid(saved_bond)) {
        p->bond.valid        = true;
        memcpy(p->bond.peer_addr, saved_bond->peer_addr, RF_PAIR_ADDR_LEN);
        if (!own_addr) {
            memcpy(p->bond.own_addr, saved_bond->own_addr, RF_PAIR_ADDR_LEN);
        }
        p->bond.dev_id       = saved_bond->dev_id;
        p->bond.channel_map  = (saved_bond->channel_map != 0u)
                                   ? saved_bond->channel_map
                                   : RF_PAIR_DEFAULT_CH_MAP;
        p->bond.paired_epoch = saved_bond->paired_epoch;
    }
}

bool rf_pairing_start(rf_pairing_t *p, uint32_t now_ms, uint32_t timeout_ms)
{
    if (!p) {
        return false;
    }

    p->window_start_ms   = now_ms;
    p->window_timeout_ms = (timeout_ms > 0u) ? timeout_ms : RF_PAIR_DEFAULT_TIMEOUT_MS;
    p->last_event_ms     = now_ms;
    p->state             = (p->role == RF_PAIR_ROLE_HOST) ? PAIR_SCANNING : PAIR_ADVERTISING;
    return true;
}

void rf_pairing_stop(rf_pairing_t *p)
{
    if (!p) {
        return;
    }
    if (p->state == PAIR_SCANNING || p->state == PAIR_ADVERTISING) {
        p->state = p->bond.valid ? PAIR_LOST : PAIR_IDLE;
    }
}

bool rf_pairing_on_bound_event(rf_pairing_t *p,
                               bool success,
                               uint8_t dev_id,
                               const uint8_t peer_addr[RF_PAIR_ADDR_LEN],
                               uint32_t channel_map,
                               uint32_t now_ms)
{
    rf_pair_state_t prev;

    if (!p) {
        return false;
    }

    prev = p->state;
    p->last_event_ms = now_ms;

    if (success) {
        bool peer_changed;

        if (dev_id > RF_PAIR_DEV_ID_MAX || !addr_is_nonzero(peer_addr)) {
            return false;
        }

        if (rf_pairing_is_active_window(p)) {
            if (rf_pairing_step(p, now_ms)) {
                return false;
            }
        } else if (!p->bond.valid || dev_id != p->bond.dev_id ||
                   memcmp(peer_addr, p->bond.peer_addr, RF_PAIR_ADDR_LEN) != 0) {
            return false;
        }

        peer_changed = (!p->bond.valid) ||
                       (p->bond.dev_id != dev_id) ||
                       (memcmp(p->bond.peer_addr, peer_addr, RF_PAIR_ADDR_LEN) != 0) ||
                       (channel_map != 0u && p->bond.channel_map != channel_map);

        p->bond.valid  = true;
        p->bond.dev_id = dev_id;
        memcpy(p->bond.peer_addr, peer_addr, RF_PAIR_ADDR_LEN);
        if (channel_map != 0u) {
            p->bond.channel_map = channel_map;
        } else if (p->bond.channel_map == 0u) {
            p->bond.channel_map = RF_PAIR_DEFAULT_CH_MAP;
        }

        if (peer_changed || prev == PAIR_SCANNING || prev == PAIR_ADVERTISING) {
            p->bond.paired_epoch++;
            p->bond_dirty = true;
        }

        p->state = PAIR_BOUND;
        p->pair_success_count++;
        return (prev != PAIR_BOUND) || peer_changed;
    }

    /* Kopma / basarisiz bag olayi */
    if (p->state == PAIR_BOUND) {
        p->state = PAIR_LOST;
        p->lost_count++;
        return true;
    }

    if (p->state == PAIR_IDLE && p->bond.valid) {
        p->state = PAIR_LOST;
        p->lost_count++;
        return true;
    }

    return false;
}

bool rf_pairing_step(rf_pairing_t *p, uint32_t now_ms)
{
    if (!p) {
        return false;
    }

    if (p->state == PAIR_SCANNING || p->state == PAIR_ADVERTISING) {
        if ((uint32_t)(now_ms - p->window_start_ms) >= p->window_timeout_ms) {
            p->pair_timeout_count++;
            p->state = p->bond.valid ? PAIR_LOST : PAIR_IDLE;
            return true;
        }
    }

    return false;
}

void rf_pairing_clear_bond(rf_pairing_t *p)
{
    uint8_t own_copy[RF_PAIR_ADDR_LEN];

    if (!p) {
        return;
    }

    memcpy(own_copy, p->bond.own_addr, RF_PAIR_ADDR_LEN);
    memset(&p->bond, 0, sizeof(p->bond));
    memcpy(p->bond.own_addr, own_copy, RF_PAIR_ADDR_LEN);
    p->bond.valid       = false;
    p->bond.dev_id      = RF_PAIR_DEV_ID_INVALID;
    p->bond.channel_map = RF_PAIR_DEFAULT_CH_MAP;
    p->state            = PAIR_IDLE;
    p->bond_dirty       = true;
}

bool rf_pairing_has_bond(const rf_pairing_t *p)
{
    return p ? bond_is_structurally_valid(&p->bond) : false;
}

bool rf_pairing_is_active_window(const rf_pairing_t *p)
{
    if (!p) {
        return false;
    }
    return (p->state == PAIR_SCANNING) || (p->state == PAIR_ADVERTISING);
}

bool rf_pairing_consume_bond_dirty(rf_pairing_t *p)
{
    bool dirty;
    if (!p) {
        return false;
    }
    dirty = p->bond_dirty;
    p->bond_dirty = false;
    return dirty;
}
