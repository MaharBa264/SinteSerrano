/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_MUSIC_MELODY_H
#define SS_MUSIC_MELODY_H

/* Melodía generativa por sección, versión 2 (v2: zamba, gato y chamamé;
 * secciones de 4, 8 y 12 compases; segunda voz en terceras para chamamé).
 * Reglas del corpus (Mola, Santillán): motivos de dos compases, grupos de
 * cuatro con densidad máxima en el primero y resolución larga en el cuarto,
 * síncopa ligada entre los compases 1-2 y 5-6, anacrusa de dos corcheas,
 * movimiento por segundas, terceras y cuartas en un ámbito de sexta a
 * octava, tonos del acorde en los apoyos y cierre de sección en la raíz.
 * Secciones de 8: A A'; de 12: A B A' (exposición, diferenciación,
 * conclusión, Martínez); de 4: A. Las secciones del mismo rol y largo
 * comparten melodía; introducción e interludio comparten tema. Función pura
 * de perfil, compás y semilla: sin heap, IO ni estado global. Capa 4 (lead)
 * del contrato. Libre no tiene melodía. */

#include <stdint.h>

#include "ss_music_clock.h"
#include "ss_music_profile.h"

#define SS_MUSIC_MELODY_VERSION 2u
#define SS_MUSIC_MELODY_MAX_PER_BAR 16u /* 8 por voz. */
#define SS_MUSIC_MELODY_LOW 62u   /* Re4. */
#define SS_MUSIC_MELODY_HIGH 77u  /* Fa5. */

typedef struct {
    uint16_t tick;     /* Desde el inicio del compás, < largo de compás. */
    uint16_t gate;     /* >= 1; puede cruzar la barra (síncopa ligada). */
    uint8_t pitch_midi;
    uint8_t velocity;  /* 1..127. */
    uint8_t voice;     /* 0 = principal; 1 = segunda voz en terceras (chamamé). */
} ss_music_melody_note_t;

/* 1 si el perfil tiene melodía. */
int ss_music_melody_available(ss_music_profile_id_t profile);

/* 1 si el perfil dobla la melodía con una segunda voz en terceras. */
int ss_music_melody_has_thirds(ss_music_profile_id_t profile);

/* Notas que empiezan en el compás bar_index (0 = compás del ancla), en orden.
 * Cada voz es monofónica; la segunda voz (si existe) sigue a su nota
 * principal en el mismo tick. Perfil sin melodía: OK con *count = 0. */
ss_music_result_t ss_music_melody_bar(ss_music_profile_id_t profile, uint64_t bar_index,
                                      uint32_t seed,
                                      ss_music_melody_note_t out[SS_MUSIC_MELODY_MAX_PER_BAR],
                                      uint8_t *count);

#endif
