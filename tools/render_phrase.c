/* SPDX-License-Identifier: GPL-3.0-only */
#include "sample_voice.h"
#include "ss_bridge.h"
#include "ss_music_phrase.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

enum { RATE = 24000, BLOCK = 256, SOURCE_FRAMES = 4800, RELEASE_FRAMES = 960 };

#define CHECK(c) do { \
    if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); exit(EXIT_FAILURE); } \
} while (0)

static void write_le(FILE *file, uint32_t value, unsigned count)
{
    for (unsigned i = 0; i < count; ++i) {
        CHECK(fputc((int)(value & 255u), file) != EOF);
        value >>= 8;
    }
}

static void write_tag(FILE *file, const char *tag)
{
    CHECK(fwrite(tag, 1, 4, file) == 4);
}

static void wave_header(FILE *file, uint32_t frames)
{
    CHECK(frames <= (UINT32_MAX - 36) / 2u);
    write_tag(file, "RIFF");
    write_le(file, 36 + frames * 2, 4);
    write_tag(file, "WAVE");
    write_tag(file, "fmt ");
    write_le(file, 16, 4);              /* Tamaño fmt PCM. */
    write_le(file, 1, 2);               /* PCM entero. */
    write_le(file, 1, 2);               /* Mono. */
    write_le(file, RATE, 4);
    write_le(file, RATE * 2, 4);
    write_le(file, 2, 2);
    write_le(file, 16, 2);
    write_tag(file, "data");
    write_le(file, frames * 2, 4);
}

static void program(ss_bridge_t *bridge, const ss_music_phrase_note_t *notes,
                    uint32_t count, uint64_t start, ss_bridge_origin_t origin)
{
    for (uint32_t i = 0; i < count; ++i) {
        uint64_t on = start + notes[i].offset_ticks;
        ss_bridge_note_t note = {
            .on_tick = on, .off_tick = on + notes[i].gate_ticks,
            .origin = origin, .layer_id = 4, .pitch_midi = notes[i].pitch_midi,
            .velocity = notes[i].velocity
        };
        uint64_t id;
        CHECK(ss_bridge_submit(bridge, note, &id) == SS_BRIDGE_OK);
    }
}

static void prepare_notes(ss_bridge_t *bridge)
{
    const ss_music_tempo_t tempo = {RATE, 120000, SS_MUSIC_QUARTER};
    const ss_music_phrase_note_t played[] = {
        {.input_id = 1, .offset_ticks = 0, .gate_ticks = 60, .pitch_midi = 57, .velocity = 100},
        {.input_id = 2, .offset_ticks = 72, .gate_ticks = 36, .pitch_midi = 60, .velocity = 82},
        {.input_id = 3, .offset_ticks = 144, .gate_ticks = 48, .pitch_midi = 64, .velocity = 91}
    };
    ss_music_scale_snapshot_t scale;
    ss_music_motif_t motif;
    ss_music_response_t response;
    CHECK(ss_music_scale_init(&scale, SS_MUSIC_AEOLIAN, 57, 1) == SS_MUSIC_OK);
    CHECK(ss_music_motif_capture(&motif, 1, &scale, played, 3, 240) == SS_MUSIC_OK);
    CHECK(ss_music_phrase_respond(&response, &motif, 17) == SS_MUSIC_OK);
    CHECK(ss_bridge_init(bridge, tempo, 0, 0, 1) == SS_BRIDGE_OK);
    program(bridge, motif.notes, motif.count, 0, SS_BRIDGE_MANUAL);
    program(bridge, response.notes, response.count, 288, SS_BRIDGE_AUTO);
}

static void fill_source(int16_t *pcm)
{
    /* Material original. Once ciclos de La3 en 1200 frames. */
    const double tau = 6.2831853071795864769;
    for (uint32_t i = 0; i < SOURCE_FRAMES; ++i) {
        double phase = tau * (i % 1200u) * 11.0 / 1200.0;
        double wave = 0.55 * sin(phase) + 0.23 * sin(2 * phase) + 0.11 * sin(3 * phase);
        pcm[i] = (int16_t)lround(wave * 32767);
    }
}

