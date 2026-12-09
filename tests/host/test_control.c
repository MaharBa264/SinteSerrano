/* SPDX-License-Identifier: GPL-3.0-only */
/* Entrada de UI -> sesión manual -> bridge -> anillo -> audio de referencia.
 * Modelo de host de un hilo; no mide latencia física ni barreras. */
#include "ss_control.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { \
    if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); exit(EXIT_FAILURE); } \
} while (0)

static unsigned checks;
#define EXPECT(c) do { ++checks; CHECK(c); } while (0)

enum { FRAMES_PER_TICK = 250 }; /* 48000 Hz, negra 120: 250 frames por tick. */

typedef struct {
    ss_bridge_t bridge;
    ss_event_ring_t ring;
    ss_safety_mailbox_t mailbox;
    ss_safety_consumer_t consumer;
    ss_control_queue_t queue;
    ss_control_owner_t owner;
    ss_control_report_t report;
    struct { uint64_t id; uint32_t epoch; uint8_t pitch; } voice[32];
    size_t voices;
    uint8_t last_on_pitch;
    unsigned ons, offs, all_offs, foreign;
    uint64_t tick;
    uint64_t audio_frame;
} rig_t;

static void all_off(void *context)
{
    rig_t *rig = context;
    rig->voices = 0;
    ++rig->all_offs;
}

static void rig_init(rig_t *rig, ss_music_scale_id_t id, uint8_t root)
{
    const ss_music_tempo_t tempo = {48000, 120000, SS_MUSIC_QUARTER};
    ss_music_scale_snapshot_t scale;
    *rig = (rig_t){0};
    EXPECT(ss_bridge_init(&rig->bridge, tempo, 0, 0, 1) == SS_BRIDGE_OK);
    EXPECT(ss_safety_init(&rig->ring, &rig->mailbox, &rig->consumer, 1) == SS_BRIDGE_OK);
    EXPECT(ss_music_scale_init(&scale, id, root, 1) == SS_MUSIC_OK);
    EXPECT(ss_control_owner_init(&rig->owner, &rig->bridge, &scale, 0) == SS_BRIDGE_OK);
    ss_control_queue_init(&rig->queue);
}

/* Un tick: el dueño drena la UI y publica; el audio procesa su bloque. */
static void step(rig_t *rig)
{
    size_t published = 0;
    ss_bridge_event_t out[SS_EVENT_RING_SIZE];
    EXPECT(ss_control_drain(&rig->owner, &rig->queue, &rig->bridge, &rig->mailbox,
                            rig->tick, &rig->report) == SS_BRIDGE_OK);
    EXPECT(ss_bridge_publish(&rig->bridge, FRAMES_PER_TICK, &rig->ring, &rig->mailbox,
                             &published) == SS_BRIDGE_OK);
    ss_safety_begin_block(&rig->consumer, &rig->mailbox, &rig->ring, all_off, rig);
    rig->audio_frame += FRAMES_PER_TICK;
    size_t n = ss_safety_take(&rig->consumer, &rig->ring, rig->audio_frame, out,
                              SS_EVENT_RING_SIZE);
    for (size_t i = 0; i < n; ++i) {
        if (out[i].epoch != rig->consumer.accepted_epoch) ++rig->foreign;
        if (out[i].kind == SS_BRIDGE_ON) {
            EXPECT(out[i].origin == SS_BRIDGE_MANUAL && out[i].layer_id == SS_BRIDGE_LEAD);
            rig->voice[rig->voices].id = out[i].note_id;
            rig->voice[rig->voices].epoch = out[i].epoch;
            rig->voice[rig->voices].pitch = out[i].pitch_midi;
            ++rig->voices;
            rig->last_on_pitch = out[i].pitch_midi;
            ++rig->ons;
            continue;
        }
        ++rig->offs;
        for (size_t v = 0; v < rig->voices; ++v) {
            if (rig->voice[v].id == out[i].note_id && rig->voice[v].epoch == out[i].epoch) {
                rig->voice[v] = rig->voice[--rig->voices];
                break;
            }
        }
    }
    ++rig->tick;
}

