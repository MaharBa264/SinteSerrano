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
    CHECK(ss_pcm_linear(&s, 0, SS_AUDIO_FRAC_ONE_HALF, &value) == SS_AUDIO_OK &&
          value == -0.5f);
    CHECK(ss_pcm_linear(&s, 2, 0xC0000000u, &value) == SS_AUDIO_OK);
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
    /* Q0.32: todo uint32 es una fracción válida; el máximo no llega a 1. */
    CHECK(ss_pcm_linear(&s, 0, UINT32_MAX, &value) == SS_AUDIO_OK && value == 123.0f / 32768.0f);
    CHECK(ss_pcm_linear(NULL, 0, 0, &value) == SS_AUDIO_INVALID && value == 0.0f);
    CHECK(ss_pcm_linear(&s, 1, 0, &value) == SS_AUDIO_END && value == 0.0f);
    CHECK(ss_pcm_linear(&s, 0, 0, NULL) == SS_AUDIO_INVALID);
}

/* Paso Q32.32 esperado desde doble precisión del host (oráculo, no código
 * bajo prueba): admite 2 ulps (tablas Q1.31 y redondeos). */
static int step_near(uint64_t step, double expected)
{
    double ulps = fabs((double)step - expected * 4294967296.0);
    return ulps <= 2.0;
}

