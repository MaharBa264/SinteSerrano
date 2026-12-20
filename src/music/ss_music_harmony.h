/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_MUSIC_HARMONY_H
#define SS_MUSIC_HARMONY_H

/* Armonía por perfil, versión 3 (v3: una progresión por cada sección de la
 * forma, ss_music_form.h; zamba, gato y chamamé con forma): un acorde por compás (ritmo armónico más
 * frecuente en el corpus de chacareras de Santillán, docs/ritmos), en
 * progresiones de 8 compases con cadencias V7–I. El motor sólo decide la
 * función: raíz relativa a la tónica y calidad. El voicing y el timbre los
 * decide audio. Sin división nativa de 64 bits (ss_div64.h). */

#include <stdint.h>

#include "ss_music_clock.h"
#include "ss_music_profile.h"

#define SS_MUSIC_HARMONY_VERSION 3u
#define SS_MUSIC_HARMONY_MAX_TONES 4u

typedef enum {
    SS_MUSIC_CHORD_MAJOR = 0,
    SS_MUSIC_CHORD_MINOR = 1,
    SS_MUSIC_CHORD_DOM7 = 2
} ss_music_chord_quality_t;

typedef struct {
    int8_t root;      /* Semitonos desde la tónica, en -6..+5 (registro estable). */
    uint8_t quality;  /* ss_music_chord_quality_t. */
} ss_music_chord_t;

typedef struct {
    uint8_t minor_key;  /* 1: tónica menor; 0: mayor. */
    uint16_t length;    /* Período armónico en compases: una vuelta de la forma. */
} ss_music_harmony_info_t;

/* Información de la progresión del perfil. */
ss_music_result_t ss_music_harmony_info(ss_music_profile_id_t profile,
                                        ss_music_harmony_info_t *out);

/* Acorde del compás bar_index (0 = compás del ancla), según la sección. */
ss_music_result_t ss_music_harmony_chord(ss_music_profile_id_t profile, uint64_t bar_index,
                                         ss_music_chord_t *out);

/* Intervalos del acorde desde su raíz, ascendentes; *count = 3 o 4. */
ss_music_result_t ss_music_chord_intervals(ss_music_chord_t chord,
                                           uint8_t intervals[SS_MUSIC_HARMONY_MAX_TONES],
                                           uint8_t *count);

#endif
