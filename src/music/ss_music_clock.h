/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_MUSIC_CLOCK_H
#define SS_MUSIC_CLOCK_H

#include <stdint.h>

#define SS_MUSIC_PPQN 96u

typedef enum {
    SS_MUSIC_OK = 0,
    SS_MUSIC_INVALID = 1,
    SS_MUSIC_RANGE = 2,
    SS_MUSIC_OVERFLOW = 3,
    SS_MUSIC_CAPACITY = 4 /* Buffer de salida lleno; ver contrato de cada función. */
} ss_music_result_t;

typedef enum {
    SS_MUSIC_QUARTER = 96,
    SS_MUSIC_DOTTED_QUARTER = 144
} ss_music_pulse_t;

typedef struct {
    uint32_t sample_rate_hz; /* Frecuencia de salida: 8000..192000. */
    uint32_t bpm_milli;      /* BPM * 1000: 20000..300000. */
    ss_music_pulse_t pulse;
} ss_music_tempo_t;

/* Valor local a un único dueño. No ABI persistida ni payload atómico. */
typedef struct {
    ss_music_tempo_t tempo;
    uint64_t anchor_tick;
    uint64_t anchor_frame;
    uint64_t tick;
} ss_music_clock_t;

typedef enum {
    SS_MUSIC_FREE = 0,
    SS_MUSIC_3_4 = 1,
    SS_MUSIC_6_8 = 2,
    SS_MUSIC_4_4 = 3,
    SS_MUSIC_2_4 = 4  /* 192 ticks; acentos en cada negra (0, 96). ADR-0003. */
} ss_music_meter_t;

typedef struct {
    uint64_t bar_index;     /* Relativo al ancla; cero en FREE. */
    uint16_t tick_in_bar;
    uint8_t eighth_index;
    uint8_t is_bar;
    uint8_t is_beat;        /* 3/4, 2/4, 4/4: negra; 6/8: negra con puntillo. */
    uint8_t is_subdivision; /* Exactamente sobre una corchea. */
    uint8_t is_accent;
} ss_music_metric_position_t;

/* No heap, IO, callbacks ni acceso concurrente. Error: salida/estado intactos.
 * Las salidas no pueden solapar estado/configuración de entrada.
 * Un segmento tiene tempo constante: no re-inicializar para cambiar tempo
 * perdiendo fase; el bridge proveerá el mapa multisegmento posteriormente. */
ss_music_result_t ss_music_clock_init(ss_music_clock_t *clock,
                                     const ss_music_tempo_t *tempo,
                                     uint64_t anchor_tick, uint64_t anchor_frame);
ss_music_result_t ss_music_clock_frame_at(const ss_music_clock_t *clock,
                                         uint64_t musical_tick,
                                         uint64_t *audio_frame);
ss_music_result_t ss_music_clock_advance(ss_music_clock_t *clock,
                                        uint64_t delta_ticks,
                                        uint64_t *audio_frame);
ss_music_result_t ss_music_metric_at(ss_music_meter_t meter, uint64_t anchor_tick,
                                    uint64_t musical_tick,
                                    ss_music_metric_position_t *out);

#endif
