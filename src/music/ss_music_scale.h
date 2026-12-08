/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_MUSIC_SCALE_H
#define SS_MUSIC_SCALE_H

#include "ss_music_clock.h"

/* IDs 0..7 del baseline NACHTFAHRT: nunca renumerar. */
typedef enum {
    SS_MUSIC_IONIAN = 0,
    SS_MUSIC_DORIAN = 1,
    SS_MUSIC_PHRYGIAN = 2,
    SS_MUSIC_LYDIAN = 3,
    SS_MUSIC_MIXOLYDIAN = 4,
    SS_MUSIC_AEOLIAN = 5,
    SS_MUSIC_PENT_MAJOR = 6,
    SS_MUSIC_PENT_MINOR = 7,
    SS_MUSIC_HARMONIC_MINOR = 8,
    SS_MUSIC_SCALE_COUNT = 9
} ss_music_scale_id_t;

/* Copia por valor: una frase retiene la suya aunque cambie la siguiente. */
typedef struct {
    ss_music_scale_id_t scale_id;
    uint32_t revision;
    uint8_t root_midi;
} ss_music_scale_snapshot_t;

/* Error: salidas intactas. No alias entre salida y snapshot. Root/pitch0..127.
 * white_index0 es la raíz; negativos usan floor/mod, no truncamiento C. */
ss_music_result_t ss_music_scale_init(ss_music_scale_snapshot_t *out,
                                     ss_music_scale_id_t id, uint32_t root_midi,
                                     uint32_t revision);
ss_music_result_t ss_music_scale_map_white(const ss_music_scale_snapshot_t *scale,
                                          int32_t white_index,
                                          uint8_t *pitch_midi);
ss_music_result_t ss_music_scale_contains(const ss_music_scale_snapshot_t *scale,
                                         uint32_t pitch_midi, uint8_t *contains);

#endif
