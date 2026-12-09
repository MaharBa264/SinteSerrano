/* SPDX-License-Identifier: GPL-3.0-only */
/* M12: saturación con OFF debido, mailbox, ACK tardío, epoch viejo y teclas
 * sostenidas. Modelo de host de un hilo: no mide barreras ni tiempos reales. */
#include "ss_safety.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { \
    if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); exit(EXIT_FAILURE); } \
} while (0)

static unsigned checks;
#define EXPECT(c) do { ++checks; CHECK(c); } while (0)

/* Voces del audio de referencia: identidad exacta (epoch, note_id, layer). */
typedef struct {
    struct { uint64_t id; uint32_t epoch; uint8_t layer; } voice[64];
    size_t count;
    unsigned attacks_after_ack_old_epoch;
    unsigned all_off_calls;
} audio_model_t;

static void all_off(void *context)
{
    audio_model_t *audio = context;
    audio->count = 0; /* Apagado acotado: todas las voces a release. */
    ++audio->all_off_calls;
}

static void apply(audio_model_t *audio, const ss_safety_consumer_t *consumer,
                  const ss_bridge_event_t *events, size_t n)
{
    for (size_t i = 0; i < n; ++i) {
        const ss_bridge_event_t *e = &events[i];
        if (e->epoch != consumer->accepted_epoch) ++audio->attacks_after_ack_old_epoch;
        if (e->kind == SS_BRIDGE_ON) {
            CHECK(audio->count < 64);
            audio->voice[audio->count].id = e->note_id;
            audio->voice[audio->count].epoch = e->epoch;
            audio->voice[audio->count].layer = e->layer_id;
            ++audio->count;
            continue;
        }
        for (size_t v = 0; v < audio->count; ++v) {
            if (audio->voice[v].id == e->note_id && audio->voice[v].epoch == e->epoch &&
                audio->voice[v].layer == e->layer_id) {
                audio->voice[v] = audio->voice[--audio->count];
                break;
            }
        }
    }
}

typedef struct {
    ss_bridge_t bridge;
    ss_event_ring_t ring;
    ss_safety_mailbox_t mailbox;
    ss_safety_consumer_t consumer;
    audio_model_t audio;
    uint64_t audio_frame;
} rig_t;

static void rig_init(rig_t *rig, uint32_t epoch)
{
    const ss_music_tempo_t tempo = {48000, 120000, SS_MUSIC_QUARTER};
    *rig = (rig_t){0};
    EXPECT(ss_bridge_init(&rig->bridge, tempo, 0, 0, epoch) == SS_BRIDGE_OK);
    EXPECT(ss_safety_init(&rig->ring, &rig->mailbox, &rig->consumer, epoch) == SS_BRIDGE_OK);
}

/* El audio procesa un bloque: primero la seguridad, después eventos. */
static void audio_block(rig_t *rig, uint32_t frames)
{
    ss_bridge_event_t out[SS_EVENT_RING_SIZE];
    ss_safety_begin_block(&rig->consumer, &rig->mailbox, &rig->ring, all_off, &rig->audio);
    rig->audio_frame += frames;
    size_t n = ss_safety_take(&rig->consumer, &rig->ring, rig->audio_frame, out,
                              SS_EVENT_RING_SIZE);
    apply(&rig->audio, &rig->consumer, out, n);
}

static uint64_t note(rig_t *rig, uint64_t on, uint64_t off, uint8_t layer)
{
    uint64_t id = 0;
    ss_bridge_note_t n = {on, off, SS_BRIDGE_AUTO, layer, (uint8_t)(48 + layer), 90, 0};
    EXPECT(ss_bridge_submit(&rig->bridge, n, &id) == SS_BRIDGE_OK && id != 0);
    return id;
}

static void ring_basics(void)
{
    rig_t rig;
    rig_init(&rig, 3);
    EXPECT(ss_event_ring_free(&rig.ring) == SS_EVENT_RING_SIZE);
    EXPECT(rig.mailbox.request == 3 && rig.mailbox.ack == 3);
    EXPECT(ss_safety_init(NULL, &rig.mailbox, &rig.consumer, 1) == SS_BRIDGE_INVALID);
    EXPECT(ss_safety_init(&rig.ring, &rig.mailbox, &rig.consumer, 0) == SS_BRIDGE_INVALID);
    size_t published = 9;
    EXPECT(ss_bridge_publish(&rig.bridge, 0, &rig.ring, &rig.mailbox, &published) ==
           SS_BRIDGE_INVALID && published == 9);
    /* Índices libres cerca del wrap de 32 bits. */
    rig.ring.head = rig.ring.tail = UINT32_MAX - 2;
    note(&rig, 0, 1, 0);
    note(&rig, 0, 2, 1);
    EXPECT(ss_bridge_publish(&rig.bridge, 100000, &rig.ring, &rig.mailbox, &published) ==
           SS_BRIDGE_OK && published == 4);
    EXPECT(ss_event_ring_free(&rig.ring) == SS_EVENT_RING_SIZE - 4);
    audio_block(&rig, 100000);
    EXPECT(rig.ring.head == rig.ring.tail && rig.ring.head == 1);
    EXPECT(rig.audio.count == 0 && rig.consumer.discarded == 0);
}

