/* SPDX-License-Identifier: GPL-3.0-only */
#include "sample_voice.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static unsigned checks, failures, groups;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define REQUIRE(c) do { ++checks; if (!(c)) { ++failures; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); return; } } while (0)

static ss_sample_pitch_t pitch_default(void)
{
    ss_sample_pitch_t p = {1, 69, 69, 0, 0, 0};
    return p;
}

static ss_sample_voice_config_t config_default(void)
{
    ss_sample_voice_config_t c = {{0, 0, 0, 0}, 0, 0, 1.0f};
    return c;
}

static void envelope_precise_and_off_during_attack(void)
{
    const int16_t pcm[] = {16384, 16384, 16384, 16384};
    ss_pcm_source_t s;
    ss_sample_voice_t v;
    ss_sample_pitch_t p = pitch_default();
    ss_sample_voice_config_t c = config_default();
    float out[8];
    uint32_t n;
    c.loop = (ss_sample_loop_t){1, 0, 4, 1};
    c.attack_frames = 4;
    c.release_frames = 4;
    REQUIRE(ss_pcm_source_init(&s, pcm, 4, 44100) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_render(&v, out, 2, &n) == SS_AUDIO_OK);
    CHECK(n == 2 && out[0] == 0.125f && out[1] == 0.25f);
    REQUIRE(ss_sample_voice_note_off(&v) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_render(&v, out, 1, &n) == SS_AUDIO_OK);
    CHECK(n == 1 && out[0] == 0.1875f);
    CHECK(ss_sample_voice_note_off(&v) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_render(&v, out, 7, &n) == SS_AUDIO_END);
    CHECK(n == 3 && out[0] == 0.125f && out[1] == 0.0625f);
    CHECK(out[2] == 0.0f && out[3] == 0.0f && out[6] == 0.0f);
    CHECK(ss_sample_voice_note_off(&v) == SS_AUDIO_END);
    CHECK(ss_sample_voice_render(&v, out, 8, &n) == SS_AUDIO_END);
    CHECK(n == 0 && out[0] == 0.0f && out[7] == 0.0f);

    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_render(&v, out, 6, &n) == SS_AUDIO_OK);
    CHECK(out[0] == 0.125f && out[1] == 0.25f && out[2] == 0.375f);
    CHECK(out[3] == 0.5f && out[5] == 0.5f);
    REQUIRE(ss_sample_voice_note_off(&v) == SS_AUDIO_OK);
    CHECK(ss_sample_voice_render(&v, out, 8, &n) == SS_AUDIO_END);
    CHECK(n == 4 && out[0] == 0.375f && out[1] == 0.25f);
    CHECK(out[2] == 0.125f && out[3] == 0.0f && out[7] == 0.0f);
}

static void instant_and_unheard_off(void)
{
    const int16_t pcm[] = {16384, 16384};
    ss_pcm_source_t s;
    ss_sample_voice_t v;
    ss_sample_pitch_t p = pitch_default();
    ss_sample_voice_config_t c = config_default();
    float out[5];
    uint32_t n;
    c.loop = (ss_sample_loop_t){1, 0, 2, 0};
    REQUIRE(ss_pcm_source_init(&s, pcm, 2, 44100) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_render(&v, out, 1, &n) == SS_AUDIO_OK);
    CHECK(out[0] == 0.5f);
    CHECK(ss_sample_voice_note_off(&v) == SS_AUDIO_OK);
    CHECK(ss_sample_voice_render(&v, out, 5, &n) == SS_AUDIO_END);
    CHECK(n == 0 && out[0] == 0.0f && out[4] == 0.0f);

    c.release_frames = 100;
    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    CHECK(ss_sample_voice_note_off(&v) == SS_AUDIO_OK);
    CHECK(ss_sample_voice_render(&v, out, 5, &n) == SS_AUDIO_END);
    CHECK(n == 0 && out[0] == 0.0f && out[4] == 0.0f);

    c.attack_frames = 1; c.release_frames = 1; c.gain = 0.5f;
    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_render(&v, out, 1, &n) == SS_AUDIO_OK);
    CHECK(out[0] == 0.25f);
    REQUIRE(ss_sample_voice_note_off(&v) == SS_AUDIO_OK);
    CHECK(ss_sample_voice_render(&v, out, 5, &n) == SS_AUDIO_END);
    CHECK(n == 1 && out[0] == 0.0f && out[4] == 0.0f);
}