static void pitch_values(void)
{
    ss_sample_pitch_t p = neutral();
    uint64_t step = 123;
    REQUIRE(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(step == SS_SAMPLE_STEP_ONE);
    p.target_midi = 81;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(step == 2 * SS_SAMPLE_STEP_ONE);
    p.target_midi = 57;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(step == SS_SAMPLE_STEP_ONE / 2);
    p = neutral();
    CHECK(ss_sample_step(22050, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(step == SS_SAMPLE_STEP_ONE / 2);
    p.root_cents = 50;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(step_near(step, 0.9715319411536059));
    p.root_cents = 0; p.target_cents = 25; p.user_cents = 25;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(step_near(step, 1.029302236643492));
    p.target_cents = -25; p.user_cents = -25;
    CHECK(ss_sample_step(44100, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(step_near(step, 0.9715319411536059));
    p.tonal = 0; p.root_midi = 255; p.target_midi = 255;
    p.root_cents = INT16_MIN; p.target_cents = INT16_MAX;
    CHECK(ss_sample_step(22050, 44100, &p, &step) == SS_AUDIO_OK);
    CHECK(step == SS_SAMPLE_STEP_ONE / 2);
}

static void pitch_rejects_invalid(void)
{
    ss_sample_pitch_t p = neutral();
    uint64_t step = 123;
    CHECK(ss_sample_step(0, 44100, &p, &step) == SS_AUDIO_INVALID && step == 0);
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
    CHECK(ss_sample_step(1, 65, &p, &step) == SS_AUDIO_RANGE && step == 0);
    CHECK(ss_sample_step(5, 1, &p, &step) == SS_AUDIO_RANGE);
    CHECK(ss_sample_step(1, 64, &p, &step) == SS_AUDIO_OK && step == SS_SAMPLE_MIN_STEP_Q32);
    CHECK(ss_sample_step(4, 1, &p, &step) == SS_AUDIO_OK && step == SS_SAMPLE_MAX_STEP_Q32);
    /* Extremos de cents y tasas uint32 sin overflow del numerador 128 bits. */
    p.target_midi = 127; p.root_midi = 0; p.target_cents = 1200; p.user_cents = 1200;
    p.root_cents = -99;
    CHECK(ss_sample_step(UINT32_MAX, UINT32_MAX, &p, &step) == SS_AUDIO_RANGE && step == 0);
    p.target_midi = 0; p.root_midi = 127; p.target_cents = -1200; p.user_cents = -1200;
    p.root_cents = 99;
    CHECK(ss_sample_step(UINT32_MAX, 1, &p, &step) == SS_AUDIO_RANGE);
    p = neutral();
    CHECK(ss_sample_step(UINT32_MAX, UINT32_MAX, &p, &step) == SS_AUDIO_OK &&
          step == SS_SAMPLE_STEP_ONE);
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
    c.step_q32 = SS_SAMPLE_MAX_STEP_Q32 + 1;
    CHECK(ss_sample_cursor_render(&c, out, 4, &rendered) == SS_AUDIO_INVALID);
    CHECK(rendered == 0 && out[0] == 0.0f && out[3] == 0.0f);
    REQUIRE(ss_sample_cursor_prepare(&c, &s, 44100, &p) == SS_AUDIO_OK);
    c.step_q32 = SS_SAMPLE_MIN_STEP_Q32 - 1;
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
    CHECK(a.source_frame == b.source_frame && a.fraction_q32 == b.fraction_q32);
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

static double cents_between(double measured, double expected)
{
    return 1200.0 * log2(measured / expected);
}

/* A09-fixed: seno 440 Hz a 22050 Hz transpuesto +-12, +-1 semitono y +-7
 * cents hacia 24000/48000. Error de frecuencia medido en la salida <= 0.5
 * cent; además el paso cuantizado contra 2^(c/1200)*Fs/Fs en doble. */
static void fixed_point_tuning_precision(void)
{
    const int semitones[] = {12, -12, 1, -1, 0, 0};
    const int cents[] = {0, 0, 0, 0, 7, -7};
    const uint32_t rates[] = {24000, 48000};
    double worst_measured = 0.0, worst_step = 0.0;
    ss_pcm_source_t s;
    ss_sample_cursor_t c;
    uint32_t r, i, rendered;
    fill_tone(440.0);
    REQUIRE(ss_pcm_source_init(&s, tone_pcm, 22050, 22050) == SS_AUDIO_OK);
    for (r = 0; r < 2; ++r) {
        for (i = 0; i < 6; ++i) {
            ss_sample_pitch_t p = neutral();
            double total = 100.0 * semitones[i] + cents[i];
            double exact = exp2(total / 1200.0) * 22050.0 / rates[r];
            double expected_hz = 440.0 * exp2(total / 1200.0), hz, err;
            ss_audio_result_t result;
            p.target_midi = (uint8_t)(69 + semitones[i]);
            p.target_cents = (int16_t)cents[i];
            REQUIRE(ss_sample_cursor_prepare(&c, &s, rates[r], &p) == SS_AUDIO_OK);
            err = fabs(cents_between((double)c.step_q32 / 4294967296.0, exact));
            if (err > worst_step) worst_step = err;
            result = ss_sample_cursor_render(&c, tone_out, 88200, &rendered);
            CHECK(result == SS_AUDIO_OK || result == SS_AUDIO_END);
            hz = measured_hz(tone_out, rendered, rates[r]);
            err = fabs(cents_between(hz, expected_hz));
            if (err > worst_measured) worst_measured = err;
            printf("fixed rate=%u semis=%+d cents=%+d step_q32=%llu hz=%.6f expected=%.6f err_cents=%.6f\n",
                   (unsigned)rates[r], semitones[i], cents[i],
                   (unsigned long long)c.step_q32, hz, expected_hz, err);
            CHECK(err <= 0.5);
        }
    }
    printf("fixed: max_err_medido=%.6f cents max_err_paso=%.3g cents\n",
           worst_measured, worst_step);
    CHECK(worst_step < 1e-4);
}

/* Barrido exhaustivo de cents [-15199,15199] para pares de tasas: el paso
 * cuantizado difiere de 2^(c/1200)*Fs/Fs*2^32 en <= 0,5 ulp + 2^-30 relativo; la
 * deriva acumulada en 10 min de salida (N*paso) contra la referencia
 * exacta queda < 1 frame (fracción de frame impresa). */
static void fixed_point_exhaustive_and_drift(void)
{
    const uint32_t pairs[][2] = {{22050, 24000}, {22050, 48000}, {44100, 48000},
                                 {48000, 48000}, {24000, 48000}, {8000, 48000}};
    ss_sample_pitch_t p = neutral();
    double worst_ulps = 0.0, worst_drift = 0.0;
    unsigned ok = 0, range = 0, k;
    int total;
    for (k = 0; k < sizeof pairs / sizeof pairs[0]; ++k) {
        uint64_t frames = 600u * (uint64_t)pairs[k][1];
        for (total = -15199; total <= 15199; ++total) {
            uint64_t step;
            long double exact = exp2l((long double)total / 1200.0L) *
                                pairs[k][0] / pairs[k][1];
            long double ulps, drift, scaled;
            ss_audio_result_t result;
            /* Repartir los cents entre MIDI (+-127), objetivo y usuario
             * (+-1200) y raíz (+-99, resta), todos en rango válido. */
            int diff = total / 100, rest, part;
            if (diff > 127) diff = 127;
            if (diff < -127) diff = -127;
            p.root_midi = (uint8_t)(diff < 0 ? -diff : 0);
            p.target_midi = (uint8_t)(diff > 0 ? diff : 0);
            rest = total - 100 * diff;
            part = rest > 1200 ? 1200 : rest < -1200 ? -1200 : rest;
            p.target_cents = (int16_t)part; rest -= part;
            part = rest > 1200 ? 1200 : rest < -1200 ? -1200 : rest;
            p.user_cents = (int16_t)part; rest -= part;
            p.root_cents = (int16_t)-rest;
            result = ss_sample_step(pairs[k][0], pairs[k][1], &p, &step);
            scaled = exact * 4294967296.0L;
            if (scaled < (long double)SS_SAMPLE_MIN_STEP_Q32 - 1.0L ||
                scaled > (long double)SS_SAMPLE_MAX_STEP_Q32 + 1.0L) {
                CHECK(result == SS_AUDIO_RANGE);
                ++range;
                continue;
            }
            /* A menos de 1 ulp de un límite se admite cualquiera de los dos. */
            if (result != SS_AUDIO_OK) {
                CHECK(scaled < (long double)SS_SAMPLE_MIN_STEP_Q32 + 1.0L ||
                      scaled > (long double)SS_SAMPLE_MAX_STEP_Q32 - 1.0L);
                ++range;
                continue;
            }
            ++ok;
            /* Error relativo en unidades de 2^-30 tras descontar 0,5 ulp del
             * redondeo final: cota 2^-31 (tablas Q1.31) + 2^-33 (Q62->Q32). */
            ulps = fabsl((long double)step - scaled) - 0.5L;
            ulps = ulps > 0.0L ? ulps / (exact * 4.0L) : 0.0L;
            if (ulps > worst_ulps) worst_ulps = (double)ulps;
            drift = fabsl((long double)(frames * step) / 4294967296.0L - frames * exact);
            if (drift > worst_drift) worst_drift = (double)drift;
        }
    }
    printf("fixed: barrido ok=%u range=%u max_err_rel=%.4f*2^-30 max_deriva_10min=%.6f frames\n",
           ok, range, worst_ulps, worst_drift);
    CHECK(ok > 50000 && worst_ulps <= 1.0 && worst_drift < 1.0);
}

/* Render real: la posición del cursor tras N frames es exactamente N*paso
 * (sin pérdida en la acumulación por bloques) y la deriva contra la razón
 * racional 147/320 (22050->48000, 0 cents) tras 10 min es < 1 frame. */
static int16_t long_pcm[1u << 22];
static float long_out[4096];

static void fixed_point_render_accumulation(void)
{
    const uint32_t rates[] = {48000, 24000};
    ss_pcm_source_t s;
    ss_sample_pitch_t p = neutral();
    uint32_t r;
    REQUIRE(ss_pcm_source_init(&s, long_pcm, 1u << 22, 22050) == SS_AUDIO_OK);
    for (r = 0; r < 2; ++r) {
        ss_sample_cursor_t c;
        uint64_t n = 0, fixed;
        uint32_t rendered = 0;
        long double exact_frames, drift;
        REQUIRE(ss_sample_cursor_prepare(&c, &s, rates[r], &p) == SS_AUDIO_OK);
        /* 10 min a 48 kHz consumen 13,2 M frames fuente: medir la acumulación
         * real en 4 M frames de fuente y extrapolar la deriva lineal. */
        while (c.active && n < 600u * (uint64_t)rates[r]) {
            uint32_t want = 4096;
            ss_audio_result_t result = ss_sample_cursor_render(&c, long_out, want, &rendered);
            n += rendered;
            if (result != SS_AUDIO_OK) break;
            if (c.source_frame + 4096 * 3 >= s.frame_count) break;
        }
        fixed = n * c.step_q32;
        CHECK(c.active && ((c.source_frame << 32) | c.fraction_q32) == fixed);
        exact_frames = (long double)n * 22050.0L / rates[r];
        drift = fabsl((long double)fixed / 4294967296.0L - exact_frames);
        printf("fixed: render rate=%u frames=%llu deriva=%.6Lf frames; 10 min=%.6Lf frames\n",
               (unsigned)rates[r], (unsigned long long)n, drift,
               drift * (600.0L * rates[r]) / (long double)n);
        CHECK(drift * (600.0L * rates[r]) / (long double)n < 1.0L);
    }
}

/* Conteo one-shot contra la razón racional exacta: 22050 frames a paso
 * 147/320 (22050->48000 o -12 a 24000) y 147/640 (-12 a 48000) terminan en
 * 48000/96000 frames: la posición 48000*147/320 = 22050 es justo el final.
 * La versión en doble precisión (01a9ee5) emitía 48001/96001 por error de
 * acumulación; el punto fijo coincide con el conteo exacto. */
static void one_shot_rational_frame_count(void)
{
    static float big[96010];
    ss_pcm_source_t s;
    ss_sample_cursor_t c;
    ss_sample_pitch_t p = neutral();
    uint32_t rendered;
    fill_tone(440.0);
    REQUIRE(ss_pcm_source_init(&s, tone_pcm, 22050, 22050) == SS_AUDIO_OK);
    REQUIRE(ss_sample_cursor_prepare(&c, &s, 48000, &p) == SS_AUDIO_OK);
    CHECK(ss_sample_cursor_render(&c, big, 96010, &rendered) == SS_AUDIO_END);
    CHECK(rendered == 48000);
    p.target_midi = 57;
    REQUIRE(ss_sample_cursor_prepare(&c, &s, 24000, &p) == SS_AUDIO_OK);
    CHECK(ss_sample_cursor_render(&c, big, 96010, &rendered) == SS_AUDIO_END);
    CHECK(rendered == 48000);
    REQUIRE(ss_sample_cursor_prepare(&c, &s, 48000, &p) == SS_AUDIO_OK);
    CHECK(ss_sample_cursor_render(&c, big, 96010, &rendered) == SS_AUDIO_END);
    CHECK(rendered == 96000);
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
    run("fixed_point_tuning_precision", fixed_point_tuning_precision);
    run("fixed_point_exhaustive_and_drift", fixed_point_exhaustive_and_drift);
    run("fixed_point_render_accumulation", fixed_point_render_accumulation);
    run("one_shot_rational_frame_count", one_shot_rational_frame_count);
    printf("audio: groups=%u assertions=%u failures=%u\n",
           groups, assertions, failures);
    return failures ? 1 : 0;
}