/* El consumidor se atrasa, el anillo se llena y un OFF debido no cabe. */
static void overflow_recovery(void)
{
    rig_t rig;
    size_t published = 0;
    rig_init(&rig, 7);
    /* 16 notas largas: 16 ON en el primer bloque y 16 OFF mucho después. */
    uint64_t first_ids[SS_BRIDGE_NOTES];
    for (uint8_t i = 0; i < SS_BRIDGE_NOTES; ++i) {
        first_ids[i] = note(&rig, 0, 96 * 8, (uint8_t)(i % SS_BRIDGE_LAYER_COUNT));
    }
    EXPECT(ss_bridge_publish(&rig.bridge, 512, &rig.ring, &rig.mailbox, &published) ==
           SS_BRIDGE_OK && published == SS_BRIDGE_NOTES);
    /* El audio aún no consumió: quedan 16 lugares. Más ataques del bloque. */
    EXPECT(ss_bridge_publish(&rig.bridge, 512, &rig.ring, &rig.mailbox, &published) ==
           SS_BRIDGE_OK && published == 0);
    uint32_t tail_before = rig.ring.tail;
    /* Ocupar el lugar restante con eventos que el audio no lee a tiempo:
     * los OFF de las 16 notas (frame 192000) llegan con 16 lugares libres;
     * se agrega una nota más para que el bloque requiera 17. */
    {
        /* El ledger sigue lleno: SUBMIT devuelve CAPACITY sin perder nada. */
        uint64_t id = 0;
        ss_bridge_note_t extra = {96, 97, SS_BRIDGE_AUTO, 5, 70, 80, 0};
        EXPECT(ss_bridge_submit(&rig.bridge, extra, &id) == SS_BRIDGE_CAPACITY && id == 0);
    }
    /* Ocupar 1 lugar más del anillo desde un bloque intermedio. */
    rig.ring.slots[rig.ring.head & (SS_EVENT_RING_SIZE - 1)] = (ss_bridge_event_t){
        .audio_frame = 1024, .note_id = UINT64_MAX, .epoch = 7, .kind = SS_BRIDGE_OFF,
        .layer_id = 5};
    ++rig.ring.head;
    uint64_t frame_before = rig.bridge.next_frame;
    EXPECT(ss_bridge_publish(&rig.bridge, 200000, &rig.ring, &rig.mailbox, &published) ==
           SS_BRIDGE_OK && published == 0);
    /* Se pidió el siguiente epoch y el productor no tocó el índice ajeno. */
    EXPECT(ss_bridge_recovering(&rig.bridge));
    EXPECT(rig.mailbox.request == 8 && rig.mailbox.ack == 7);
    EXPECT(rig.ring.tail == tail_before && rig.bridge.epoch == 7);
    EXPECT(rig.bridge.next_frame == frame_before + 200000);
    /* Publicaciones normales detenidas mientras el ACK no llega. */
    uint64_t id = 0;
    ss_bridge_note_t later = {2000, 2100, SS_BRIDGE_AUTO, 3, 40, 100, 0};
    EXPECT(ss_bridge_submit(&rig.bridge, later, &id) == SS_BRIDGE_BUSY && id == 0);
    EXPECT(ss_bridge_manual_on(&rig.bridge, 64, 100, &id) == SS_BRIDGE_BUSY && id == 0);
    /* ACK tardío: varios bloques del productor sin publicar ni repetir pedido. */
    for (int i = 0; i < 3; ++i) {
        EXPECT(ss_bridge_publish(&rig.bridge, 64, &rig.ring, &rig.mailbox, &published) ==
               SS_BRIDGE_OK && published == 0);
        EXPECT(ss_bridge_request_all_off(&rig.bridge, &rig.mailbox) == SS_BRIDGE_OK);
        EXPECT(rig.mailbox.request == 8 && rig.bridge.pending_epoch == 8);
    }
    /* El audio aplica ALL_OFF con el anillo lleno y luego publica ACK. */
    EXPECT(ss_event_ring_free(&rig.ring) == SS_EVENT_RING_SIZE - SS_BRIDGE_NOTES - 1);
    audio_block(&rig, 64);
    EXPECT(rig.audio.all_off_calls == 1 && rig.consumer.all_off_count == 1);
    EXPECT(rig.mailbox.ack == 8 && rig.consumer.accepted_epoch == 8);
    EXPECT(rig.audio.count == 0);
    EXPECT(rig.consumer.discarded == SS_BRIDGE_NOTES + 1);
    EXPECT(ss_event_ring_free(&rig.ring) == SS_EVENT_RING_SIZE);
    /* El productor observa el ACK y empieza el epoch nuevo con ledger vacío. */
    uint64_t start = rig.bridge.next_frame;
    EXPECT(ss_bridge_publish(&rig.bridge, 64, &rig.ring, &rig.mailbox, &published) ==
           SS_BRIDGE_OK && published == 0);
    EXPECT(!ss_bridge_recovering(&rig.bridge) && rig.bridge.epoch == 8);
    for (size_t i = 0; i < SS_BRIDGE_NOTES; ++i) EXPECT(rig.bridge.notes[i].id == 0);
    /* Un OFF del epoch viejo es una operación sin efecto. */
    EXPECT(ss_bridge_manual_off(&rig.bridge, 7, first_ids[3]) == SS_BRIDGE_OK);
    uint64_t on_tick = 0;
    EXPECT(start + 64 == rig.bridge.next_frame);
    /* El audio se pone al día; una nota nueva usa identidad y epoch nuevos. */
    rig.audio_frame = rig.bridge.next_frame;
    for (on_tick = 0; ; ++on_tick) {
        uint64_t f = 0;
        EXPECT(ss_bridge_frame(&rig.bridge, on_tick, &f) == SS_BRIDGE_OK);
        if (f >= rig.bridge.next_frame) break;
    }
    uint64_t fresh = note(&rig, on_tick, on_tick + 1, 2);
    EXPECT(fresh > first_ids[SS_BRIDGE_NOTES - 1]);
    for (int i = 0; i < 200 && rig.audio.count == 0; ++i) {
        EXPECT(ss_bridge_publish(&rig.bridge, 64, &rig.ring, &rig.mailbox, &published) ==
               SS_BRIDGE_OK);
        audio_block(&rig, 64);
    }
    EXPECT(rig.audio.count == 1 && rig.audio.voice[0].epoch == 8 &&
           rig.audio.voice[0].id == fresh);
    EXPECT(rig.audio.attacks_after_ack_old_epoch == 0);
}