static void steps(rig_t *rig, unsigned n)
{
    while (n-- > 0) step(rig);
}

static void push(rig_t *rig, ss_control_kind_t kind, uint8_t key)
{
    ss_control_command_t c = {.tick = rig->tick, .kind = kind, .key = key, .velocity = 100};
    EXPECT(ss_control_push(&rig->queue, c) == SS_BRIDGE_OK);
}

static void key_roles(void)
{
    ss_control_role_t role;
    int32_t white = -99;
    uint8_t fx = 99;
    static const struct { uint8_t key; ss_control_role_t role; int32_t value; } cases[] = {
        {0, SS_CONTROL_NOTE, 0}, {1, SS_CONTROL_FX, 0}, {2, SS_CONTROL_NOTE, 1},
        {3, SS_CONTROL_FX, 1}, {4, SS_CONTROL_NOTE, 2}, {5, SS_CONTROL_NOTE, 3},
        {6, SS_CONTROL_FX, 2}, {10, SS_CONTROL_FX, 4}, {11, SS_CONTROL_NOTE, 6},
        {12, SS_CONTROL_NOTE, 7}, {24, SS_CONTROL_NOTE, 14}, {31, SS_CONTROL_NOTE, 18},
    };
    for (size_t i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        EXPECT(ss_control_key_role(cases[i].key, &role, &white, &fx) == SS_BRIDGE_OK);
        EXPECT(role == cases[i].role);
        EXPECT((role == SS_CONTROL_NOTE ? white : fx) == cases[i].value);
    }
    /* Exhaustivo: 7 blancas y 5 negras por octava, sin solapamiento. */
    unsigned whites = 0, blacks = 0;
    for (uint8_t key = 0; key < SS_CONTROL_KEYS; ++key) {
        EXPECT(ss_control_key_role(key, &role, &white, &fx) == SS_BRIDGE_OK);
        if (role == SS_CONTROL_NOTE) ++whites; else { ++blacks; EXPECT(fx < SS_CONTROL_FX_KEYS); }
    }
    EXPECT(whites == 19 && blacks == 13);
    EXPECT(ss_control_key_role(SS_CONTROL_KEYS, &role, &white, &fx) == SS_BRIDGE_RANGE);
    EXPECT(ss_control_key_role(0, NULL, &white, &fx) == SS_BRIDGE_INVALID);
}

/* Blancas en escala, negras como efectos y una frase que cierra como tema. */
static void phrase_from_keys(void)
{
    rig_t rig;
    static const uint8_t keys[3] = {0, 4, 7};
    static const uint8_t pitch[3] = {60, 64, 67};
    rig_init(&rig, SS_MUSIC_IONIAN, 60);
    steps(&rig, 2);
    for (size_t i = 0; i < 3; ++i) {
        push(&rig, SS_CONTROL_KEY_DOWN, keys[i]);
        steps(&rig, 1);
        EXPECT(rig.voices == 1 && rig.last_on_pitch == pitch[i]);
        steps(&rig, 20);
        push(&rig, SS_CONTROL_KEY_UP, keys[i]);
        steps(&rig, 1);
        EXPECT(rig.voices == 0);
        steps(&rig, 12);
    }
    push(&rig, SS_CONTROL_KEY_DOWN, 1);
    push(&rig, SS_CONTROL_KEY_DOWN, 3);
    steps(&rig, 1);
    EXPECT(rig.report.fx_down == 2 && rig.report.fx_held_mask == 0x3 && rig.voices == 0);
    push(&rig, SS_CONTROL_KEY_UP, 1);
    steps(&rig, 1);
    EXPECT(rig.report.fx_up == 1 && rig.report.fx_held_mask == 0x2);
    EXPECT(rig.report.motifs == 0);
    steps(&rig, SS_MUSIC_LIVE_CLOSE_TICKS + 2);
    EXPECT(rig.report.motifs == 1 && rig.report.last_motif_id != 0);
    EXPECT(rig.ons == 3 && rig.offs == 3 && rig.report.notes_on == 3);
    EXPECT(rig.report.rejected == 0 && rig.report.invalid == 0 && rig.foreign == 0);
}

