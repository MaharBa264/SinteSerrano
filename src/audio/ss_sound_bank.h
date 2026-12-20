/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_SOUND_BANK_H
#define SS_SOUND_BANK_H

/* Catálogo de sonidos internos y asignación por capa, versión 1.
 * Contrato (docs/contracts/audio-storage-editor.md): cada capa conserva su
 * fuente/asignación independiente; IDs de capa 0 drone, 1 cuerdas1
 * (rasguido), 2 cuerdas2 (bajo), 3 percusión, 4 lead, 5 paisaje.
 * Los IDs de sonido son estables (no reordenar; cero = ninguno). Un set de
 * percusión asigna un timbre a cada rol (parche, aro, caja); un sonido de
 * rasguido incluye su chasquido. Este módulo sólo describe y valida; la
 * síntesis o el sample de cada sonido los provee el renderer (en host,
 * tools/render_scene.c). Sin heap, IO ni estado global. */

#include <stddef.h>
#include <stdint.h>

#include "pcm_source.h"

#define SS_SOUND_BANK_VERSION 1u
#define SS_SOUND_LAYERS 6u

typedef enum {
    SS_SOUND_NONE = 0,
    /* Capa 1: rasguido (con chasquido). */
    SS_SOUND_GUITARRA = 1,
    SS_SOUND_CHARANGO = 2,
    SS_SOUND_TECLADO = 3,
    /* Capa 2: bajo. */
    SS_SOUND_BORDON = 10,
    SS_SOUND_BAJO_ELECTRICO = 11,
    SS_SOUND_BAJO_SINTE = 12,
    /* Capa 3: sets de percusión. */
    SS_SOUND_KIT_LEGUERO = 20,
    SS_SOUND_KIT_ELECTRONICO = 21,
    SS_SOUND_KIT_CAJON = 22,
    /* Capa 4: lead. */
    SS_SOUND_VIOLIN = 30,
    SS_SOUND_QUENA = 31,
    SS_SOUND_ACORDEON = 32,
    SS_SOUND_SINTE = 33
} ss_sound_id_t;

typedef struct {
    uint8_t id;        /* ss_sound_id_t. */
    uint8_t layer;     /* Capa a la que pertenece. */
    uint8_t tonal;     /* 1 si sigue la altura de la nota. */
    uint8_t is_kit;    /* 1 si es set de percusión (un timbre por rol). */
    const char *name;  /* Nombre visible, ASCII (pantalla del FM-1). */
} ss_sound_info_t;

typedef struct {
    uint8_t id[SS_SOUND_LAYERS]; /* Sonido por capa; 0 = la capa no tiene. */
} ss_sound_assignment_t;

/* Sonidos de una capa, en orden de menú. Capa sin sonidos: 0. */
size_t ss_sound_count(uint8_t layer);
ss_audio_result_t ss_sound_at(uint8_t layer, size_t index, ss_sound_info_t *out);
ss_audio_result_t ss_sound_find(uint8_t id, ss_sound_info_t *out);

/* Sonido por defecto de la capa (el primero del menú), o NONE. */
uint8_t ss_sound_default(uint8_t layer);

/* Asignación por defecto: guitarra, bordón, bombo legüero, violín. */
void ss_sound_assignment_default(ss_sound_assignment_t *out);

/* Asigna id a la capa; INVALID si el sonido no existe o es de otra capa.
 * En error la asignación no cambia. */
ss_audio_result_t ss_sound_assign(ss_sound_assignment_t *a, uint8_t layer, uint8_t id);

/* Siguiente/anterior sonido de la capa, circular (para la perilla). */
uint8_t ss_sound_step(uint8_t layer, uint8_t current, int delta);

#endif
