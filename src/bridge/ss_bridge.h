/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_BRIDGE_H
#define SS_BRIDGE_H

#include "ss_music_clock.h"
#include <stdbool.h>
#include <stddef.h>

enum {
    SS_BRIDGE_SEGMENTS = 16,
    SS_BRIDGE_NOTES = 16,
    SS_BRIDGE_LAYER_COUNT = 6,
    SS_BRIDGE_PHASE_WORDS = 14
};

typedef enum {
    SS_BRIDGE_OK,
    SS_BRIDGE_INVALID,
    SS_BRIDGE_RANGE,
    SS_BRIDGE_OVERFLOW,
    SS_BRIDGE_CAPACITY,
    SS_BRIDGE_LATE
} ss_bridge_result_t;

typedef enum { SS_BRIDGE_AUTO, SS_BRIDGE_MANUAL } ss_bridge_origin_t;
typedef enum { SS_BRIDGE_ON, SS_BRIDGE_OFF } ss_bridge_kind_t;

typedef struct {
    uint64_t on_tick;
    uint64_t off_tick;
    ss_bridge_origin_t origin;
    uint8_t layer_id;
    uint8_t pitch_midi;
    uint8_t velocity;
} ss_bridge_note_t;

typedef struct {
    uint64_t audio_frame;
    uint64_t note_id;
    uint32_t epoch;
    uint32_t event_order; /* Índice desde cero dentro del mismo frame. */
    ss_bridge_kind_t kind;
    ss_bridge_origin_t origin;
    int16_t pitch_cents;  /* Cero en este tramo. */
    uint8_t layer_id;
    uint8_t pitch_midi;
    uint8_t velocity;
} ss_bridge_event_t;

/* Memoria del prototipo C11, no serializar. Sólo accede el dueño del bridge. */
typedef struct {
    uint32_t numerator[SS_BRIDGE_PHASE_WORDS];
    uint32_t denominator[SS_BRIDGE_PHASE_WORDS];
} ss_bridge_fraction_t;

typedef struct {
    uint64_t tick;
    uint64_t floor_frame;
    ss_bridge_fraction_t phase;
    uint32_t ticks_denominator;
} ss_bridge_segment_t;

typedef struct {
    ss_bridge_note_t note;
    uint64_t id;
    bool started;
} ss_bridge_slot_t;

typedef struct {
    ss_bridge_segment_t segments[SS_BRIDGE_SEGMENTS];
    ss_bridge_slot_t notes[SS_BRIDGE_NOTES];
    uint64_t next_frame;
    uint64_t last_id;
    uint32_t epoch;
    uint32_t sample_rate_hz;
    size_t segment_count;
} ss_bridge_t;

/* On/off se reservan juntos. El compositor entrega ticks efectivos y el slot
 * conserva sus datos hasta el apagado. No hay control en vivo ni ACK en esta API.
 * En error se preservan estado y salidas. Entradas y salidas no se solapan. */
ss_bridge_result_t ss_bridge_init(ss_bridge_t *bridge, ss_music_tempo_t tempo,
                                  uint64_t tick, uint64_t frame, uint32_t epoch);
ss_bridge_result_t ss_bridge_frame(const ss_bridge_t *bridge, uint64_t tick,
                                   uint64_t *frame);
ss_bridge_result_t ss_bridge_tempo(ss_bridge_t *bridge, uint64_t tick,
                                   uint32_t bpm_milli, ss_music_pulse_t pulse);
ss_bridge_result_t ss_bridge_submit(ss_bridge_t *bridge, ss_bridge_note_t note,
                                    uint64_t *note_id);
/* Compromete [next_frame, next_frame + frames) y avanza next_frame en OK.
 * Si falta espacio de salida, permite reintentar sin perder ningún evento. */
ss_bridge_result_t ss_bridge_commit(ss_bridge_t *bridge, uint32_t frames,
                                    ss_bridge_event_t *events, size_t capacity,
                                    size_t *written);
#endif
