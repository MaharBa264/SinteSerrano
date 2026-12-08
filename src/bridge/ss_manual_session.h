/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_MANUAL_SESSION_H
#define SS_MANUAL_SESSION_H

#include "ss_bridge.h"
#include "ss_music_live.h"

typedef struct {
    ss_music_live_t live;
    ss_bridge_t *bridge;
    uint64_t audio_ids[SS_MUSIC_LIVE_KEYS];
    uint32_t epoch;
} ss_manual_session_t;

/* Adaptador de host de dueño único. El bridge debe vivir toda la sesión.
 * Acepta ticks de captura y publica al primer frame libre del bridge.
 * Los errores preservan sesión, bridge y salida. Cambiar de epoch exige
 * reconciliar el audio externamente y crear una sesión nueva. */
ss_bridge_result_t ss_manual_session_init(ss_manual_session_t *session, ss_bridge_t *bridge,
    const ss_music_scale_snapshot_t *scale, uint64_t tick);
ss_bridge_result_t ss_manual_session_down(ss_manual_session_t *session, uint8_t key,
    int32_t degree, uint8_t velocity, uint64_t tick, ss_music_live_update_t *out);
ss_bridge_result_t ss_manual_session_up(ss_manual_session_t *session, uint8_t key,
    uint64_t tick, ss_music_live_update_t *out);
ss_bridge_result_t ss_manual_session_scale(ss_manual_session_t *session,
    const ss_music_scale_snapshot_t *scale, uint64_t tick, ss_music_live_update_t *out);
ss_bridge_result_t ss_manual_session_poll(ss_manual_session_t *session,
    uint64_t tick, ss_music_live_update_t *out);

#endif