/* Un evento viejo que aparece después del ACK nunca vuelve a atacar. */
static void old_epoch_after_ack(void)
{
    rig_t rig;
    rig_init(&rig, 1);
    EXPECT(ss_bridge_request_all_off(&rig.bridge, &rig.mailbox) == SS_BRIDGE_OK);
    audio_block(&rig, 32);
    EXPECT(rig.mailbox.ack == 2);
    rig.ring.slots[rig.ring.head & (SS_EVENT_RING_SIZE - 1)] = (ss_bridge_event_t){
        .audio_frame = 40, .note_id = 1, .epoch = 1, .kind = SS_BRIDGE_ON,
        .layer_id = 0, .velocity = 100};
    ++rig.ring.head;
    uint64_t discarded = rig.consumer.discarded;
    audio_block(&rig, 32);
    EXPECT(rig.audio.count == 0 && rig.consumer.discarded == discarded + 1);
    EXPECT(rig.audio.attacks_after_ack_old_epoch == 0);
}

/* Tecla sostenida al desbordar: no reataca sola; key-up viejo no tiene efecto. */
static void held_key(void)
{
    rig_t rig;
    size_t published = 0;
    uint64_t held = 0, again = 0;
    rig_init(&rig, 5);
    EXPECT(ss_bridge_manual_on(&rig.bridge, 62, 100, &held) == SS_BRIDGE_OK);
    EXPECT(ss_bridge_publish(&rig.bridge, 64, &rig.ring, &rig.mailbox, &published) ==
           SS_BRIDGE_OK && published == 1);
    audio_block(&rig, 64);
    EXPECT(rig.audio.count == 1);
    EXPECT(ss_bridge_request_all_off(&rig.bridge, &rig.mailbox) == SS_BRIDGE_OK);
    EXPECT(!rig.bridge.manual_lead);
    EXPECT(ss_bridge_publish(&rig.bridge, 64, &rig.ring, &rig.mailbox, &published) ==
           SS_BRIDGE_OK && published == 0);
    audio_block(&rig, 64);
    EXPECT(rig.audio.count == 0 && rig.mailbox.ack == 6);
    for (int i = 0; i < 8; ++i) {
        EXPECT(ss_bridge_publish(&rig.bridge, 64, &rig.ring, &rig.mailbox, &published) ==
               SS_BRIDGE_OK && published == 0);
        audio_block(&rig, 64);
    }
    EXPECT(rig.audio.count == 0 && rig.bridge.epoch == 6);
    EXPECT(ss_bridge_manual_off(&rig.bridge, 5, held) == SS_BRIDGE_OK);
    /* Una pulsación nueva sí suena, con identidad y epoch nuevos. */
    EXPECT(ss_bridge_manual_on(&rig.bridge, 62, 100, &again) == SS_BRIDGE_OK && again > held);
    EXPECT(ss_bridge_publish(&rig.bridge, 64, &rig.ring, &rig.mailbox, &published) ==
           SS_BRIDGE_OK && published == 1);
    audio_block(&rig, 64);
    EXPECT(rig.audio.count == 1 && rig.audio.voice[0].epoch == 6 &&
           rig.audio.voice[0].id == again);
    EXPECT(ss_bridge_manual_off(&rig.bridge, 6, again) == SS_BRIDGE_OK);
    EXPECT(ss_bridge_publish(&rig.bridge, 64, &rig.ring, &rig.mailbox, &published) ==
           SS_BRIDGE_OK && published == 1);
    audio_block(&rig, 64);
    EXPECT(rig.audio.count == 0);
}

