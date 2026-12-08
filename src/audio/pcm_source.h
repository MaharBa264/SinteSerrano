/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_PCM_SOURCE_H
#define SS_PCM_SOURCE_H

#include <stddef.h>
#include <stdint.h>

/* API de prototipo offline, no ABI del firmware ni formato persistido. */
typedef enum ss_audio_result {
    SS_AUDIO_OK = 0,
    SS_AUDIO_INVALID = 1,
    SS_AUDIO_RANGE = 2,
    SS_AUDIO_END = 3
} ss_audio_result_t;

/* Vista prestada: el propietario conserva data[frame_count] vivo e inmutable.
 * data debe estar correctamente alineado para int16_t.
 * frame_count cuenta frames mono, no bytes. No hay ownership ni heap. */
typedef struct ss_pcm_source {
    const int16_t *data;
    uint64_t frame_count;
    uint32_t sample_rate_hz;
} ss_pcm_source_t;

/* En error, out no nulo queda a cero/no listo. No copia las muestras. */
ss_audio_result_t ss_pcm_source_init(ss_pcm_source_t *out,
                                     const int16_t *data,
                                     uint64_t frame_count,
                                     uint32_t sample_rate_hz);
ss_audio_result_t ss_pcm_source_validate(const ss_pcm_source_t *source);

/* Salida normalizada: PCM16 / 32768.0. Error deja *out = 0 si out no nulo. */
ss_audio_result_t ss_pcm_read(const ss_pcm_source_t *source,
                              uint64_t source_frame, float *out);
/* fraction debe ser finita en [0,1). Último frame hace clamp al mismo frame.
 * Dos lecturas como máximo; no seek lineal, asignación ni llamadas de IO. */
ss_audio_result_t ss_pcm_linear(const ss_pcm_source_t *source,
                                uint64_t source_frame, double fraction,
                                float *out);
#endif
