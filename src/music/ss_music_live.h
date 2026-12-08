/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_MUSIC_LIVE_H
#define SS_MUSIC_LIVE_H

#include "ss_music_phrase.h"
#include <stdbool.h>

#define SS_MUSIC_LIVE_KEYS 32u
#define SS_MUSIC_LIVE_CLOSE_TICKS 192u
#define SS_MUSIC_LIVE_UNRECORDED 255u

typedef enum {
    SS_MUSIC_LIVE_ACTION_NONE = 0,
    SS_MUSIC_LIVE_ACTION_ON,
    SS_MUSIC_LIVE_ACTION_OFF
} ss_music_live_action_kind_t;

typedef enum {
    SS_MUSIC_LIVE_FINISH_NONE = 0,
    SS_MUSIC_LIVE_CAPTURED,
    SS_MUSIC_LIVE_SHORT,
    SS_MUSIC_LIVE_TRUNCATED,
    SS_MUSIC_LIVE_INVALID
} ss_music_live_finish_t;

typedef struct {
    ss_music_live_action_kind_t kind;
    uint64_t capture_id; /* ID local de captura, nunca ID de audio. */
    uint64_t tick;       /* Tick original; bridge decide frame admisible. */
    uint8_t key_id;
    uint8_t pitch_midi;
    uint8_t velocity;    /* OFF=0. */
} ss_music_live_action_t;

typedef struct {
    ss_music_live_action_t action;
    ss_music_live_finish_t finish;
    uint64_t closed_motif_id; /* Sólo nuevo tema aceptado; cero al descartar. */
} ss_music_live_update_t;

typedef struct {
    uint64_t capture_id;
    uint64_t down_tick;
    uint8_t pitch_midi;
    uint8_t velocity;
    uint8_t capture_index;
    bool held;
} ss_music_live_key_t;

/* Estado visible de prototipo, un dueño; no serializar ni leer concurrente. */
typedef struct {
    ss_music_scale_snapshot_t current_scale;
    ss_music_scale_snapshot_t phrase_scale;
    ss_music_scale_snapshot_t pending_scale;
    ss_music_live_key_t keys[SS_MUSIC_LIVE_KEYS];
    ss_music_phrase_note_t capture[SS_MUSIC_MOTIF_MAX_NOTES];
    ss_music_motif_t motif;
    uint64_t last_tick;
    uint64_t phrase_start_tick;
    uint64_t silence_since_tick;
    uint64_t current_motif_id;
    uint64_t last_capture_id;
    uint32_t capture_count;
    uint32_t held_count;
    bool initialized;
    bool phrase_open;
    bool has_pending_scale;
    bool has_motif;
    bool truncated;
    bool invalid_capture;
} ss_music_live_t;

/* Sin heap/IO. Salidas no solapan entradas. Cada error preserva estado y out,
 * incluso el cierre debido; usar poll separado si hay que cerrar pese a un
 * comando inválido. Tick monótono (igual permitido), sin wrap.
 * Duplicado DOWN sostenido ignora grado/velocity nuevos y devuelve NONE.
 * UP desconocido devuelve NONE. NONE no tiene payload utilizable.
 * La supresión de lead y transacción con audio/bridge son externas. */
ss_music_result_t ss_music_live_init(ss_music_live_t *live,
    const ss_music_scale_snapshot_t *scale, uint64_t initial_tick);
ss_music_result_t ss_music_live_key_down(ss_music_live_t *live, uint8_t key_id,
    int32_t white_degree, uint8_t velocity, uint64_t tick, ss_music_live_update_t *out);
ss_music_result_t ss_music_live_key_up(ss_music_live_t *live, uint8_t key_id,
    uint64_t tick, ss_music_live_update_t *out);
ss_music_result_t ss_music_live_set_scale(ss_music_live_t *live,
    const ss_music_scale_snapshot_t *scale, uint64_t tick, ss_music_live_update_t *out);
ss_music_result_t ss_music_live_poll(ss_music_live_t *live, uint64_t tick,
    ss_music_live_update_t *out);
ss_music_result_t ss_music_live_response(const ss_music_live_t *live, uint32_t seed,
    ss_music_response_t *out);

#endif
