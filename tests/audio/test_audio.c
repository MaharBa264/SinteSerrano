/* SPDX-License-Identifier: GPL-3.0-only */
#include "pcm_source.h"
#include "sample_cursor.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static unsigned assertions;
static unsigned failures;
static unsigned groups;

#define CHECK(c) do { ++assertions; if (!(c)) { \
    ++failures; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
} } while (0)
#define REQUIRE(c) do { ++assertions; if (!(c)) { \
    ++failures; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
    return; \
} } while (0)

static ss_sample_pitch_t neutral(void)
{
    ss_sample_pitch_t p = {1, 69, 69, 0, 0, 0};
    return p;
}

static void source_samples(void)
{
    const int16_t pcm[] = {-32768, 0, 32767};
    ss_pcm_source_t s;
    float value = 9.0f;
    REQUIRE(ss_pcm_source_init(&s, pcm, 3, 22050) == SS_AUDIO_OK);
    CHECK(s.data == pcm);
    CHECK(ss_pcm_read(&s, 0, &value) == SS_AUDIO_OK && value == -1.0f);
    CHECK(ss_pcm_read(&s, 2, &value) == SS_AUDIO_OK);
    CHECK(value == 32767.0f / 32768.0f);
    CHECK(ss_pcm_linear(&s, 0, 0.5, &value) == SS_AUDIO_OK && value == -0.5f);
    CHECK(ss_pcm_linear(&s, 2, 0.75, &value) == SS_AUDIO_OK);
    CHECK(value == 32767.0f / 32768.0f);
    CHECK(ss_pcm_read(&s, 3, &value) == SS_AUDIO_END && value == 0.0f);
    CHECK(ss_pcm_read(&s, UINT64_MAX, &value) == SS_AUDIO_END && value == 0.0f);
}

static void source_rejects_invalid(void)
{
    const int16_t pcm[] = {123};
    ss_pcm_source_t s = {pcm, 1, 44100};
    float value = 99.0f;
    CHECK(ss_pcm_source_init(&s, NULL, 1, 44100) == SS_AUDIO_INVALID);
    CHECK(s.data == NULL && s.frame_count == 0 && s.sample_rate_hz == 0);
    CHECK(ss_pcm_source_init(&s, pcm, 0, 44100) == SS_AUDIO_INVALID);
    CHECK(ss_pcm_source_init(&s, pcm, 1, 0) == SS_AUDIO_INVALID);
    CHECK(ss_pcm_source_init(NULL, pcm, 1, 44100) == SS_AUDIO_INVALID);
    CHECK(ss_pcm_source_init(&s, pcm, (uint64_t)(SIZE_MAX / sizeof(int16_t)) + 1,
                              44100) == SS_AUDIO_RANGE);
    CHECK(ss_pcm_source_validate(NULL) == SS_AUDIO_INVALID);
    CHECK(ss_pcm_read(NULL, 0, &value) == SS_AUDIO_INVALID && value == 0.0f);
    REQUIRE(ss_pcm_source_init(&s, pcm, 1, 44100) == SS_AUDIO_OK);
    CHECK(ss_pcm_read(&s, 0, NULL) == SS_AUDIO_INVALID);
    CHECK(ss_pcm_linear(&s, 0, NAN, &value) == SS_AUDIO_INVALID && value == 0.0f);
    CHECK(ss_pcm_linear(&s, 0, INFINITY, &value) == SS_AUDIO_INVALID);
    CHECK(ss_pcm_linear(&s, 0, -0.1, &value) == SS_AUDIO_INVALID);
    CHECK(ss_pcm_linear(&s, 0, 1.0, &value) == SS_AUDIO_INVALID);
}

