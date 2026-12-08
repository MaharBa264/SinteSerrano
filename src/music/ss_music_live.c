/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_live.h"

static ss_music_result_t ready(const ss_music_live_t *live)
{
    uint32_t held = 0u;
    if (!live || !live->initialized || live->held_count > SS_MUSIC_LIVE_KEYS ||
        live->capture_count > SS_MUSIC_MOTIF_MAX_NOTES) return SS_MUSIC_INVALID;
    if (live->phrase_open && (live->phrase_start_tick > live->last_tick ||
        live->current_motif_id == 0u || (live->held_count == 0u &&
        live->silence_since_tick > live->last_tick))) return SS_MUSIC_INVALID;
    for (uint32_t i = 0u; i < SS_MUSIC_LIVE_KEYS; ++i) {
        const ss_music_live_key_t *key = &live->keys[i];
        if (!key->held) continue;
        ++held;
        if (!live->phrase_open || key->capture_id == 0u || key->down_tick > live->last_tick ||
            (key->capture_index != SS_MUSIC_LIVE_UNRECORDED &&
             key->capture_index >= live->capture_count)) return SS_MUSIC_INVALID;
    }
    return held == live->held_count ? SS_MUSIC_OK : SS_MUSIC_INVALID;
}

static void close_phrase(ss_music_live_t *live, uint64_t closed_tick,
                         ss_music_live_update_t *update)
{
    uint64_t duration = closed_tick - live->phrase_start_tick;
    if (live->truncated || duration > SS_MUSIC_MOTIF_MAX_TICKS) {
        update->finish = SS_MUSIC_LIVE_TRUNCATED;
    } else if (live->invalid_capture) {
        update->finish = SS_MUSIC_LIVE_INVALID;
    } else if (live->capture_count < 3u) {
        update->finish = SS_MUSIC_LIVE_SHORT;
    } else {
        ss_music_motif_t motif;
        ss_music_result_t status = ss_music_motif_capture(&motif,
            live->current_motif_id, &live->phrase_scale, live->capture,
            live->capture_count, (uint32_t)duration);
        if (status == SS_MUSIC_OK) {
            live->motif = motif;
            live->has_motif = true;
            update->finish = SS_MUSIC_LIVE_CAPTURED;
            update->closed_motif_id = motif.motif_id;
        } else {
            update->finish = SS_MUSIC_LIVE_INVALID;
        }
    }
    live->phrase_open = false;
    live->capture_count = 0u;
    live->current_motif_id = 0u;
    live->truncated = false;
    live->invalid_capture = false;
    if (live->has_pending_scale) {
        live->current_scale = live->pending_scale;
        live->has_pending_scale = false;
    }
}

