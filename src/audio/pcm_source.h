/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_PCM_SOURCE_H
#define SS_PCM_SOURCE_H

#include <stddef.h>
#include <stdint.h>

/* API de prototipo offline, no ABI del firmware ni formato persistido.
 * Camino de render sin aritmética de coma flotante de doble precisión:
 * fase en punto fijo y muestras en float simple (FPU del AC79). */
typedef enum ss_audio_result {
    SS_AUDIO_OK = 0,
    SS_AUDIO_INVALID = 1,
    SS_AUDIO_RANGE = 2,
    SS_AUDIO_END = 3
} ss_audio_result_t;

/* Fracción de frame Q0.32: valor/2^32 en [0,1). */
#define SS_AUDIO_FRAC_ONE_HALF UINT32_C(0x80000000)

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

/* Salida normalizada: PCM16 / 32768. Error deja *out = 0 si out no nulo. */
ss_audio_result_t ss_pcm_read(const ss_pcm_source_t *source,
                              uint64_t source_frame, float *out);
/* fraction_q32 es Q0.32 (todo uint32 es válido, [0,1)). La interpolación
 * usa los 24 bits altos (mantisa de float). Último frame hace clamp al mismo
 * frame. Dos lecturas como máximo; no seek lineal, asignación ni IO. */
ss_audio_result_t ss_pcm_linear(const ss_pcm_source_t *source,
                                uint64_t source_frame, uint32_t fraction_q32,
                                float *out);
/* Interpolación lineal float entre dos valores normalizados; compartida con
 * la voz para que bordes de loop y lectura libre usen la misma fórmula. */
float ss_pcm_lerp(float first, float next, uint32_t fraction_q32);
/* 1 si out_frames floats son direccionables (size_t); sin división en
 * render: el límite es constante. En host de 64 bits siempre es 1. */
int ss_audio_block_fits(uint32_t out_frames);
#endif