static void pitch_values(void)
{
    ss_sample_pitch_t p = neutral();
    double step = 123.0;
    REQUIRE(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(fabs(step - 1.0) < 1e-12);
    p.target_midi = 81;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(fabs(step - 2.0) < 1e-12);
    p.target_midi = 57;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(fabs(step - 0.5) < 1e-12);
    p = neutral();
    CHECK(ss_sample_step(22050, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(fabs(step - 0.5) < 1e-12);
    p.root_cents = 50;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(fabs(step - 0.9715319411536059) < 1e-12);
    p.root_cents = 0; p.target_cents = 25; p.user_cents = 25;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(fabs(step - 1.029302236643492) < 1e-12);
    p.target_cents = -25; p.user_cents = -25;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(fabs(step - 0.9715319411536059) < 1e-12);
    p.tonal = 0; p.root_midi = 255; p.target_midi = 255;
    p.root_cents = INT16_MIN; p.target_cents = INT16_MAX;
    CHECK(ss_sample_step(22050, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(step == 0.5);
}

static void pitch_rejects_invalid(void)
{
    ss_sample_pitch_t p = neutral();
    double step = 123.0;
    CHECK(ss_sample_step(0, 44100, &p, &step) == SS_AUDIO_INVALID && step == 0.0);
    CHECK(ss_sample_step(44100, 0, &p, &step) == SS_AUDIO_INVALID);
    CHECK(ss_sample_step(44100, 44100, NULL, &step) == SS_AUDIO_INVALID);
    CHECK(ss_sample_step(44100, 44100, &p, NULL) == SS_AUDIO_INVALID);
    p.root_midi = 128;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_INVALID);
    p = neutral(); p.target_midi = 128;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_INVALID);
    p = neutral(); p.root_cents = 100;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_INVALID);
    p = neutral(); p.target_cents = 1201;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_INVALID);
    p = neutral(); p.user_cents = -1201;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_INVALID);
    p = neutral(); p.tonal = 2;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_INVALID);
    p = neutral();
    CHECK(ss_sample_step(1, 65, &p, &step) == SS_AUDIO_RANGE && step == 0.0);
    CHECK(ss_sample_step(5, 1, &p, &step) == SS_AUDIO_RANGE);
    CHECK(ss_sample_step(1, 64, &p, &step) == SS_AUDIO_OK && step == 1.0 / 64.0);
    CHECK(ss_sample_step(4, 1, &p, &step) == SS_AUDIO_OK && step == 4.0);
}

static void render_interpolation_and_end(void)
{
    const int16_t pcm[] = {-32768, 32767};
    ss_pcm_source_t s;
    ss_sample_cursor_t c;
    ss_sample_pitch_t p = neutral();
    float out[7];
    uint32_t rendered = 99;
    REQUIRE(ss_pcm_source_init(&s, pcm, 2, 22050) == SS_AUDIO_OK);
    REQUIRE(ss_sample_cursor_prepare(&c, &s, 44100, &p) == SS_AUDIO_OK);
    REQUIRE(ss_sample_cursor_render(&c, out, 7, &rendered) == SS_AUDIO_END);
    CHECK(rendered == 4);
    CHECK(out[0] == -1.0f);
    CHECK(out[1] == -1.0f / 65536.0f);
    CHECK(out[2] == 32767.0f / 32768.0f && out[3] == out[2]);
    CHECK(out[4] == 0.0f && out[5] == 0.0f && out[6] == 0.0f);
    CHECK(c.active == 0 && c.source_frame == 2);
    CHECK(ss_sample_cursor_render(&c, out, 7, &rendered) == SS_AUDIO_END);
    CHECK(rendered == 0 && out[0] == 0.0f && out[6] == 0.0f);
}

static void render_single_and_skip(void)
{
    const int16_t pcm[] = {16384, -16384};
    ss_pcm_source_t s;
    ss_sample_cursor_t c;
    ss_sample_pitch_t p = neutral();
    float out[4];
    uint32_t rendered;
    REQUIRE(ss_pcm_source_init(&s, pcm, 1, 22050) == SS_AUDIO_OK);
    REQUIRE(ss_sample_cursor_prepare(&c, &s, 44100, &p) == SS_AUDIO_OK);
    CHECK(ss_sample_cursor_render(&c, out, 4, &rendered) == SS_AUDIO_END);
    CHECK(rendered == 2 && out[0] == 0.5f && out[1] == 0.5f && out[2] == 0.0f);
    REQUIRE(ss_pcm_source_init(&s, pcm, 2, 44100) == SS_AUDIO_OK);
    p.target_midi = 93; /* +24 semitonos: paso4. */
    REQUIRE(ss_sample_cursor_prepare(&c, &s, 44100, &p) == SS_AUDIO_OK);
    CHECK(ss_sample_cursor_render(&c, out, 4, &rendered) == SS_AUDIO_END);
    CHECK(rendered == 1 && out[0] == 0.5f && out[1] == 0.0f);
}

