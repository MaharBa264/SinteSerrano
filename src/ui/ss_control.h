/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_CONTROL_H
#define SS_CONTROL_H
#include "ss_manual_session.h"
#include "ss_safety.h"

/* Entrada de UI hacia el dueño de música y bridge (contratos v1: la UI
 * publica comandos copiados por una cola acotada y no toca el motor).
 *
 * Teclado: índice físico desde el Do más grave. Las blancas tocan grados de
 * la escala vigente (R04); las negras son efectos y nunca producen altura.
 * La cola reserva lugar para soltar cada tecla sostenida: un KEY_UP nunca se
 * pierde por falta de espacio. Modelo de host de un hilo; el backend real
 * necesita barreras release/acquire en head/tail. */

enum {
    SS_CONTROL_QUEUE_SIZE = 16,
    SS_CONTROL_KEYS = SS_MUSIC_LIVE_KEYS,
    SS_CONTROL_FX_KEYS = 5
};
_Static_assert((SS_CONTROL_QUEUE_SIZE & (SS_CONTROL_QUEUE_SIZE - 1)) == 0,
               "Índices libres módulo potencia de dos");
_Static_assert(SS_CONTROL_KEYS <= 32, "Máscara de teclas de 32 bits");

typedef enum {
    SS_CONTROL_KEY_DOWN = 1,
    SS_CONTROL_KEY_UP,
    SS_CONTROL_SCALE,
    SS_CONTROL_PANIC
} ss_control_kind_t;

typedef struct {
    uint64_t tick;
    ss_control_kind_t kind;
    uint8_t key;       /* KEY_*: 0..SS_CONTROL_KEYS-1. */
    uint8_t velocity;  /* KEY_DOWN: 1..127. */
    uint8_t scale_id;  /* SCALE. */
    uint8_t root_midi; /* SCALE. */
} ss_control_command_t;

typedef struct {
    ss_control_command_t slots[SS_CONTROL_QUEUE_SIZE];
    uint32_t head;      /* Productor (UI). */
    uint32_t tail;      /* Consumidor (dueño). */
    uint32_t held_mask; /* Productor: teclas con KEY_UP reservado. */
} ss_control_queue_t;

typedef enum { SS_CONTROL_NOTE, SS_CONTROL_FX } ss_control_role_t;

/* Rol de una tecla física: grado blanco (con octavas) o índice de efecto. */
ss_bridge_result_t ss_control_key_role(uint8_t key, ss_control_role_t *role,
                                       int32_t *white_index, uint8_t *fx);

void ss_control_queue_init(ss_control_queue_t *queue);

/* Productor. KEY_UP de una tecla no sostenida no ocupa lugar y devuelve OK.
 * KEY_DOWN repetido sin soltar devuelve OK sin encolar. Sin lugar para el
 * comando y los KEY_UP reservados devuelve SS_BRIDGE_CAPACITY. */
ss_bridge_result_t ss_control_push(ss_control_queue_t *queue, ss_control_command_t command);

typedef struct {
    uint32_t notes_on;
    uint32_t notes_off;
    uint32_t fx_down;
    uint32_t fx_up;
    uint32_t rejected;     /* Ataques rechazados por bridge o recuperación. */
    uint32_t invalid;      /* Comandos inválidos ignorados. */
    uint32_t motifs;       /* Frases aceptadas como tema. */
    uint32_t session_resets;
    uint64_t last_motif_id;
    uint8_t fx_held_mask;
} ss_control_report_t;

typedef struct {
    ss_manual_session_t session;
    ss_music_scale_snapshot_t scale;
    uint32_t scale_revision;
    uint8_t fx_held_mask;
    bool session_ready;
} ss_control_owner_t;

ss_bridge_result_t ss_control_owner_init(ss_control_owner_t *owner, ss_bridge_t *bridge,
    const ss_music_scale_snapshot_t *scale, uint64_t tick);

/* Dueño: procesa en orden todos los comandos pendientes y cierra frases
 * vencidas en now_tick. PANIC pide ALL_OFF. Tras cualquier cambio de epoch
 * (pánico u overflow) reinicia la sesión manual: las teclas sostenidas no
 * reatacan y su KEY_UP no tiene efecto. Suma contadores en report. */
ss_bridge_result_t ss_control_drain(ss_control_owner_t *owner, ss_control_queue_t *queue,
    ss_bridge_t *bridge, ss_safety_mailbox_t *mailbox, uint64_t now_tick,
    ss_control_report_t *report);

#endif