static void render_frames(FILE *file, ss_sample_voice_t *voice, uint64_t from,
                          uint32_t count, float *peak)
{
    if (count == 0) return;
    float block[BLOCK] = {0};
    if (voice->cursor.active) {
        uint32_t rendered;
        ss_audio_result_t result = ss_sample_voice_render(voice, block, count, &rendered);
        CHECK(result == SS_AUDIO_OK || result == SS_AUDIO_END);
        CHECK(rendered <= count);
    }
    for (uint32_t i = 0; i < count; ++i) {
        float magnitude = fabsf(block[i]);
        CHECK(isfinite(magnitude) && magnitude <= 1.0f);
        /* Pausa posterior al motivo y descanso tras la respuesta. */
        if ((from + i >= 38000 && from + i < 46000) || from + i >= 90000) {
            CHECK(magnitude == 0.0f);
        }
        if (magnitude > *peak) *peak = magnitude;
        int16_t sample = (int16_t)lroundf(block[i] * 32767.0f);
        write_le(file, (uint16_t)sample, 2);
    }
}

static void render(FILE *file, ss_bridge_t *bridge, const ss_pcm_source_t *source)
{
    /* El cambio se aplica después de comprometer el ataque y antes de su gate. */
    const uint32_t total = 106334;
    ss_sample_voice_t voice = {0};
    uint64_t voice_id = 0;
    unsigned ons = 0, offs = 0;
    float peak = 0.0f;
    bool changed = false;
    wave_header(file, total);

    while (bridge->next_frame < total) {
        uint64_t first = bridge->next_frame;
        if (first >= BLOCK && !changed) {
            uint64_t previous;
            CHECK(ss_bridge_frame(bridge, 60, &previous) == SS_BRIDGE_OK && previous == 7500);
            CHECK(ss_bridge_tempo(bridge, 48, 90000, SS_MUSIC_QUARTER) == SS_BRIDGE_OK);
            changed = true;
        }
        uint32_t count = (uint32_t)(total - first);
        if (count > BLOCK) count = BLOCK;
        ss_bridge_event_t events[12];
        size_t written;
        CHECK(ss_bridge_commit(bridge, count, events, 12, &written) == SS_BRIDGE_OK);
        uint64_t position = first;
        for (size_t i = 0; i < written; ++i) {
            const ss_bridge_event_t *event = &events[i];
            CHECK(event->epoch == 1 && event->layer_id == 4);
            render_frames(file, &voice, position, (uint32_t)(event->audio_frame - position), &peak);
            position = event->audio_frame;
            if (event->kind == SS_BRIDGE_ON) {
                CHECK(!voice.cursor.active);
                const ss_sample_pitch_t pitch = {.tonal = 1, .root_midi = 57, .target_midi = event->pitch_midi};
                const ss_sample_voice_config_t config = {
                    .loop = {1, 1200, SOURCE_FRAMES, 1200},
                    .attack_frames = 160,
                    .release_frames = RELEASE_FRAMES,
                    .gain = (float)event->velocity / 127.0f
                };
                CHECK(ss_sample_voice_prepare(&voice, source, RATE, &pitch, &config) == SS_AUDIO_OK);
                voice_id = event->note_id;
                ++ons;
            } else {
                CHECK(voice_id == event->note_id);
                CHECK(ss_sample_voice_note_off(&voice) == SS_AUDIO_OK);
                if (offs == 0) CHECK(position == 8000);
                ++offs;
            }
        }
        render_frames(file, &voice, position, (uint32_t)(first + count - position), &peak);
    }
    CHECK(ons == 6 && offs == 6 && !voice.cursor.active && peak > 0.1f);
    printf("preview: %u frames PCM16 mono a %u Hz, %u ataques y %u apagados, pico %.4f\n",
           total, (unsigned)RATE, ons, offs, (double)peak);
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "Uso: %s salida.wav\n", argv[0]);
        return EXIT_FAILURE;
    }
    ss_bridge_t bridge;
    int16_t pcm[SOURCE_FRAMES];
    fill_source(pcm);
    ss_pcm_source_t source;
    CHECK(ss_pcm_source_init(&source, pcm, SOURCE_FRAMES, RATE) == SS_AUDIO_OK);
    prepare_notes(&bridge);
    FILE *file = fopen(argv[1], "wb");
    CHECK(file != NULL);
    render(file, &bridge, &source);
    CHECK(fclose(file) == 0);
    return EXIT_SUCCESS;
}
