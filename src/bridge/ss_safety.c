/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_safety.h"

enum { SS_BLOCK_EVENTS = 2 * SS_BRIDGE_NOTES };
_Static_assert((int)SS_BLOCK_EVENTS <= (int)SS_EVENT_RING_SIZE,
               "Un bloque completo debe caber en un anillo vacío");

ss_bridge_result_t ss_safety_init(ss_event_ring_t *ring, ss_safety_mailbox_t *mailbox,
                                  ss_safety_consumer_t *consumer, uint32_t epoch)
{
    if (ring == NULL || mailbox == NULL || consumer == NULL || epoch == 0) {
        return SS_BRIDGE_INVALID;
    }
    ring->head = 0;
    ring->tail = 0;
    *mailbox = (ss_safety_mailbox_t){epoch, epoch};
    *consumer = (ss_safety_consumer_t){.accepted_epoch = epoch};
    return SS_BRIDGE_OK;
}

uint32_t ss_event_ring_free(const ss_event_ring_t *ring)
{
    /* Índices libres: la diferencia sin signo es la ocupación. */
    return SS_EVENT_RING_SIZE - (ring->head - ring->tail);
}

bool ss_bridge_recovering(const ss_bridge_t *bridge)
{
    return bridge != NULL && bridge->pending_epoch != 0;
}

ss_bridge_result_t ss_bridge_request_all_off(ss_bridge_t *bridge,
                                             ss_safety_mailbox_t *mailbox)
{
    if (bridge == NULL || mailbox == NULL || bridge->epoch == 0) return SS_BRIDGE_INVALID;
    if (bridge->pending_epoch != 0) return SS_BRIDGE_OK; /* No sobrescribir. */
    if (bridge->epoch == UINT32_MAX) return SS_BRIDGE_OVERFLOW;
    bridge->pending_epoch = bridge->epoch + 1;
    for (size_t i = 0; i < SS_BRIDGE_NOTES; ++i) {
        bridge->notes[i] = (ss_bridge_slot_t){0};
    }
    bridge->manual_lead = false;
    mailbox->request = bridge->pending_epoch;
    return SS_BRIDGE_OK;
}

static ss_bridge_result_t advance_silent(ss_bridge_t *bridge, uint32_t frames)
{
    if (frames > UINT64_MAX - bridge->next_frame) return SS_BRIDGE_OVERFLOW;
    bridge->next_frame += frames;
    return SS_BRIDGE_OK;
}

ss_bridge_result_t ss_bridge_publish(ss_bridge_t *bridge, uint32_t frames,
                                     ss_event_ring_t *ring, ss_safety_mailbox_t *mailbox,
                                     size_t *published)
{
    if (bridge == NULL || bridge->epoch == 0 || ring == NULL || mailbox == NULL ||
        published == NULL || frames == 0) {
        return SS_BRIDGE_INVALID;
    }
    if (bridge->pending_epoch != 0) {
        if (mailbox->ack != bridge->pending_epoch) {
            ss_bridge_result_t result = advance_silent(bridge, frames);
            if (result == SS_BRIDGE_OK) *published = 0;
            return result;
        }
        /* ACK observado: el audio ya apagó e invalidó el epoch anterior. */
        bridge->epoch = bridge->pending_epoch;
        bridge->pending_epoch = 0;
    }

    ss_bridge_event_t block[SS_BLOCK_EVENTS];
    uint32_t room = ss_event_ring_free(ring);
    size_t count = 0;
    ss_bridge_result_t result = ss_bridge_commit(bridge, frames, block,
        room < SS_BLOCK_EVENTS ? room : SS_BLOCK_EVENTS, &count);
    if (result == SS_BRIDGE_CAPACITY) {
        if (frames > UINT64_MAX - bridge->next_frame) return SS_BRIDGE_OVERFLOW;
        result = ss_bridge_request_all_off(bridge, mailbox);
        if (result != SS_BRIDGE_OK) return result;
        result = advance_silent(bridge, frames);
        if (result == SS_BRIDGE_OK) *published = 0;
        return result;
    }
    if (result != SS_BRIDGE_OK) return result;
    for (size_t i = 0; i < count; ++i) {
        ring->slots[(ring->head + (uint32_t)i) & (SS_EVENT_RING_SIZE - 1)] = block[i];
    }
    ring->head += (uint32_t)count; /* Publicar el índice después del payload. */
    *published = count;
    return SS_BRIDGE_OK;
}

bool ss_safety_begin_block(ss_safety_consumer_t *consumer, ss_safety_mailbox_t *mailbox,
                           ss_event_ring_t *ring, ss_safety_all_off_fn all_off,
                           void *context)
{
    uint32_t request = mailbox->request;
    if (request == mailbox->ack) return false;
    if (all_off != NULL) all_off(context);
    /* Todo lo publicado antes de la petición pertenece al epoch anterior. */
    uint32_t head = ring->head;
    consumer->discarded += head - ring->tail;
    ring->tail = head;
    consumer->accepted_epoch = request;
    ++consumer->all_off_count;
    mailbox->ack = request; /* Sólo después del apagado y la invalidación. */
    return true;
}

size_t ss_safety_take(ss_safety_consumer_t *consumer, ss_event_ring_t *ring,
                      uint64_t end_frame, ss_bridge_event_t *out, size_t capacity)
{
    size_t taken = 0;
    while (ring->tail != ring->head) {
        const ss_bridge_event_t *event = &ring->slots[ring->tail & (SS_EVENT_RING_SIZE - 1)];
        if (event->epoch != consumer->accepted_epoch) {
            ++consumer->discarded;
            ++ring->tail;
            continue;
        }
        if (event->audio_frame >= end_frame || taken == capacity) break;
        out[taken++] = *event;
        ++ring->tail;
    }
    return taken;
}