static void hard_loop_interpolation_uses_loop_boundary(void)
{
    /* Frame3 es centinela adverso: no es parte del loop[1,3). */
    const int16_t pcm[] = {0, 8192, 16384, -32768};
    ss_pcm_source_t s;
    ss_sample_voice_t v;
    ss_sample_pitch_t p = pitch_default();
    ss_sample_voice_config_t c = config_default();
    const float expected[] = {0, 0.125f, 0.25f, 0.375f, 0.5f, 0.375f, 0.25f, 0.375f};
    float out[8];
    uint32_t n, i;
    c.loop = (ss_sample_loop_t){1, 1, 3, 0};
    REQUIRE(ss_pcm_source_init(&s, pcm, 4, 22050) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_render(&v, out, 8, &n) == SS_AUDIO_OK);
    CHECK(n == 8);
    for (i = 0; i < 8; ++i) CHECK(out[i] == expected[i]);
}

static void fractional_wrap_greater_than_one(void)
{
    const int16_t pcm[] = {0,1000,2000,3000,4000,5000,6000,7000,8000,9000,-32768};
    const double expected_value[] = {0,3500,7000,4500,8000,5500,6000,6500};
    /* Oráculo manual: pos inicial0, step3.5; cruzar E10 vuelve S+X=4;
     * posiciones leídas0,3.5,7,4.5,8,5.5,9,6.5. */
    const uint64_t next_frame[] = {3,7,4,8,5,9,6,4};
    const uint32_t next_fraction[] = {SS_AUDIO_FRAC_ONE_HALF,0,SS_AUDIO_FRAC_ONE_HALF,0,
                                     SS_AUDIO_FRAC_ONE_HALF,0,SS_AUDIO_FRAC_ONE_HALF,0};
    ss_pcm_source_t s;
    ss_sample_voice_t v;
    ss_sample_pitch_t p = pitch_default();
    ss_sample_voice_config_t c = config_default();
    float out;
    uint32_t n, i;
    c.loop = (ss_sample_loop_t){1, 2, 10, 2};
    REQUIRE(ss_pcm_source_init(&s, pcm, 11, 35000) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_prepare(&v, &s, 10000, &p, &c) == SS_AUDIO_OK);
    for (i = 0; i < 8; ++i) {
        REQUIRE(ss_sample_voice_render(&v, &out, 1, &n) == SS_AUDIO_OK);
        CHECK(n == 1 && fabs(out - expected_value[i] / 32768.0) < 1e-7);
        CHECK(v.cursor.source_frame == next_frame[i]);
        CHECK(v.cursor.fraction_q32 == next_fraction[i]);
    }
    /* Loop mínimo y paso4: cruzar varios periodos en un solo avance. */
    c.loop = (ss_sample_loop_t){1, 0, 2, 1};
    REQUIRE(ss_sample_voice_prepare(&v, &s, 8750, &p, &c) == SS_AUDIO_OK);
    for (i = 0; i < 10; ++i) {
        REQUIRE(ss_sample_voice_render(&v, &out, 1, &n) == SS_AUDIO_OK);
        CHECK(v.cursor.source_frame == 1 && v.cursor.fraction_q32 == 0);
        CHECK(isfinite(out));
    }
}

static double max_jump(const float *out, uint32_t frames)
{
    uint32_t i;
    double result = 0.0;
    for (i = 1; i < frames; ++i) {
        double jump = fabs((double)out[i] - out[i - 1]);
        if (jump > result) result = jump;
    }
    return result;
}

