/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_SAMPLE_CURSOR_H
#define SS_SAMPLE_CURSOR_H

#include "pcm_source.h"

/* Límites del prototipo, no capacidad de hardware ni storage. Sin clamp. */
#define SS_SAMPLE_MIN_STEP (1.0 / 64.0)
#define SS_SAMPLE_MAX_STEP 4.0

typedef struct ss_sample_pitch {
    int tonal; /* 0: sin tono, 1: tonal; otros valores inválidos. */
    uint8_t root_midi;
    uint8_t target_midi;
    int16_t root_cents;   /* -99..99: positivo = fuente aguda. */
    int16_t target_cents; /* -1200..1200: positivo sube objetivo. */
    int16_t user_cents;   /* -1200..1200: positivo sube objetivo. */
} ss_sample_pitch_t;

/* Estado visible exclusivamente para este prototipo C11 offline.
 * Se prepara fuera del render y sólo lo modifica su único dueño.
 * Copia metadata de la vista, no los datos PCM. No cambia step en render. */
typedef struct ss_sample_cursor {
    ss_pcm_source_t source;
    uint64_t source_frame;
    double fraction;
    double step;
    int active;
} ss_sample_cursor_t;

/* Hook de preparación: pow ocurre aquí, nunca durante render.
 * out_step queda 0 en error. Sin tono ignora MIDI/cents.
 * Rechaza ratio no finito o fuera [1/64,4], nunca lo clampa. */
ss_audio_result_t ss_sample_step(uint32_t source_rate_hz,
                                 uint32_t output_rate_hz,
                                 const ss_sample_pitch_t *pitch,
                                 double *out_step);
/* En error, cursor no nulo queda a cero/inactivo. Fuente sigue prestada. */
ss_audio_result_t ss_sample_cursor_prepare(ss_sample_cursor_t *cursor,
                                           const ss_pcm_source_t *source,
                                           uint32_t output_rate_hz,
                                           const ss_sample_pitch_t *pitch);
/* out apunta a out_frames floats escribibles, no se solapa con cursor,
 * rendered_frames ni PCM. rendered_frames es obligatorio.
 * out puede ser NULL sólo si out_frames=0. Inicializa todo out a silencio.
 * OK: bloque completo; END: final natural con cola de ceros; INVALID/RANGE:
 * sin reproducción. rendered_frames excluye cola de ceros.
 * Sin heap, pow, bloqueos, IO, loops de fuente ni estado global. */
ss_audio_result_t ss_sample_cursor_render(ss_sample_cursor_t *cursor,
                                          float *out, uint32_t out_frames,
                                          uint32_t *rendered_frames);
#endif