static void invalid_cursor_silence(void)
{
    const int16_t pcm[] = {123, -456};
    ss_pcm_source_t s;
    ss_sample_cursor_t c;
    ss_sample_pitch_t p = neutral();
    float out[4] = {7, 7, 7, 7};
    uint32_t rendered = 99;
    CHECK(ss_sample_cursor_prepare(&c, NULL, 44100, &p) == SS_AUDIO_INVALID);
    CHECK(c.active == 0 && c.source.data == NULL);
    CHECK(ss_sample_cursor_render(&c, out, 4, &rendered) == SS_AUDIO_INVALID);
    CHECK(rendered == 0 && out[0] == 0.0f && out[3] == 0.0f);
    REQUIRE(ss_pcm_source_init(&s, pcm, 2, 44100) == SS_AUDIO_OK);
    CHECK(ss_sample_cursor_prepare(NULL, &s, 44100, &p) == SS_AUDIO_INVALID);
    REQUIRE(ss_sample_cursor_prepare(&c, &s, 44100, &p) == SS_AUDIO_OK);
    CHECK(ss_sample_cursor_render(&c, NULL, 1, &rendered) == SS_AUDIO_INVALID);
    CHECK(c.source_frame == 0);
    CHECK(ss_sample_cursor_render(&c, NULL, 0, &rendered) == SS_AUDIO_OK);
    CHECK(rendered == 0 && c.source_frame == 0);
    CHECK(ss_sample_cursor_render(&c, out, 4, NULL) == SS_AUDIO_INVALID);
    CHECK(out[0] == 0.0f && out[3] == 0.0f && c.source_frame == 0);
    c.fraction = NAN;
    CHECK(ss_sample_cursor_render(&c, out, 4, &rendered) == SS_AUDIO_INVALID);
    CHECK(rendered == 0 && out[0] == 0.0f && out[3] == 0.0f);
    REQUIRE(ss_sample_cursor_prepare(&c, &s, 44100, &p) == SS_AUDIO_OK);
    c.step = INFINITY;
    CHECK(ss_sample_cursor_render(&c, out, 4, &rendered) == SS_AUDIO_INVALID);
    REQUIRE(ss_sample_cursor_prepare(&c, &s, 44100, &p) == SS_AUDIO_OK);
    c.source_frame = UINT64_MAX;
    CHECK(ss_sample_cursor_render(&c, out, 4, &rendered) == SS_AUDIO_INVALID);
    CHECK(rendered == 0 && out[3] == 0.0f);
    CHECK(ss_sample_cursor_render(NULL, out, 4, &rendered) == SS_AUDIO_INVALID);
}

/* Fixtures propios generados en test, sin archivos ni grabaciones externas. */
static int16_t tone_pcm[22050];
static float tone_out[88200];

static void fill_tone(double frequency)
{
    uint32_t i;
    for (i = 0; i < 22050; ++i) {
        double phase = 6.2831853071795864769 * frequency * i / 22050.0;
        tone_pcm[i] = (int16_t)lround(24000.0 * sin(phase));
    }
}

/* Oráculo independiente: pendientes de cruces positivos medidos en salida,
 * no inspecciona step ni usa la función de cálculo bajo prueba. */
static double measured_hz(const float *out, uint32_t frames, double sample_rate)
{
    uint32_t i, crossings = 0;
    double first = 0.0, last = 0.0;
    uint32_t begin = frames / 8;
    uint32_t end = frames - begin;
    for (i = begin + 1; i < end; ++i) {
        if (out[i - 1] <= 0.0f && out[i] > 0.0f) {
            double at = (double)(i - 1) -
                (double)out[i - 1] / ((double)out[i] - out[i - 1]);
            if (crossings == 0) first = at;
            last = at;
            ++crossings;
        }
    }
    return crossings > 1 ? (crossings - 1) * sample_rate / (last - first) : 0.0;
}

