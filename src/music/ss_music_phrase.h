/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_MUSIC_PHRASE_H
#define SS_MUSIC_PHRASE_H

#include "ss_music_scale.h"

#define SS_MUSIC_MOTIF_MAX_NOTES 16u
#define SS_MUSIC_MOTIF_MAX_TICKS 1536u
#define SS_MUSIC_RESPONSE_VERSION 1u
/* Variación de frase: algoritmo v2 de la familia (respuesta = v1). */
#define SS_MUSIC_VARIATION_VERSION 2u
/* Desplazamiento rítmico máximo de una variación, en ticks (una semicorchea). */
#define SS_MUSIC_VARIATION_SHIFT_TICKS 24u

typedef struct {
    uint64_t input_id; /* Referencia de captura, NO note_id para audio. */
    uint32_t offset_ticks;
    uint32_t gate_ticks;
    uint8_t pitch_midi;
    uint8_t velocity;
} ss_music_phrase_note_t;

typedef struct {
    uint64_t motif_id;
    ss_music_scale_snapshot_t scale;
    uint32_t count;
    uint32_t duration_ticks; /* Incluye pausa final explícita, si existe. */
    ss_music_phrase_note_t notes[SS_MUSIC_MOTIF_MAX_NOTES];
    int16_t intervals[SS_MUSIC_MOTIF_MAX_NOTES]; /* Semitonos vs primera. */
} ss_music_motif_t;

typedef struct {
    uint64_t source_motif_id;
    ss_music_scale_snapshot_t scale;
    uint32_t seed; /* Semilla original; cero tiene sustitución definida. */
    uint32_t algorithm_version;
    uint32_t count;
    uint32_t duration_ticks;
    ss_music_phrase_note_t notes[SS_MUSIC_MOTIF_MAX_NOTES];
} ss_music_response_t;

/* Variación progresiva de una respuesta (algoritmo v2 de la familia).
 * Conserva el snapshot de escala, el rango MIDI, la duración (<= límite del
 * contrato), gates válidos y la pausa; no produce notas fuera de escala. */
typedef struct {
    uint64_t source_motif_id;
    ss_music_scale_snapshot_t scale;
    uint32_t seed;
    uint32_t variation_index;   /* 0..: escalón de la progresión. */
    uint32_t algorithm_version; /* SS_MUSIC_VARIATION_VERSION. */
    uint32_t count;
    uint32_t duration_ticks;
    ss_music_phrase_note_t notes[SS_MUSIC_MOTIF_MAX_NOTES];
} ss_music_variation_t;

/* Preparación acotada, C11 sin heap/IO, un dueño. Salidas no solapan entradas.
 * En error no cambia ninguna salida ni el motivo anterior. INVALID: puntero,
 * ID cero/duplicado, orden, falta de pausa o metadata inconsistente.
 * RANGE: count fuera3..16, duración fuera1..1536, gates/pitch/velocity o escala.
 * Sólo notas en escala snapshot; no cuantiza ni corta gates manuales.
 * Pausa: hueco interno de la unión de gates o duration > último off real.
 * Un silencio anterior al primer ataque no basta. No aplica umbral192 ticks. */
ss_music_result_t ss_music_motif_capture(ss_music_motif_t *out, uint64_t motif_id,
    const ss_music_scale_snapshot_t *scale, const ss_music_phrase_note_t *notes,
    uint32_t count, uint32_t duration_ticks);
ss_music_result_t ss_music_motif_validate(const ss_music_motif_t *motif);

/* Conserva offsets/gates/velocity/snapshot y referencias input_id. Debe recibir
 * note_ids NUEVOS del bridge al programarse: estos input_id sólo son origen.
 * Versión1: transposición diatónica global ±1/±2; fallback última nota vecina
 * si rango impide las cuatro. Siempre varía pitch de al menos una nota.
 * Función pura de motivo y seed; no RNG global, audio ni tiempo de pared. */
ss_music_result_t ss_music_phrase_respond(ss_music_response_t *out,
    const ss_music_motif_t *motif, uint32_t seed);

/* Variación pura y versionada (v2) de la respuesta. Toma el motivo y el índice
 * de variación; no lee ni escribe estado global, no usa tiempo de pared y es
 * determinista por (motivo, semilla, índice). Transformaciones, todas
 * sembradas: secuencia diatónica (desplazamiento de grado que cambia con el
 * índice), desplazamiento rítmico acotado (|d| <= SS_MUSIC_VARIATION_SHIFT_TICKS
 * por nota, sin reordenar), adorno ocasional (nota de gracia dentro de escala y
 * pausa final >= 1 tick) e inflexión de velocity en una nota rotativa que
 * garantiza que la variación i difiere de la i-1 para todo índice alcanzable.
 * Conserva escala, duración y referencias input_id del motivo; los input_id
 * sintéticos del adorno no son IDs de audio. No toca la prioridad manual: el
 * integrador envía el resultado al lead automático (SS_BRIDGE_AUTO) y el bridge
 * lo suprime mientras el teclado conserva el lead.
 * INVALID: punteros nulos o motivo inválido (la salida no cambia).
 * RANGE: el motivo o la variación no cumplen los límites del contrato. */
ss_music_result_t ss_music_phrase_vary(ss_music_variation_t *out,
    const ss_music_motif_t *motif, uint32_t seed, uint32_t variation_index);
ss_music_result_t ss_music_variation_validate(const ss_music_variation_t *variation);

#endif
