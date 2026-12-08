/* SPDX-License-Identifier: GPL-3.0-only */
#include "sample_cursor.h"
#include "ss_music_clock.h"
#include "ss_music_scale.h"

#include <stdio.h>
#include <stdlib.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

enum { BLOCK_FRAMES = 256 };

static void check_lane(ss_music_meter_t meter, int32_t degree,
                       uint32_t expected_frames, const uint64_t *expected_attacks,
                       size_t expected_count)
{
    const int16_t pcm[] = {16384, 16384, 16384, 16384};
    const ss_music_tempo_t tempo = {48000, 120000, SS_MUSIC_QUARTER};
    ss_music_clock_t clock;
    ss_music_scale_snapshot_t scale;
    ss_pcm_source_t source;
    uint8_t pitch_midi;
    size_t attack_count = 0;

    CHECK(ss_music_clock_init(&clock, &tempo, 0, 37) == SS_MUSIC_OK);
    CHECK(ss_music_scale_init(&scale, SS_MUSIC_LYDIAN, 60, 1) == SS_MUSIC_OK);
    CHECK(ss_music_scale_map_white(&scale, degree, &pitch_midi) == SS_MUSIC_OK);
    CHECK(ss_pcm_source_init(&source, pcm, 4, 24000) == SS_AUDIO_OK);

    for (uint64_t tick = 0; tick < 288; ++tick) {
        ss_music_metric_position_t metric;
        CHECK(ss_music_metric_at(meter, 0, tick, &metric) == SS_MUSIC_OK);
        if (!metric.is_accent)
            continue;

        uint64_t onset;
        CHECK(ss_music_clock_frame_at(&clock, tick, &onset) == SS_MUSIC_OK);
        CHECK(attack_count < expected_count);
        CHECK(onset == expected_attacks[attack_count]);
        ++attack_count;

        const ss_sample_pitch_t pitch = {.tonal = 1, .root_midi = 60, .target_midi = pitch_midi};
        ss_sample_cursor_t cursor;
        float block[BLOCK_FRAMES] = {0};
        uint32_t rendered;
        const uint32_t offset = (uint32_t)(onset % BLOCK_FRAMES);
        CHECK(offset + expected_frames < BLOCK_FRAMES);
        CHECK(ss_sample_cursor_prepare(&cursor, &source, tempo.sample_rate_hz, &pitch) == SS_AUDIO_OK);
        CHECK(ss_sample_cursor_render(&cursor, &block[offset], BLOCK_FRAMES - offset, &rendered) == SS_AUDIO_END);
        CHECK(rendered == expected_frames);
        for (uint32_t i = 0; i < BLOCK_FRAMES; ++i)
            CHECK(block[i] == (i >= offset && i < offset + expected_frames ? 0.5f : 0.0f));
    }
    CHECK(attack_count == expected_count);
}

int main(void)
{
    const uint64_t attacks_3_4[] = {37, 24037, 48037};
    const uint64_t attacks_6_8[] = {37, 36037};
    check_lane(SS_MUSIC_3_4, 0, 8, attacks_3_4, 3);
    check_lane(SS_MUSIC_6_8, 7, 4, attacks_6_8, 2);
    puts("core: acentos de 3/4 y 6/8, mapeo por grado y PCM 24->48 kHz correctos");
    return 0;
}