static void tones_quantitative(void)
{
    const uint8_t targets[] = {69, 81, 57};
    const double expected_hz[] = {440.0, 880.0, 220.0};
    const uint32_t expected_frames[] = {44100, 22050, 88200};
    ss_pcm_source_t s;
    ss_sample_cursor_t c;
    ss_sample_pitch_t p = neutral();
    uint32_t rendered, i;
    fill_tone(440.0);
    REQUIRE(ss_pcm_source_init(&s, tone_pcm, 22050, 22050) == SS_AUDIO_OK);
    for (i = 0; i < 3; ++i) {
        double hz;
        p.target_midi = targets[i];
        REQUIRE(ss_sample_cursor_prepare(&c, &s, 44100, &p) == SS_AUDIO_OK);
        CHECK(ss_sample_cursor_render(&c, tone_out, 88200, &rendered) ==
              (i == 2 ? SS_AUDIO_OK : SS_AUDIO_END));
        CHECK(rendered == expected_frames[i]);
        hz = measured_hz(tone_out, rendered, 44100.0);
        printf("tone midi=%u measured_hz=%.6f expected_hz=%.6f frames=%u\n",
               (unsigned)targets[i], hz, expected_hz[i], (unsigned)rendered);
        CHECK(fabs(hz - expected_hz[i]) < 0.1);
    }
    /* Fuente +20 cents: corregir al objetivo440; user+40 => objetivo450.2845. */
    fill_tone(445.1125537328459);
    p = neutral(); p.root_cents = 20;
    REQUIRE(ss_sample_cursor_prepare(&c, &s, 44100, &p) == SS_AUDIO_OK);
    CHECK(ss_sample_cursor_render(&c, tone_out, 88200, &rendered) == SS_AUDIO_END);
    CHECK(fabs(measured_hz(tone_out, rendered, 44100.0) - 440.0) < 0.1);
    p.user_cents = 40;
    REQUIRE(ss_sample_cursor_prepare(&c, &s, 44100, &p) == SS_AUDIO_OK);
    CHECK(ss_sample_cursor_render(&c, tone_out, 88200, &rendered) == SS_AUDIO_END);
    CHECK(fabs(measured_hz(tone_out, rendered, 44100.0) - 450.2845124785809) < 0.1);
}

static void split_blocks_identical(void)
{
    float whole[1000], split[1000];
    ss_pcm_source_t s;
    ss_sample_cursor_t a, b;
    ss_sample_pitch_t p = neutral();
    uint32_t rendered, offset = 0;
    fill_tone(440.0);
    p.target_cents = 37;
    REQUIRE(ss_pcm_source_init(&s, tone_pcm, 22050, 22050) == SS_AUDIO_OK);
    REQUIRE(ss_sample_cursor_prepare(&a, &s, 44100, &p) == SS_AUDIO_OK);
    REQUIRE(ss_sample_cursor_prepare(&b, &s, 44100, &p) == SS_AUDIO_OK);
    REQUIRE(ss_sample_cursor_render(&a, whole, 1000, &rendered) == SS_AUDIO_OK);
    while (offset < 1000) {
        uint32_t count = 1000 - offset;
        if (count > 31) count = 31;
        REQUIRE(ss_sample_cursor_render(&b, split + offset, count, &rendered)
                == SS_AUDIO_OK);
        CHECK(rendered == count);
        offset += count;
    }
    CHECK(memcmp(whole, split, sizeof whole) == 0);
    CHECK(a.source_frame == b.source_frame && a.fraction == b.fraction);
}

static void six_shared_cursors(void)
{
    const int16_t pcm[] = {0, 16384, -16384, 8192, 0, -4096, 0, 4096};
    ss_pcm_source_t s;
    ss_sample_cursor_t cursors[6];
    ss_sample_pitch_t p = neutral();
    float out[2], expected[2];
    uint32_t rendered, i;
    REQUIRE(ss_pcm_source_init(&s, pcm, 8, 44100) == SS_AUDIO_OK);
    for (i = 0; i < 6; ++i) {
        REQUIRE(ss_sample_cursor_prepare(&cursors[i], &s, 44100, &p) == SS_AUDIO_OK);
        CHECK(cursors[i].source.data == pcm);
    }
    REQUIRE(ss_sample_cursor_render(&cursors[0], expected, 2, &rendered) == SS_AUDIO_OK);
    for (i = 1; i < 6; ++i) {
        CHECK(cursors[i].source_frame == 0);
        REQUIRE(ss_sample_cursor_render(&cursors[i], out, 2, &rendered) == SS_AUDIO_OK);
        CHECK(out[0] == expected[0] && out[1] == expected[1]);
    }
    CHECK(pcm[1] == 16384 && pcm[2] == -16384 && s.frame_count == 8);
}

static void run(const char *name, void (*test)(void))
{
    unsigned before = failures;
    ++groups;
    test();
    printf("%s %s\n", failures == before ? "PASS" : "FAIL", name);
}

int main(void)
{
    run("source_samples", source_samples);
    run("source_rejects_invalid", source_rejects_invalid);
    run("pitch_values", pitch_values);
    run("pitch_rejects_invalid", pitch_rejects_invalid);
    run("render_interpolation_and_end", render_interpolation_and_end);
    run("render_single_and_skip", render_single_and_skip);
    run("invalid_cursor_silence", invalid_cursor_silence);
    run("tones_quantitative", tones_quantitative);
    run("split_blocks_identical", split_blocks_identical);
    run("six_shared_cursors", six_shared_cursors);
    printf("audio: groups=%u assertions=%u failures=%u\n",
           groups, assertions, failures);
    return failures ? 1 : 0;
}