/* La cola nunca pierde un KEY_UP de una tecla sostenida. */
static void queue_reservation(void)
{
    ss_control_queue_t queue;
    ss_control_queue_init(&queue);
    unsigned admitted = 0;
    for (uint8_t key = 0; key < 12; ++key) {
        ss_control_command_t down = {.kind = SS_CONTROL_KEY_DOWN, .key = key, .velocity = 90};
        ss_bridge_result_t r = ss_control_push(&queue, down);
        EXPECT(r == SS_BRIDGE_OK || r == SS_BRIDGE_CAPACITY);
        if (r == SS_BRIDGE_OK) ++admitted;
    }
    /* Ocho DOWN y sus ocho UP reservados llenan la cola. */
    EXPECT(admitted == 8);
    ss_control_command_t panic = {.kind = SS_CONTROL_PANIC};
    EXPECT(ss_control_push(&queue, panic) == SS_BRIDGE_CAPACITY);
    for (uint8_t key = 0; key < 12; ++key) {
        ss_control_command_t up = {.kind = SS_CONTROL_KEY_UP, .key = key};
        EXPECT(ss_control_push(&queue, up) == SS_BRIDGE_OK);
    }
    EXPECT(queue.head - queue.tail == SS_CONTROL_QUEUE_SIZE && queue.held_mask == 0);
    ss_control_command_t bad = {.kind = SS_CONTROL_KEY_DOWN, .key = 40, .velocity = 1};
    EXPECT(ss_control_push(&queue, bad) == SS_BRIDGE_RANGE);
    bad.key = 0;
    bad.velocity = 0;
    EXPECT(ss_control_push(&queue, bad) == SS_BRIDGE_RANGE);
    EXPECT(ss_control_push(NULL, bad) == SS_BRIDGE_INVALID);
    /* DOWN repetido sin soltar no ocupa lugar. */
    ss_control_queue_init(&queue);
    ss_control_command_t down = {.kind = SS_CONTROL_KEY_DOWN, .key = 2, .velocity = 90};
    EXPECT(ss_control_push(&queue, down) == SS_BRIDGE_OK);
    EXPECT(ss_control_push(&queue, down) == SS_BRIDGE_OK);
    EXPECT(queue.head == 1);
}

/* Pánico con tecla sostenida: apaga, no reataca y la sesión se renueva. */
static void panic_with_held_key(void)
{
    rig_t rig;
    rig_init(&rig, SS_MUSIC_IONIAN, 60);
    push(&rig, SS_CONTROL_KEY_DOWN, 2);
    steps(&rig, 1);
    EXPECT(rig.voices == 1 && rig.last_on_pitch == 62);
    push(&rig, SS_CONTROL_PANIC, 0);
    steps(&rig, 1);
    EXPECT(rig.all_offs == 1 && rig.voices == 0 && rig.mailbox.ack == 2);
    steps(&rig, 3);
    EXPECT(rig.bridge.epoch == 2 && rig.owner.session_ready && rig.report.session_resets == 1);
    push(&rig, SS_CONTROL_KEY_UP, 2);
    steps(&rig, 5);
    EXPECT(rig.voices == 0 && rig.ons == 1);
    push(&rig, SS_CONTROL_KEY_DOWN, 2);
    steps(&rig, 1);
    EXPECT(rig.voices == 1 && rig.voice[0].epoch == 2 && rig.ons == 2);
    push(&rig, SS_CONTROL_KEY_UP, 2);
    steps(&rig, 1);
    EXPECT(rig.voices == 0 && rig.foreign == 0);
}