static void crossfade_reduces_observed_seam_and_shortens_period(void)
{
    int16_t pcm[64];
    float hard[256], smooth[256];
    ss_pcm_source_t s;
    ss_sample_voice_t v;
    ss_sample_pitch_t p = pitch_default();
    ss_sample_voice_config_t c = config_default();
    uint32_t i, n;
    double hard_jump, smooth_jump;
    for (i = 0; i < 64; ++i) pcm[i] = (int16_t)(-24000 + (int32_t)(48000 * i / 63));
    REQUIRE(ss_pcm_source_init(&s, pcm, 64, 44100) == SS_AUDIO_OK);
    c.loop = (ss_sample_loop_t){1, 0, 64, 0};
    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_render(&v, hard, 256, &n) == SS_AUDIO_OK);
    c.loop.crossfade_frames = 16;
    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_render(&v, smooth, 256, &n) == SS_AUDIO_OK);
    hard_jump = max_jump(hard, 256);
    smooth_jump = max_jump(smooth, 256);
    printf("seam fixture ramp64: hard=%.9f smooth16=%.9f period=48\n", hard_jump, smooth_jump);
    CHECK(hard_jump > 1.4);
    CHECK(smooth_jump < 0.1 && smooth_jump < hard_jump / 10.0);
    /* A09-fixed: no peor que la versión en doble precisión (01a9ee5:
     * hard=1.464843750 smooth16=0.046522141), con tolerancia de 1e-6. */
    CHECK(hard_jump <= 1.464843750 + 1e-6 && smooth_jump <= 0.046522141 + 1e-6);
    for (i = 0; i < 48; ++i) CHECK(smooth[64 + i] == smooth[112 + i]);
    for (i = 0; i < 256; ++i) CHECK(isfinite(smooth[i]) && fabs(smooth[i]) <= 1.0);
}

