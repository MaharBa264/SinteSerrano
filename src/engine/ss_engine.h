/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_ENGINE_H
#define SS_ENGINE_H

/* Motor completo de SinteSerrano para el FM-1, versión 1: el mismo flujo que
 * tools/render_scene.c (perfil -> forma -> armonía -> melodía -> bridge ->
 * anillo ss_safety -> voces), en un solo dueño y en bloques, con colas
 * chicas para la RAM del firmware y el sintetizador en tiempo real
 * ss_synth en lugar de PCM grandes.
 *
 * En el FM-1 ss_engine_render corre en la interrupción de audio (adaptador
 * fm1/ss_fm1_glue.c): música y audio en el mismo contexto, como en el
 * render de host. Sin heap, IO ni división nativa de 64 bits. */

#include <stdint.h>

#include "ss_bridge.h"
#include "ss_music_profile.h"
#include "ss_safety.h"
#include "ss_sound_bank.h"
#include "ss_synth.h"

#define SS_ENGINE_VERSION 1u
#define SS_ENGINE_LANES 5u       /* Índices 1..4: rasguido, bajo, percusión, lead. */
#define SS_ENGINE_QUEUE 20u
#define SS_ENGINE_CHUNK 128u     /* Frames por tramo de mezcla. */
#define SS_ENGINE_ROLE_TABLE 64u /* > 16 notas del ledger + 32 del anillo. */

typedef struct {
    ss_music_profile_event_t items[SS_ENGINE_QUEUE];
    uint32_t head, count;
    uint64_t gen_tick;
    ss_music_profile_request_t request;
    uint32_t chunk_ticks;
    uint8_t active;
} ss_engine_lane_t;

typedef struct {
    uint64_t submitted, late, capacity, errors, form_muted, all_off, ons, offs;
} ss_engine_stats_t;

typedef struct {
    ss_music_profile_id_t profile;
    uint32_t seed;
    uint32_t sample_rate;
    uint32_t anchor_ticks;
    ss_sound_assignment_t sounds;
    ss_bridge_t bridge;
    ss_event_ring_t ring;
    ss_safety_mailbox_t mailbox;
    ss_safety_consumer_t consumer;
    ss_engine_lane_t lanes[SS_ENGINE_LANES];
    uint64_t role_id[SS_ENGINE_ROLE_TABLE];
    uint8_t role_by_id[SS_ENGINE_ROLE_TABLE];
    uint8_t layer_by_id[SS_ENGINE_ROLE_TABLE];
    int8_t chord_root[SS_ENGINE_ROLE_TABLE];
    uint8_t chord_quality[SS_ENGINE_ROLE_TABLE];
    ss_synth_t synth;
    float mix[SS_ENGINE_CHUNK];
    ss_engine_stats_t stats;
    uint8_t ready;
} ss_engine_t;

/* sounds NULL = asignación por defecto. Devuelve 0 si quedó lista. */
int ss_engine_init(ss_engine_t *e, ss_music_profile_id_t profile, uint32_t seed,
                   const ss_sound_assignment_t *sounds, uint32_t sample_rate);

/* Cambia el sonido de una capa; se aplica a las notas nuevas. */
int ss_engine_set_sound(ss_engine_t *e, uint8_t layer, uint8_t sound);

/* Avanza frames (1..256) y escribe estéreo intercalado en int32 de 24 bits
 * (como en_render de NACHTFAHRT). gain: 1.0 = nominal. */
void ss_engine_render(ss_engine_t *e, int32_t *stereo, uint32_t frames, float gain);

/* Silencio inmediato de todas las voces (parada). */
void ss_engine_silence(ss_engine_t *e);

#endif