/* Cambio de escala durante la frase: diferido hasta cerrarla (M07). */
static void deferred_scale(void)
{
    rig_t rig;
    rig_init(&rig, SS_MUSIC_IONIAN, 60);
    push(&rig, SS_CONTROL_KEY_DOWN, 0);
    steps(&rig, 1);
    EXPECT(rig.last_on_pitch == 60);
    ss_control_command_t minor = {.tick = rig.tick, .kind = SS_CONTROL_SCALE,
                                  .scale_id = SS_MUSIC_AEOLIAN, .root_midi = 57};
    EXPECT(ss_control_push(&rig.queue, minor) == SS_BRIDGE_OK);
    steps(&rig, 4);
    push(&rig, SS_CONTROL_KEY_UP, 0);
    push(&rig, SS_CONTROL_KEY_DOWN, 2);
    steps(&rig, 1);
    EXPECT(rig.last_on_pitch == 62); /* Re de la frase en Do mayor. */
    push(&rig, SS_CONTROL_KEY_UP, 2);
    steps(&rig, SS_MUSIC_LIVE_CLOSE_TICKS + 2);
    push(&rig, SS_CONTROL_KEY_DOWN, 2);
    steps(&rig, 1);
    EXPECT(rig.last_on_pitch == 59); /* Si, segundo grado de La menor. */
    push(&rig, SS_CONTROL_KEY_UP, 2);
    ss_control_command_t bad = {.tick = rig.tick, .kind = SS_CONTROL_SCALE,
                                .scale_id = 77, .root_midi = 60};
    EXPECT(ss_control_push(&rig.queue, bad) == SS_BRIDGE_OK);
    steps(&rig, 1);
    EXPECT(rig.report.invalid == 1 && rig.owner.scale.scale_id == SS_MUSIC_AEOLIAN);
}

/* Overflow del anillo: el epoch cambia sin pánico y la sesión se renueva. */
static void overflow_resets_session(void)
{
    rig_t rig;
    rig_init(&rig, SS_MUSIC_IONIAN, 60);
    push(&rig, SS_CONTROL_KEY_DOWN, 0);
    steps(&rig, 1);
    /* El audio se atrasa: el anillo queda sin lugar para el próximo OFF. */
    rig.ring.head = rig.ring.tail + SS_EVENT_RING_SIZE;
    for (size_t i = 0; i < SS_EVENT_RING_SIZE; ++i) {
        rig.ring.slots[i] = (ss_bridge_event_t){.epoch = 1, .note_id = UINT64_MAX,
                                                .kind = SS_BRIDGE_OFF, .audio_frame = 0};
    }
    push(&rig, SS_CONTROL_KEY_UP, 0);
    steps(&rig, 1);
    EXPECT(rig.all_offs == 1 && rig.voices == 0);
    steps(&rig, 2);
    EXPECT(rig.bridge.epoch == 2 && rig.owner.session_ready && rig.report.session_resets == 1);
    push(&rig, SS_CONTROL_KEY_DOWN, 4);
    steps(&rig, 1);
    EXPECT(rig.voices == 1 && rig.last_on_pitch == 64 && rig.voice[0].epoch == 2);
    EXPECT(rig.foreign == 0);
}

int main(void)
{
    key_roles();
    phrase_from_keys();
    queue_reservation();
    panic_with_held_key();
    deferred_scale();
    overflow_resets_session();
    printf("control: teclado en escala, negras FX, cola con KEY_UP reservado, pánico, "
           "escala diferida y overflow verificados (%u checks)\n", checks);
    printf("control: cola %zu B, dueño %zu B (host)\n",
           sizeof(ss_control_queue_t), sizeof(ss_control_owner_t));
    return 0;
}