/* Sólo cambia la copia privada del comando hasta el commit final. */
static ss_music_result_t advance(ss_music_live_t *live, uint64_t tick,
                                 ss_music_live_update_t *update)
{
    if (tick < live->last_tick) return SS_MUSIC_RANGE;
    if (live->phrase_open) {
        if (live->held_count == 0u &&
            tick - live->silence_since_tick >= SS_MUSIC_LIVE_CLOSE_TICKS) {
            /* La resta prueba que la suma queda <=tick, incluso en UINT64_MAX. */
            uint64_t deadline = live->silence_since_tick + SS_MUSIC_LIVE_CLOSE_TICKS;
            close_phrase(live, deadline, update);
        } else if (tick - live->phrase_start_tick > SS_MUSIC_MOTIF_MAX_TICKS) {
            live->truncated = true;
        }
    }
    live->last_tick = tick;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_live_init(ss_music_live_t *live,
    const ss_music_scale_snapshot_t *scale, uint64_t initial_tick)
{
    ss_music_live_t value = {0};
    ss_music_result_t status;
    if (!live || !scale) return SS_MUSIC_INVALID;
    status = ss_music_scale_init(&value.current_scale, scale->scale_id,
                                 scale->root_midi, scale->revision);
    if (status != SS_MUSIC_OK) return status;
    value.last_tick = initial_tick;
    value.initialized = true;
    *live = value;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_live_key_down(ss_music_live_t *live, uint8_t key_id,
    int32_t degree, uint8_t velocity, uint64_t tick, ss_music_live_update_t *out)
{
    ss_music_live_t value;
    ss_music_live_update_t update = {0};
    ss_music_result_t status;
    uint8_t pitch;
    if (!out || ready(live) != SS_MUSIC_OK) return SS_MUSIC_INVALID;
    if (key_id >= SS_MUSIC_LIVE_KEYS) return SS_MUSIC_RANGE;
    value = *live;
    status = advance(&value, tick, &update);
    if (status != SS_MUSIC_OK) return status;
    if (!value.keys[key_id].held) {
        if (velocity == 0u || velocity > 127u) return SS_MUSIC_RANGE;
        status = ss_music_scale_map_white(value.phrase_open ? &value.phrase_scale :
                                          &value.current_scale, degree, &pitch);
        if (status != SS_MUSIC_OK) return status;
        if (value.last_capture_id == UINT64_MAX) return SS_MUSIC_OVERFLOW;
        ++value.last_capture_id;
        if (!value.phrase_open) {
            value.phrase_open = true;
            value.phrase_scale = value.current_scale;
            value.phrase_start_tick = tick;
            value.current_motif_id = value.last_capture_id;
            value.capture_count = 0u;
            value.truncated = false;
            value.invalid_capture = false;
        }
        ss_music_live_key_t key = {
            .capture_id = value.last_capture_id, .down_tick = tick,
            .pitch_midi = pitch, .velocity = velocity,
            .capture_index = SS_MUSIC_LIVE_UNRECORDED, .held = true
        };
        uint64_t offset = tick - value.phrase_start_tick;
        if (value.capture_count < SS_MUSIC_MOTIF_MAX_NOTES &&
            offset <= SS_MUSIC_MOTIF_MAX_TICKS) {
            key.capture_index = (uint8_t)value.capture_count;
            value.capture[value.capture_count++] = (ss_music_phrase_note_t){
                .input_id = key.capture_id, .offset_ticks = (uint32_t)offset,
                .pitch_midi = pitch, .velocity = velocity
            };
        } else {
            value.truncated = true;
        }
        value.keys[key_id] = key;
        ++value.held_count;
        update.action = (ss_music_live_action_t){
            .kind = SS_MUSIC_LIVE_ACTION_ON, .capture_id = key.capture_id,
            .tick = tick, .key_id = key_id, .pitch_midi = pitch, .velocity = velocity
        };
    }
    *live = value;
    *out = update;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_live_key_up(ss_music_live_t *live, uint8_t key_id,
    uint64_t tick, ss_music_live_update_t *out)
{
    ss_music_live_t value;
    ss_music_live_update_t update = {0};
    ss_music_result_t status;
    if (!out || ready(live) != SS_MUSIC_OK) return SS_MUSIC_INVALID;
    if (key_id >= SS_MUSIC_LIVE_KEYS) return SS_MUSIC_RANGE;
    value = *live;
    status = advance(&value, tick, &update);
    if (status != SS_MUSIC_OK) return status;
    if (value.keys[key_id].held) {
        const ss_music_live_key_t key = value.keys[key_id];
        uint64_t gate = tick - key.down_tick;
        if (gate == 0u) value.invalid_capture = true;
        if (key.capture_index != SS_MUSIC_LIVE_UNRECORDED) {
            if (gate <= SS_MUSIC_MOTIF_MAX_TICKS) {
                value.capture[key.capture_index].gate_ticks = (uint32_t)gate;
            } else {
                value.truncated = true;
            }
        }
        update.action = (ss_music_live_action_t){
            .kind = SS_MUSIC_LIVE_ACTION_OFF, .capture_id = key.capture_id,
            .tick = tick, .key_id = key_id, .pitch_midi = key.pitch_midi, .velocity = 0u
        };
        value.keys[key_id] = (ss_music_live_key_t){0};
        --value.held_count;
        if (value.held_count == 0u) value.silence_since_tick = tick;
    }
    *live = value;
    *out = update;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_live_set_scale(ss_music_live_t *live,
    const ss_music_scale_snapshot_t *scale, uint64_t tick, ss_music_live_update_t *out)
{
    ss_music_live_t value;
    ss_music_live_update_t update = {0};
    ss_music_scale_snapshot_t checked;
    ss_music_result_t status;
    if (!out || !scale || ready(live) != SS_MUSIC_OK) return SS_MUSIC_INVALID;
    status = ss_music_scale_init(&checked, scale->scale_id, scale->root_midi, scale->revision);
    if (status != SS_MUSIC_OK) return status;
    value = *live;
    status = advance(&value, tick, &update);
    if (status != SS_MUSIC_OK) return status;
    if (value.phrase_open) {
        value.pending_scale = checked;
        value.has_pending_scale = true;
    } else {
        value.current_scale = checked;
        value.has_pending_scale = false;
    }
    *live = value;
    *out = update;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_live_poll(ss_music_live_t *live, uint64_t tick,
    ss_music_live_update_t *out)
{
    ss_music_live_t value;
    ss_music_live_update_t update = {0};
    ss_music_result_t status;
    if (!out || ready(live) != SS_MUSIC_OK) return SS_MUSIC_INVALID;
    value = *live;
    status = advance(&value, tick, &update);
    if (status != SS_MUSIC_OK) return status;
    *live = value;
    *out = update;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_live_response(const ss_music_live_t *live, uint32_t seed,
    ss_music_response_t *out)
{
    if (!out || ready(live) != SS_MUSIC_OK) return SS_MUSIC_INVALID;
    if (live->phrase_open || !live->has_motif) return SS_MUSIC_RANGE;
    return ss_music_phrase_respond(out, &live->motif, seed);
}
