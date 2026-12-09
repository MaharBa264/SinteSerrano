/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_SAMPLE_VOICE_H
#define SS_SAMPLE_VOICE_H

#include "sample_cursor.h"

typedef struct ss_sample_loop {
    int enabled; /* 0 o1. Sin loop: los otros campos deben ser0. */
    uint64_t start_frame;
    uint64_t end_frame; /* Exclusivo, frames de la fuente. */
    uint32_t crossfade_frames;
} ss_sample_loop_t;

typedef struct ss_sample_voice_config {
    ss_sample_loop_t loop;
    uint32_t attack_frames;  /* Frames de salida; A>0 da ganancias1/A..1. */
    uint32_t release_frames; /* Frames de salida; R>0 da g*(1-1/R)..0. */
    float gain;             /* Finito0..1; sólo preparación, no UI mutable. */
} ss_sample_voice_config_t;

/* Prototipo host C11, no ABI de firmware. Sólo un dueño de ejecución.
 * La fuente PCM sigue prestada/inmutable; no copiar ni liberar sus datos. */
typedef struct ss_sample_voice {
    ss_sample_cursor_t cursor;
    ss_sample_voice_config_t config;
    uint32_t attack_position;
    uint32_t release_position;
    float envelope;      /* Ganancia de envolvente emitida, 0..1. */
    float release_start; /* Envolvente al iniciar release. */
    int releasing;
} ss_sample_voice_t;

/* Prepara step_q32 mediante A09 (punto fijo), nunca libm en render.
 * En error deja v a cero.
 * No solapar v con las entradas. Loop válido: 2<=E-S; X<=(E-S)/2.
 * Crossfade solapa cola[E-X,E) con cabeza[S,S+X), retornoS+X:
 * periodo estable L-X; la primera pasada empieza en frame0 e incluye intro.
 * X0 admite loop duro, sin garantía anticlic. Sin loop, one-shot. */
ss_audio_result_t ss_sample_voice_prepare(ss_sample_voice_t *voice,
                                          const ss_pcm_source_t *source,
                                          uint32_t output_rate_hz,
                                          const ss_sample_pitch_t *pitch,
                                          const ss_sample_voice_config_t *config);
/* Aplicar antes del frame exacto de OFF, fuera de render. Release desde la
 * última ganancia emitida, incluso durante ataque. Repetido no reinicia.
 * Antes del primer frame o R0 termina inmediatamente; ya terminada: END. */
ss_audio_result_t ss_sample_voice_note_off(ss_sample_voice_t *voice);
/* out contiene out_frames floats escribibles; no alias con voz/PCM/rendered.
 * Inicializa salida a cero. NULL out sólo con0 frames; rendered obligatorio.
 * Cuenta frames activos, incluido el último frame de release con ganancia0.
 * OK bloque completo; END cola de silencio/voz terminada. Error deja silencio.
 * Como máximo4 lecturas PCM/frame, sin heap, libm, IO, locks, división
 * 64-bit ni seek iterativo (el retorno de loop resta el periodo <=3 veces). */
ss_audio_result_t ss_sample_voice_render(ss_sample_voice_t *voice,
                                         float *out, uint32_t out_frames,
                                         uint32_t *rendered_frames);
#endif
