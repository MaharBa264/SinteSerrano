/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_MUSIC_FORM_H
#define SS_MUSIC_FORM_H

/* Forma por perfil, versión 1. Una pieza es una lista de secciones que se
 * repite (primera y segunda de la danza). La forma decide qué sección suena
 * en cada compás y qué capas están activas; armonía y percusión la leen.
 * Chacarera simple (docs/ritmos/chacarera.md): introducción 8, estrofa 8,
 * interludio 8, estrofa 8, interludio 8, estrofa 8, estribillo 8. Los demás
 * perfiles: un único bucle de 8 compases hasta tener su investigación. */

#include <stdint.h>

#include "ss_music_clock.h"
#include "ss_music_profile.h"

#define SS_MUSIC_FORM_VERSION 1u
#define SS_MUSIC_FORM_MAX_SECTIONS 8u

typedef enum {
    SS_MUSIC_SECTION_LOOP = 0,
    SS_MUSIC_SECTION_INTRO = 1,
    SS_MUSIC_SECTION_VERSE = 2,
    SS_MUSIC_SECTION_INTERLUDE = 3,
    SS_MUSIC_SECTION_CHORUS = 4
} ss_music_section_t;

typedef struct {
    uint16_t total_bars;   /* Compases de una vuelta completa de la forma. */
    uint8_t section_count;
} ss_music_form_info_t;

typedef struct {
    uint8_t section;        /* ss_music_section_t. */
    uint8_t section_index;  /* Posición de la sección en la forma, desde 0. */
    uint8_t bar_in_section; /* Desde 0. */
    uint8_t section_bars;
} ss_music_form_position_t;

ss_music_result_t ss_music_form_info(ss_music_profile_id_t profile, ss_music_form_info_t *out);

/* Posición formal del compás bar_index (0 = compás del ancla). */
ss_music_result_t ss_music_form_at(ss_music_profile_id_t profile, uint64_t bar_index,
                                   ss_music_form_position_t *out);

/* 1 si la capa (1..SS_MUSIC_PROFILE_LAYERS-1) suena en ese compás. Capas
 * inexistentes o perfil inválido: 0. */
int ss_music_form_layer_active(ss_music_profile_id_t profile, uint64_t bar_index, uint8_t layer);

#endif