static void one_shot_and_silent_gain(void)
{
    const int16_t pcm[] = {16384, -16384};
    ss_pcm_source_t s;
    ss_sample_voice_t v;
    ss_sample_pitch_t p = pitch_default();
    ss_sample_voice_config_t c = config_default();
    float out[6];
    uint32_t n;
    REQUIRE(ss_pcm_source_init(&s, pcm, 2, 44100) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    CHECK(ss_sample_voice_render(&v, out, 6, &n) == SS_AUDIO_END);
    CHECK(n == 2 && out[0] == 0.5f && out[1] == -0.5f);
    CHECK(out[2] == 0.0f && out[5] == 0.0f);
    c.loop = (ss_sample_loop_t){1, 0, 2, 1}; c.gain = 0.0f;
    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    CHECK(ss_sample_voice_render(&v, out, 6, &n) == SS_AUDIO_OK);
    CHECK(n == 6 && out[0] == 0.0f && out[5] == 0.0f);
}

static void invalid_input_and_state_are_safe(void)
{
    const int16_t pcm[] = {0, 1000, 2000, 3000};
    ss_pcm_source_t s;
    ss_sample_voice_t v;
    ss_sample_pitch_t p = pitch_default();
    ss_sample_voice_config_t c = config_default();
    float out[4] = {9,9,9,9};
    uint32_t n = 99;
    REQUIRE(ss_pcm_source_init(&s, pcm, 4, 44100) == SS_AUDIO_OK);
    CHECK(ss_sample_voice_prepare(&v, NULL, 44100, &p, &c) == SS_AUDIO_INVALID);
    CHECK(v.cursor.active == 0 && v.cursor.source.data == NULL);
    CHECK(ss_sample_voice_render(&v, out, 4, &n) == SS_AUDIO_INVALID);
    CHECK(n == 0 && out[0] == 0.0f && out[3] == 0.0f);
    CHECK(ss_sample_voice_prepare(NULL, &s, 44100, &p, &c) == SS_AUDIO_INVALID);
    CHECK(ss_sample_voice_prepare(&v, &s, 44100, &p, NULL) == SS_AUDIO_INVALID);
    c.loop = (ss_sample_loop_t){1, 2, 2, 0};
    CHECK(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_RANGE);
    c.loop = (ss_sample_loop_t){1, 0, 5, 0};
    CHECK(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_RANGE);
    c.loop = (ss_sample_loop_t){1, UINT64_MAX, 4, 0};
    CHECK(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_RANGE);
    c.loop = (ss_sample_loop_t){1, 0, 4, UINT32_MAX};
    CHECK(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_RANGE);
    c.loop = (ss_sample_loop_t){1, 0, 1, 0};
    CHECK(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_RANGE);
    c.loop = (ss_sample_loop_t){0, 0, 4, 0};
    CHECK(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_INVALID);
    c.loop = (ss_sample_loop_t){2, 0, 4, 0};
    CHECK(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_INVALID);
    c = config_default(); c.gain = NAN;
    CHECK(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_INVALID);
    c.gain = INFINITY;
    CHECK(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_INVALID);
    c.gain = -0.1f;
    CHECK(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_INVALID);
    c.gain = 1.1f;
    CHECK(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_INVALID);
    c = config_default();
    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    CHECK(ss_sample_voice_render(&v, NULL, 1, &n) == SS_AUDIO_INVALID);
    CHECK(v.cursor.source_frame == 0);
    CHECK(ss_sample_voice_render(&v, NULL, 0, &n) == SS_AUDIO_OK && n == 0);
    CHECK(ss_sample_voice_render(&v, out, 4, NULL) == SS_AUDIO_INVALID);
    CHECK(out[0] == 0.0f && out[3] == 0.0f);
    v.cursor.step_q32 = 0;
    CHECK(ss_sample_voice_render(&v, out, 4, &n) == SS_AUDIO_INVALID);
    CHECK(n == 0 && out[0] == 0.0f && out[3] == 0.0f);
    CHECK(ss_sample_voice_note_off(&v) == SS_AUDIO_INVALID);
    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    v.cursor.step_q32 = SS_SAMPLE_MAX_STEP_Q32 + 1;
    CHECK(ss_sample_voice_render(&v, out, 4, &n) == SS_AUDIO_INVALID);
    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    v.envelope = NAN;
    CHECK(ss_sample_voice_render(&v, out, 4, &n) == SS_AUDIO_INVALID);
    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    v.release_start = INFINITY;
    CHECK(ss_sample_voice_render(&v, out, 4, &n) == SS_AUDIO_INVALID);
    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    v.envelope = -0.0f; /* Cero negativo sigue en rango. */
    CHECK(ss_sample_voice_render(&v, out, 4, &n) == SS_AUDIO_OK);
    CHECK(ss_sample_voice_note_off(NULL) == SS_AUDIO_INVALID);
}

static void envelope_counter_extremes(void)
{
    const int16_t pcm[] = {16384, 16384};
    ss_pcm_source_t s;
    ss_sample_voice_t v;
    ss_sample_pitch_t p = pitch_default();
    ss_sample_voice_config_t c = config_default();
    float out[3];
    uint32_t n;
    c.loop = (ss_sample_loop_t){1, 0, 2, 0};
    c.attack_frames = UINT32_MAX; c.release_frames = UINT32_MAX;
    REQUIRE(ss_pcm_source_init(&s, pcm, 2, 44100) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_render(&v, out, 1, &n) == SS_AUDIO_OK);
    CHECK(out[0] > 0 && isfinite(out[0]) && v.attack_position == 1);
    /* Estado válido cerca del extremo, sin ejecutar miles de millones de frames. */
    v.attack_position = UINT32_MAX - 1;
    REQUIRE(ss_sample_voice_render(&v, out, 1, &n) == SS_AUDIO_OK);
    CHECK(v.attack_position == UINT32_MAX && out[0] == 0.5f);
    REQUIRE(ss_sample_voice_note_off(&v) == SS_AUDIO_OK);
    v.release_position = UINT32_MAX - 1;
    CHECK(ss_sample_voice_render(&v, out, 3, &n) == SS_AUDIO_END);
    CHECK(n == 1 && out[0] == 0.0f && out[2] == 0.0f);
}

static void split_blocks_with_off_identical(void)
{
    const int16_t pcm[] = {0,8192,16384,8192,0,-8192,-16384,-8192,0,4096,8192,4096};
    ss_pcm_source_t s;
    ss_sample_voice_t a, b;
    ss_sample_pitch_t p = pitch_default();
    ss_sample_voice_config_t c = config_default();
    float whole[256], split[256];
    uint32_t n, offset = 0;
    c.loop = (ss_sample_loop_t){1, 2, 12, 3};
    c.attack_frames = 17; c.release_frames = 43;
    p.target_cents = 37;
    REQUIRE(ss_pcm_source_init(&s, pcm, 12, 22050) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_prepare(&a, &s, 44100, &p, &c) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_prepare(&b, &s, 44100, &p, &c) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_render(&a, whole, 93, &n) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_note_off(&a) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_render(&a, whole + 93, 163, &n) == SS_AUDIO_END);
    CHECK(n == 43 && whole[135] == 0.0f && whole[136] == 0.0f);
    while (offset < 93) {
        uint32_t count = 93 - offset;
        if (count > 31) count = 31;
        REQUIRE(ss_sample_voice_render(&b, split + offset, count, &n) == SS_AUDIO_OK);
        offset += count;
    }
    REQUIRE(ss_sample_voice_note_off(&b) == SS_AUDIO_OK);
    while (offset < 256) {
        uint32_t count = 256 - offset;
        ss_audio_result_t r;
        if (count > 11) count = 11;
        r = ss_sample_voice_render(&b, split + offset, count, &n);
        CHECK(r == SS_AUDIO_OK || r == SS_AUDIO_END);
        offset += count;
    }
    CHECK(memcmp(whole, split, sizeof whole) == 0);
}

static float tone_out[88200];

static double measured_hz(const float *out, uint32_t count)
{
    uint32_t i, crossings = 0;
    double first = 0, last = 0;
    for (i = count / 8 + 1; i < count - count / 8; ++i) {
        if (out[i - 1] <= 0 && out[i] > 0) {
            double at = (double)(i - 1) -
                (double)out[i - 1] / ((double)out[i] - out[i - 1]);
            if (crossings == 0) first = at;
            last = at;
            ++crossings;
        }
    }
    return crossings > 1 ? (crossings - 1) * 44100.0 / (last - first) : 0.0;
}

static void tuned_periodic_loop(void)
{
    int16_t pcm[100];
    const uint8_t notes[] = {69,81,57};
    const double expected[] = {440,880,220};
    ss_pcm_source_t s;
    ss_sample_voice_t v;
    ss_sample_pitch_t p = pitch_default();
    ss_sample_voice_config_t c = config_default();
    uint32_t i, n;
    /*50 frames/ciclo a22000Hz =>440Hz; cola/cabeza50 son fases idénticas. */
    for (i = 0; i < 100; ++i) pcm[i] = (int16_t)lround(24000 * sin(6.2831853071795864769 * i / 50.0));
    REQUIRE(ss_pcm_source_init(&s, pcm, 100, 22000) == SS_AUDIO_OK);
    c.loop = (ss_sample_loop_t){1, 0, 100, 50};
    for (i = 0; i < 3; ++i) {
        double hz;
        p.target_midi = notes[i];
        REQUIRE(ss_sample_voice_prepare(&v, &s, 44100, &p, &c) == SS_AUDIO_OK);
        REQUIRE(ss_sample_voice_render(&v, tone_out, 88200, &n) == SS_AUDIO_OK);
        hz = measured_hz(tone_out, 88200);
        printf("voice midi=%u measured=%.6f expected=%.6f\n", (unsigned)notes[i], hz, expected[i]);
        CHECK(n == 88200 && fabs(hz - expected[i]) < 0.1);
    }
}

/* A09-fixed: 10 min de render real a 48 kHz en un loop duro [0,P). Con
 * begin=0 el retorno conserva la fase exacta, así que la posición debe ser
 * (N*paso) mod (P*2^32) bit a bit, y la deriva contra 2^(c/1200)*Fs/Fs
 * exacto (long double) < 1 frame. Casos: 0 cents (147/320), +7 cents, +12. */
static int16_t loop_pcm[4096];
static float loop_out[4800];

static void ten_minute_phase_drift(void)
{
    const int cents[] = {0, 7, 1200};
    const uint64_t period = 4096, frames = 600u * 48000u;
    ss_pcm_source_t s;
    ss_sample_voice_t v;
    ss_sample_voice_config_t c = config_default();
    uint32_t i, k, n;
    for (i = 0; i < period; ++i) loop_pcm[i] = (int16_t)(i * 7u);
    REQUIRE(ss_pcm_source_init(&s, loop_pcm, period, 22050) == SS_AUDIO_OK);
    c.loop = (ss_sample_loop_t){1, 0, period, 0};
    for (k = 0; k < 3; ++k) {
        ss_sample_pitch_t p = pitch_default();
        uint64_t done = 0, expected, actual;
        long double exact, position, drift;
        p.target_cents = (int16_t)cents[k];
        REQUIRE(ss_sample_voice_prepare(&v, &s, 48000, &p, &c) == SS_AUDIO_OK);
        while (done < frames) {
            REQUIRE(ss_sample_voice_render(&v, loop_out, 4800, &n) == SS_AUDIO_OK);
            done += n;
        }
        /* frames*paso < 2^25 * 2^33 = 2^58: sin overflow. */
        expected = (frames * v.cursor.step_q32) % (period << 32);
        actual = (v.cursor.source_frame << 32) | v.cursor.fraction_q32;
        CHECK(done == frames && actual == expected);
        exact = fmodl((long double)frames * exp2l(cents[k] / 1200.0L) * 22050.0L / 48000.0L,
                      (long double)period);
        position = (long double)actual / 4294967296.0L;
        drift = fabsl(position - exact);
        if (drift > period / 2.0L) drift = period - drift;
        printf("drift10min cents=%+d step_q32=%llu deriva=%.6Lf frames\n", cents[k],
               (unsigned long long)v.cursor.step_q32, drift);
        CHECK(drift < 1.0L);
    }
}

static void run(const char *name, void (*test)(void))
{
    unsigned before = failures;
    ++groups; test();
    printf("%s %s\n", failures == before ? "PASS" : "FAIL", name);
}

int main(void)
{
    run("envelope_precise_and_off_during_attack", envelope_precise_and_off_during_attack);
    run("instant_and_unheard_off", instant_and_unheard_off);
    run("hard_loop_interpolation_uses_loop_boundary", hard_loop_interpolation_uses_loop_boundary);
    run("fractional_wrap_greater_than_one", fractional_wrap_greater_than_one);
    run("crossfade_reduces_observed_seam_and_shortens_period", crossfade_reduces_observed_seam_and_shortens_period);
    run("one_shot_and_silent_gain", one_shot_and_silent_gain);
    run("invalid_input_and_state_are_safe", invalid_input_and_state_are_safe);
    run("envelope_counter_extremes", envelope_counter_extremes);
    run("split_blocks_with_off_identical", split_blocks_with_off_identical);
    run("tuned_periodic_loop", tuned_periodic_loop);
    run("ten_minute_phase_drift", ten_minute_phase_drift);
    printf("voice: groups=%u checks=%u failures=%u\n", groups, checks, failures);
    return failures ? 1 : 0;
}
