/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_manual_session.h"

static ss_bridge_result_t from_music(ss_music_result_t result)
{
    switch (result) {
    case SS_MUSIC_OK: return SS_BRIDGE_OK;
    case SS_MUSIC_RANGE: return SS_BRIDGE_RANGE;
    case SS_MUSIC_OVERFLOW: return SS_BRIDGE_OVERFLOW;
    default: return SS_BRIDGE_INVALID;
    }
}

ss_bridge_result_t ss_manual_session_init(ss_manual_session_t *session, ss_bridge_t *bridge,
    const ss_music_scale_snapshot_t *scale, uint64_t tick)
{
    if (!session || !bridge) return SS_BRIDGE_INVALID;
    uint64_t frame;
    ss_bridge_result_t status = ss_bridge_frame(bridge, tick, &frame);
    if (status != SS_BRIDGE_OK) return status;
    if (frame < bridge->next_frame) return SS_BRIDGE_LATE;
    if (bridge->manual_lead) return SS_BRIDGE_BUSY;

    ss_manual_session_t candidate = {.bridge = bridge, .epoch = bridge->epoch};
    ss_music_result_t music = ss_music_live_init(&candidate.live, scale, tick);
    if (music != SS_MUSIC_OK) return from_music(music);
    *session = candidate;
    return SS_BRIDGE_OK;
}

static bool valid(const ss_manual_session_t *session, const ss_music_live_update_t *out)
{
    return session && out && session->live.initialized && session->bridge &&
           session->bridge->epoch == session->epoch && session->epoch != 0;
}

static ss_bridge_result_t accept(ss_manual_session_t *session,
    const ss_music_live_t *candidate, ss_music_result_t music,
    const ss_music_live_update_t *update, ss_music_live_update_t *out)
{
    if (music != SS_MUSIC_OK) return from_music(music);
    const ss_music_live_action_t *action = &update->action;
    ss_bridge_result_t result;
    switch (action->kind) {
    case SS_MUSIC_LIVE_ACTION_ON: {
        /* Un cierre y un ataque en el mismo comando conservan la toma del
         * lead: entre los dos no hubo un frame disponible para otro ataque. */
        uint64_t audio_id;
        result = ss_bridge_manual_on(session->bridge, action->pitch_midi,
                                     action->velocity, &audio_id);
        if (result != SS_BRIDGE_OK) return result;
        session->audio_ids[action->key_id] = audio_id;
        break;
    }
    case SS_MUSIC_LIVE_ACTION_OFF:
        /* El cierre automático sólo ocurre cuando ya no hay teclas sostenidas. */
        result = ss_bridge_manual_off(session->bridge, session->epoch,
                                      session->audio_ids[action->key_id]);
        if (result != SS_BRIDGE_OK) return result;
        session->audio_ids[action->key_id] = 0;
        break;
    case SS_MUSIC_LIVE_ACTION_NONE:
        if (update->finish != SS_MUSIC_LIVE_FINISH_NONE) {
            result = ss_bridge_manual_finish(session->bridge);
            if (result != SS_BRIDGE_OK) return result;
        }
        break;
    default:
        return SS_BRIDGE_INVALID;
    }
    session->live = *candidate;
    *out = *update;
    return SS_BRIDGE_OK;
}

ss_bridge_result_t ss_manual_session_down(ss_manual_session_t *session, uint8_t key,
    int32_t degree, uint8_t velocity, uint64_t tick, ss_music_live_update_t *out)
{
    if (!valid(session, out)) return SS_BRIDGE_INVALID;
    ss_music_live_t candidate = session->live;
    ss_music_live_update_t update;
    ss_music_result_t result = ss_music_live_key_down(&candidate, key, degree, velocity, tick, &update);
    return accept(session, &candidate, result, &update, out);
}

ss_bridge_result_t ss_manual_session_up(ss_manual_session_t *session, uint8_t key,
    uint64_t tick, ss_music_live_update_t *out)
{
    if (!valid(session, out)) return SS_BRIDGE_INVALID;
    ss_music_live_t candidate = session->live;
    ss_music_live_update_t update;
    ss_music_result_t result = ss_music_live_key_up(&candidate, key, tick, &update);
    return accept(session, &candidate, result, &update, out);
}

ss_bridge_result_t ss_manual_session_scale(ss_manual_session_t *session,
    const ss_music_scale_snapshot_t *scale, uint64_t tick, ss_music_live_update_t *out)
{
    if (!valid(session, out)) return SS_BRIDGE_INVALID;
    ss_music_live_t candidate = session->live;
    ss_music_live_update_t update;
    ss_music_result_t result = ss_music_live_set_scale(&candidate, scale, tick, &update);
    return accept(session, &candidate, result, &update, out);
}

ss_bridge_result_t ss_manual_session_poll(ss_manual_session_t *session,
    uint64_t tick, ss_music_live_update_t *out)
{
    if (!valid(session, out)) return SS_BRIDGE_INVALID;
    ss_music_live_t candidate = session->live;
    ss_music_live_update_t update;
    ss_music_result_t result = ss_music_live_poll(&candidate, tick, &update);
    return accept(session, &candidate, result, &update, out);
}
