/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_SAFETY_H
#define SS_SAFETY_H
#include "ss_bridge.h"

/* Recuperación obligatoria por overflow (contratos v1, caso M12).
 *
 * Modelo de host de un productor (dueño del bridge) y un consumidor (audio).
 * Cada campo de 32 bits tiene un único escritor: request y head los escribe
 * el productor; ack y tail, el consumidor. La igualdad request == ack indica
 * que no hay petición pendiente; nunca se restan epochs con signo.
 * El backend real debe publicar con barreras release/acquire: este modelo
 * de un hilo no demuestra sincronización entre núcleos ni interrupciones. */

enum { SS_EVENT_RING_SIZE = 32 };
_Static_assert((SS_EVENT_RING_SIZE & (SS_EVENT_RING_SIZE - 1)) == 0,
               "El anillo usa índices libres módulo potencia de dos");

typedef struct {
    uint32_t request; /* Escribe sólo el productor. */
    uint32_t ack;     /* Escribe sólo el consumidor. */
} ss_safety_mailbox_t;

typedef struct {
    ss_bridge_event_t slots[SS_EVENT_RING_SIZE];
    uint32_t head; /* Escribe sólo el productor, después del payload. */
    uint32_t tail; /* Escribe sólo el consumidor. */
} ss_event_ring_t;

typedef struct {
    uint32_t accepted_epoch;
    uint32_t all_off_count;
    uint64_t discarded;
} ss_safety_consumer_t;

/* Apagado acotado de todas las voces. Se llama al comienzo de un bloque. */
typedef void (*ss_safety_all_off_fn)(void *context);

/* Inicializa anillo y mailbox vacíos y el consumidor en el epoch del bridge. */
ss_bridge_result_t ss_safety_init(ss_event_ring_t *ring, ss_safety_mailbox_t *mailbox,
                                  ss_safety_consumer_t *consumer, uint32_t epoch);

/* Lugar libre visto por el productor. */
uint32_t ss_event_ring_free(const ss_event_ring_t *ring);

/* Pide ALL_OFF con el siguiente epoch. Detiene publicaciones normales y
 * olvida las notas del epoch actual: los OFF pendientes quedan a cargo del
 * apagado del audio. Si ya hay una petición pendiente no la sobrescribe.
 * SS_BRIDGE_OVERFLOW si el epoch se agotó: exige drenar y nueva sesión. */
ss_bridge_result_t ss_bridge_request_all_off(ss_bridge_t *bridge,
                                             ss_safety_mailbox_t *mailbox);

/* Compromete [next_frame, next_frame + frames) y publica en el anillo,
 * todo o nada. Si no cabe, pide ALL_OFF en lugar de perder un OFF.
 * Con una petición pendiente avanza el tiempo sin publicar; al observar el
 * ACK adopta el nuevo epoch con el ledger vacío. *published cuenta eventos. */
ss_bridge_result_t ss_bridge_publish(ss_bridge_t *bridge, uint32_t frames,
                                     ss_event_ring_t *ring, ss_safety_mailbox_t *mailbox,
                                     size_t *published);

bool ss_bridge_recovering(const ss_bridge_t *bridge);

/* Consumidor, al comenzar cada bloque y antes de leer eventos: si hay una
 * petición, llama all_off, invalida todo lo publicado hasta ahora, adopta el
 * epoch pedido y sólo entonces publica el ACK. Devuelve true si aplicó. */
bool ss_safety_begin_block(ss_safety_consumer_t *consumer, ss_safety_mailbox_t *mailbox,
                           ss_event_ring_t *ring, ss_safety_all_off_fn all_off,
                           void *context);

/* Consumidor: extrae en orden los eventos con frame < end_frame del epoch
 * aceptado. Descarta y cuenta cualquier evento de otro epoch. */
size_t ss_safety_take(ss_safety_consumer_t *consumer, ss_event_ring_t *ring,
                      uint64_t end_frame, ss_bridge_event_t *out, size_t capacity);

#endif