/* Epoch agotado: error observable, sin pedido ni corrupción del estado. */
static void epoch_exhausted(void)
{
    rig_t rig;
    rig_init(&rig, UINT32_MAX);
    note(&rig, 0, 1, 0);
    ss_bridge_t before = rig.bridge;
    ss_safety_mailbox_t mailbox = rig.mailbox;
    EXPECT(ss_bridge_request_all_off(&rig.bridge, &rig.mailbox) == SS_BRIDGE_OVERFLOW);
    EXPECT(rig.mailbox.request == mailbox.request && rig.mailbox.ack == mailbox.ack);
    EXPECT(rig.bridge.pending_epoch == 0 && rig.bridge.notes[0].id == before.notes[0].id);
    /* Con anillo sin lugar el publicador tampoco inventa un epoch. */
    rig.ring.head = rig.ring.tail + SS_EVENT_RING_SIZE;
    size_t published = 77;
    EXPECT(ss_bridge_publish(&rig.bridge, 100000, &rig.ring, &rig.mailbox, &published) ==
           SS_BRIDGE_OVERFLOW && published == 77);
    EXPECT(rig.bridge.next_frame == before.next_frame);
    EXPECT(ss_bridge_request_all_off(NULL, &rig.mailbox) == SS_BRIDGE_INVALID);
}

/* La articulación viaja con la nota hasta el audio, en ON y OFF. */
static void articulation_travels(void)
{
    rig_t rig;
    size_t published = 0;
    uint64_t id = 0;
    ss_bridge_event_t out[4];
    rig_init(&rig, 1);
    ss_bridge_note_t n = {0, 1, SS_BRIDGE_AUTO, 3, 36, 110, 5};
    EXPECT(ss_bridge_submit(&rig.bridge, n, &id) == SS_BRIDGE_OK);
    EXPECT(ss_bridge_publish(&rig.bridge, 1000, &rig.ring, &rig.mailbox, &published) ==
           SS_BRIDGE_OK && published == 2);
    EXPECT(ss_safety_take(&rig.consumer, &rig.ring, 1000, out, 4) == 2);
    EXPECT(out[0].articulation == 5 && out[1].articulation == 5);
    EXPECT(out[0].kind == SS_BRIDGE_ON && out[1].kind == SS_BRIDGE_OFF);
}

int main(void)
{
    articulation_travels();
    ring_basics();
    overflow_recovery();
    old_epoch_after_ack();
    held_key();
    epoch_exhausted();
    printf("safety: M12 ALL_OFF/ACK, anillo lleno, ACK tardío, epoch viejo y teclas "
           "sostenidas verificados (%u checks)\n", checks);
    printf("safety: anillo %zu B, mailbox %zu B, consumidor %zu B, bridge %zu B (host)\n",
           sizeof(ss_event_ring_t), sizeof(ss_safety_mailbox_t),
           sizeof(ss_safety_consumer_t), sizeof(ss_bridge_t));
    return 0;
}
