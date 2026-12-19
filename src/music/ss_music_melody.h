/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_MUSIC_MELODY_H
#define SS_MUSIC_MELODY_H

/* Melodía generativa por sección, versión 1 (docs/ritmos/chacarera.md).
 * Reglas del corpus (Mola, Santillán): motivos de dos compases, grupos de
 * cuatro con densidad máxima en el primero y resolución larga en el cuarto,
 * síncopa ligada entre los compases 1-2 y 5-6, anacrusa de dos corcheas,
 * movimiento por segundas, terceras y cuartas en un ámbito de sexta a
 * octava, tonos del acorde en los apoyos y cierre de estrofa en la tónica.
 * Las secciones del mismo rol comparten melodía (las estrofas se repiten
 * como en una canción; introducción e interludio comparten tema). Función
 * pura de perfil, compás y semilla: sin heap, IO ni estado global. Capa 4
 * (lead) del contrato. Sólo chacarera en v1. */

#include <stdint.h>

#include "ss_music_clock.h"
#include "ss_music_profile.h"

#define SS_MUSIC_MELODY_VERSION 1u
#define SS_MUSIC_MELODY_MAX_PER_BAR 8u
#define SS_MUSIC_MELODY_LOW 62u   /* Re4. */
#define SS_MUSIC_MELODY_HIGH 77u  /* Fa5. */

typedef struct {
    uint16_t tick;     /* Desde el inicio del compás, < largo de compás. */
    uint16_t gate;     /* >= 1; puede cruzar la barra (síncopa ligada). */
    uint8_t pitch_midi;
    uint8_t velocity;  /* 1..127. */
} ss_music_melody_note_t;

/* 1 si el perfil tiene melodía en v1. */
int ss_music_melody_available(ss_music_profile_id_t profile);

/* Notas que empiezan en el compás bar_index (0 = compás del ancla), en orden.
 * Perfil sin melodía: OK con *count = 0. */
ss_music_result_t ss_music_melody_bar(ss_music_profile_id_t profile, uint64_t bar_index,
                                      uint32_t seed,
                                      ss_music_melody_note_t out[SS_MUSIC_MELODY_MAX_PER_BAR],
                                      uint8_t *count);

#endif
