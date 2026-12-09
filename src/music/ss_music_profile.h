/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_MUSIC_PROFILE_H
#define SS_MUSIC_PROFILE_H

#include <stddef.h>
#include <stdint.h>

#include "ss_music_clock.h"

/* Perfiles rítmicos F2, versión de algoritmo/tablas 3 (v3: humanización de
 * velocity sembrada por evento, cota +-2*humanize_ticks <= +-6; cambia sus
 * renders respecto de v2 con la misma semilla. v2: huayno en 2/4, ciclo 192).
 * IDs estables (no reordenar; cero reservado como inválido). Las tablas son
 * PROPUESTA PENDIENTE DE ESCUCHA HUMANA: ver docs/research/f2-profiles.md. */
#define SS_MUSIC_PROFILE_VERSION 3u
#define SS_MUSIC_PROFILE_HUMANIZE_MAX 3u
/* Cota máxima de la variación de velocity: 2 ticks de humanización por unidad,
 * es decir 2*3 = 6. En cada evento |velocity - tabla| <= 2*humanize_ticks y el
 * resultado siempre queda en 1..127. */
#define SS_MUSIC_PROFILE_VELOCITY_HUMANIZE_MAX 6u
#define SS_MUSIC_PROFILE_FREE_WINDOW 288u
#define SS_MUSIC_PROFILE_LAYERS 6u

typedef enum {
    SS_MUSIC_PROFILE_ZAMBA = 1,
    SS_MUSIC_PROFILE_CHACARERA = 2,
    SS_MUSIC_PROFILE_VIDALA = 3,
    SS_MUSIC_PROFILE_BAGUALA = 4,
    SS_MUSIC_PROFILE_HUAYNO = 5,
    SS_MUSIC_PROFILE_LIBRE = 6
} ss_music_profile_id_t;

/* Rol de ejecución del ataque; audio/bridge decide timbre. */
typedef enum {
    SS_MUSIC_ROLE_STRUM_DOWN = 1, /* Rasguido hacia abajo. */
    SS_MUSIC_ROLE_STRUM_UP = 2,   /* Rasguido hacia arriba. */
    SS_MUSIC_ROLE_CHASQUIDO = 3,  /* Golpe apagado de mano derecha. */
    SS_MUSIC_ROLE_BASS = 4,       /* Bajo/bordón; rel_pitch en semitonos. */
    SS_MUSIC_ROLE_PARCHE = 5,     /* Bombo: parche (grave). */
    SS_MUSIC_ROLE_ARO = 6,        /* Bombo: aro/madera (agudo). */
    SS_MUSIC_ROLE_CAJA = 7        /* Caja (vidala/baguala). */
} ss_music_role_t;

typedef struct {
    ss_music_meter_t meter;      /* Compás global declarado (FREE: sin BAR/BEAT). */
    ss_music_pulse_t pulse;      /* Unidad del BPM por defecto. */
    uint32_t default_bpm_milli;  /* BPM * 1000 en esa unidad. */
    uint32_t anchor_ticks;       /* Largo de compás, o ventana libre en FREE. */
    const char *name;            /* Nombre de interfaz en español, estático. */
} ss_music_profile_info_t;

typedef struct {
    uint32_t cycle_ticks;        /* 0 si la capa no tiene patrón en el perfil. */
    uint32_t count;              /* Ataques por ciclo. */
    ss_music_meter_t accent_grid;/* Rejilla de acentos de la capa (cruce M04). */
} ss_music_profile_layer_info_t;

typedef struct {
    uint64_t tick;               /* Tick humanizado emitido. */
    uint64_t nominal_tick;       /* Posición sin humanizar (mide deriva). */
    uint64_t cycle_index;        /* Ciclo de la capa relativo al ancla. */
    uint32_t gate_ticks;         /* >= 1; el off queda en nominal+gate o antes. */
    int8_t rel_pitch;            /* Semitonos vs raíz del acorde (BASS); 0 otros. */
    uint8_t role;                /* ss_music_role_t. */
    uint8_t velocity;            /* 1..127; humanizado con la misma semilla. */
    uint8_t accent;              /* 1 si cae en la rejilla de acento de la capa. */
    uint16_t index;              /* Índice del ataque dentro del ciclo. */
} ss_music_profile_event_t;

typedef struct {
    ss_music_profile_id_t profile;
    uint8_t layer;               /* 0..5, IDs de contrato §7. */
    uint8_t humanize_ticks;      /* 0..3. */
    uint32_t seed;               /* Cero sustituido por 0x6D2B79F5. */
    uint64_t anchor_tick;        /* Ancla común de compás/ventana. */
} ss_music_profile_request_t;

/* Funciones puras: sin heap, IO ni estado global. INVALID: puntero nulo,
 * perfil o capa desconocidos. */
ss_music_result_t ss_music_profile_info(ss_music_profile_id_t profile,
                                        ss_music_profile_info_t *out);
ss_music_result_t ss_music_profile_layer(ss_music_profile_id_t profile, uint8_t layer,
                                         ss_music_profile_layer_info_t *out);

/* Emite en orden creciente de tick los ataques humanizados t con from<=t<to.
 * Resultado independiente de cómo se particione el rango (función pura de
 * request, ciclo e índice). Ticks anteriores al ancla no emiten.
 * humanize_ticks mueve el ataque en [-h,+h] ticks y la velocity en
 * [-2h,+2h] (cotas 3 y 6); ambos flujos se derivan del contador del evento, no
 * de un stream secuencial, y el gate se acorta si el ataque se atrasa para que
 * el off nominal no derive. La velocity queda siempre en 1..127 y la prioridad
 * de acento de cada capa se conserva (margen >= 16 > 2*6 en las tablas v3).
 * RANGE: from>to o humanize_ticks>3. Capa sin patrón: OK con count=0.
 * CAPACITY: out[0..*count) contiene el prefijo correcto y *resume_tick es el
 * tick del primer ataque no escrito: llamar de nuevo con [*resume_tick,to)
 * continúa sin pérdida. En OK, *resume_tick=to. En INVALID/RANGE las
 * salidas quedan intactas. out puede ser NULL sólo si capacity==0. */
ss_music_result_t ss_music_profile_emit(const ss_music_profile_request_t *request,
                                        uint64_t from_tick, uint64_t to_tick,
                                        ss_music_profile_event_t *out, size_t capacity,
                                        size_t *count, uint64_t *resume_tick);

#endif
