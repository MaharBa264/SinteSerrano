/* SPDX-License-Identifier: GPL-3.0-only */
/* A09-asset: manifest persistido -> pitch/loop/config/voz.
 * Fixtures propios (seno, rampa) y oráculos numéricos; sin muestras privadas. */
#include "ss_sample_asset.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static unsigned checks, failures, groups;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define REQUIRE(c) do { ++checks; if (!(c)) { ++failures; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); return; } } while (0)

#define FRAMES 1024u

static int16_t bank_a[FRAMES];
static int16_t bank_b[FRAMES];
static ss_sample_store_persist_t persist;
static ss_sample_store_t store;

static ss_sample_store_manifest_t manifest_base(void)
{
    ss_sample_store_manifest_t m;
    unsigned i;
    memset(&m, 0, sizeof m);
    m.format = SS_STORE_FORMAT_PCM16_MONO;
    m.tonal_mode = 0;
    m.loop_mode = 0;
    m.root_midi = 69;
    m.name_len = 6;
    for (i = 0; i < 6; ++i) m.name[i] = (uint8_t)("Vidala"[i]);
    for (i = 0; i < 16; ++i) m.asset_id[i] = (uint8_t)(0x10u + i);
    return m;
}

/* Asset forjado directamente (sin almacén) para cubrir límites que el
 * almacén ya rechazaría al publicar. */
static ss_sample_store_asset_t forged_asset(uint64_t frames, uint32_t rate)
{
    ss_sample_store_asset_t asset;
    memset(&asset, 0, sizeof asset);
    asset.generation = 7;
    asset.frame_count = frames;
    asset.sample_rate_hz = rate;
    asset.schema_version = SS_STORE_SCHEMA_V2;
    asset.manifest = manifest_base();
    return asset;
}

static void install_asset(const int16_t *pcm, uint32_t frames, uint32_t rate,
                          const ss_sample_store_manifest_t *m)
{
    uint64_t previous = 0;
    uint32_t crc;
    CHECK(ss_sample_store_generation(&store, &previous) == SS_STORE_OK);
    REQUIRE(ss_sample_store_crc_pcm16(pcm, frames, &crc) == SS_STORE_OK);
    REQUIRE(ss_sample_store_begin_manifest(&store, previous, frames, rate, crc, m)
            == SS_STORE_OK);
    REQUIRE(ss_sample_store_write(&store, 0, pcm, frames, crc) == SS_STORE_OK);
    REQUIRE(ss_sample_store_verify(&store) == SS_STORE_OK);
    REQUIRE(ss_sample_store_commit(&store) == SS_STORE_OK);
}

static void read_active(ss_sample_store_asset_t *asset,
                        ss_sample_store_reader_t *reader,
                        ss_sample_store_view_t *view)
{
    REQUIRE(ss_sample_store_active_asset(&store, asset) == SS_STORE_OK);
    REQUIRE(ss_sample_store_acquire(&store, reader) == SS_STORE_OK);
    REQUIRE(ss_sample_store_view(&store, reader, view) == SS_STORE_OK);
    CHECK(view->generation == asset->generation);
    CHECK(view->frame_count == asset->frame_count);
    CHECK(view->sample_rate_hz == asset->sample_rate_hz);
}

static float max_abs(const float *out, uint32_t frames)
{
    float peak = 0.0f;
    uint32_t i;
    for (i = 0; i < frames; ++i) {
        float value = fabsf(out[i]);
        if (value > peak) peak = value;
    }
    return peak;
}

static float max_jump(const float *out, uint32_t frames)
{
    float jump = 0.0f;
    uint32_t i;
    for (i = 1; i < frames; ++i) {
        float value = fabsf(out[i] - out[i - 1]);
        if (value > jump) jump = value;
    }
    return jump;
}

static double rms(const float *out, uint32_t frames)
{
    double sum = 0.0;
    uint32_t i;
    for (i = 0; i < frames; ++i) sum += (double)out[i] * out[i];
    return sqrt(sum / frames);
}

static void store_pitched_asset_drives_voice(void)
{
    ss_sample_store_manifest_t m = manifest_base();
    ss_sample_store_asset_t asset;
    ss_sample_store_reader_t reader;
    ss_sample_store_view_t view;
    ss_sample_voice_t voice;
    ss_sample_pitch_t pitch;
    ss_sample_loop_t loop;
    ss_sample_voice_config_t config;
    int16_t pcm[400];
    uint32_t i;
    for (i = 0; i < 400; ++i) pcm[i] = (int16_t)((int32_t)i * 50 - 10000);
    m.root_cents = -12;
    m.loop_mode = 1;
    m.loop_start = 100;
    m.loop_end = 400;
    install_asset(pcm, 400, 22050, &m);
    read_active(&asset, &reader, &view);
    CHECK(asset.manifest.root_midi == 69 && asset.manifest.root_cents == -12);
    CHECK(asset.manifest.name_len == 6 && asset.manifest.name[0] == 'V');

    REQUIRE(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_OK);
    CHECK(pitch.tonal == 1 && pitch.root_midi == 69 && pitch.root_cents == -12);
    CHECK(pitch.target_midi == 69 && pitch.target_cents == 0 && pitch.user_cents == 0);

    REQUIRE(ss_sample_asset_loop(&asset, NULL, &loop) == SS_AUDIO_OK);
    CHECK(loop.enabled == 1 && loop.start_frame == 100 && loop.end_frame == 400);
    CHECK(loop.crossfade_frames == SS_SAMPLE_ASSET_DEFAULT_CROSSFADE_FRAMES);

    REQUIRE(ss_sample_asset_voice_config(&asset, NULL, &config) == SS_AUDIO_OK);
    CHECK(config.attack_frames == 0 && config.release_frames == 0);
    CHECK(config.gain == 1.0f && config.loop.enabled == 1);

    REQUIRE(ss_sample_asset_voice_prepare(&voice, &asset, &view, 22050, NULL)
            == SS_AUDIO_OK);
    CHECK(voice.cursor.active == 1 && voice.config.loop.end_frame == 400);
    CHECK(voice.cursor.source.data == view.pcm && voice.cursor.source_frame == 0);
    /* root_cents -12 (fuente grave) sube el paso un 0,69 %: no se ignora. */
    CHECK(voice.cursor.step_q32 > SS_SAMPLE_STEP_ONE);
    CHECK(voice.cursor.step_q32 < (SS_SAMPLE_STEP_ONE / 100) * 101);
    CHECK(ss_sample_store_release(&store, &reader) == SS_STORE_OK);
}

static void store_unpitched_asset_ignores_tonality(void)
{
    ss_sample_store_manifest_t m = manifest_base();
    ss_sample_store_asset_t asset;
    ss_sample_store_reader_t reader;
    ss_sample_store_view_t view;
    ss_sample_pitch_t pitch;
    ss_sample_loop_t loop;
    ss_sample_voice_t voice;
    int16_t pcm[64];
    uint32_t i;
    for (i = 0; i < 64; ++i) pcm[i] = (int16_t)(i * 100);
    m.tonal_mode = 1;
    m.root_midi = SS_STORE_UNPITCHED_ROOT;
    m.root_cents = 0;
    m.name_len = 3;
    memset(m.name, 0, sizeof m.name);
    m.name[0] = 'P'; m.name[1] = 'e'; m.name[2] = 'r';
    install_asset(pcm, 64, 24000, &m);
    read_active(&asset, &reader, &view);

    REQUIRE(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_OK);
    CHECK(pitch.tonal == 0);
    CHECK(pitch.root_midi == 0 && pitch.root_cents == 0);
    CHECK(pitch.target_midi == SS_SAMPLE_ASSET_DEFAULT_TARGET_MIDI);

    REQUIRE(ss_sample_asset_loop(&asset, NULL, &loop) == SS_AUDIO_OK);
    CHECK(loop.enabled == 0 && loop.start_frame == 0 && loop.end_frame == 0);
    CHECK(loop.crossfade_frames == 0);

    /* Target explícito válido se conserva aunque no se use; 128 se rechaza. */
    {
        ss_sample_asset_options_t o;
        memset(&o, 0, sizeof o);
        o.target_midi = 127;
        o.gain = 1.0f;
        REQUIRE(ss_sample_asset_pitch(&asset, &o, &pitch) == SS_AUDIO_OK);
        CHECK(pitch.target_midi == 127);
        o.target_midi = 128;
        CHECK(ss_sample_asset_pitch(&asset, &o, &pitch) == SS_AUDIO_INVALID);
        CHECK(pitch.tonal == 0 && pitch.target_midi == 0);
    }

    REQUIRE(ss_sample_asset_voice_prepare(&voice, &asset, &view, 24000, NULL)
            == SS_AUDIO_OK);
    CHECK(voice.cursor.step_q32 == SS_SAMPLE_STEP_ONE);
    CHECK(ss_sample_store_release(&store, &reader) == SS_STORE_OK);
}

static void no_manifest_asset_is_rejected(void)
{
    ss_sample_store_asset_t asset;
    int16_t pcm[32];
    uint32_t crc;
    ss_sample_pitch_t pitch = {1, 1, 1, 1, 1, 1};
    ss_sample_voice_config_t config;
    ss_sample_store_reader_t reader;
    ss_sample_store_view_t view;
    ss_sample_voice_t voice;
    uint64_t previous = 0;
    uint32_t i;
    for (i = 0; i < 32; ++i) pcm[i] = 0;
    CHECK(ss_sample_store_generation(&store, &previous) == SS_STORE_OK);
    REQUIRE(ss_sample_store_crc_pcm16(pcm, 32, &crc) == SS_STORE_OK);
    REQUIRE(ss_sample_store_begin(&store, previous, 32, 22050, crc) == SS_STORE_OK);
    REQUIRE(ss_sample_store_write(&store, 0, pcm, 32, crc) == SS_STORE_OK);
    REQUIRE(ss_sample_store_verify(&store) == SS_STORE_OK);
    REQUIRE(ss_sample_store_commit(&store) == SS_STORE_OK);
    CHECK(ss_sample_store_active_asset(&store, &asset) == SS_STORE_NO_MANIFEST);
    CHECK(asset.manifest.format == 0);
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_INVALID);
    CHECK(pitch.tonal == 0 && pitch.target_midi == 0);
    CHECK(ss_sample_asset_voice_config(&asset, NULL, &config) == SS_AUDIO_INVALID);
    CHECK(config.gain == 0.0f && config.loop.enabled == 0);
    REQUIRE(ss_sample_store_acquire(&store, &reader) == SS_STORE_OK);
    REQUIRE(ss_sample_store_view(&store, &reader, &view) == SS_STORE_OK);
    CHECK(ss_sample_asset_voice_prepare(&voice, &asset, &view, 22050, NULL)
          == SS_AUDIO_INVALID);
    CHECK(voice.cursor.active == 0 && voice.cursor.source.data == NULL);
    CHECK(ss_sample_store_release(&store, &reader) == SS_STORE_OK);
}

static void forged_v1_asset_is_rejected(void)
{
    ss_sample_store_asset_t asset = forged_asset(100, 22050);
    ss_sample_pitch_t pitch;
    asset.schema_version = SS_STORE_SCHEMA_V1;
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_INVALID);
    asset.schema_version = SS_STORE_SCHEMA_V2;
    asset.manifest.format = 0;
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_INVALID);
    asset.manifest.format = SS_STORE_FORMAT_PCM16_MONO;
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_OK);
    asset.frame_count = 0;
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_INVALID);
    asset = forged_asset(100, 7999);
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_INVALID);
    asset = forged_asset(100, 192001);
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_INVALID);
}

static void root_cents_and_tonal_limits(void)
{
    ss_sample_store_asset_t asset;
    ss_sample_pitch_t pitch;
    asset = forged_asset(100, 22050);
    asset.manifest.root_cents = 99;
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_OK);
    CHECK(pitch.root_cents == 99);
    asset.manifest.root_cents = -99;
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_OK);
    CHECK(pitch.root_cents == -99);
    asset.manifest.root_cents = 100;
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_INVALID);
    asset.manifest.root_cents = -100;
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_INVALID);
    asset = forged_asset(100, 22050);
    asset.manifest.root_midi = 128;
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_INVALID);
    asset.manifest.root_midi = 127;
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_OK);
    asset = forged_asset(100, 22050);
    asset.manifest.tonal_mode = 2;
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_INVALID);
    asset.manifest.tonal_mode = 1;
    asset.manifest.root_midi = 69;
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_INVALID);
    asset.manifest.root_midi = SS_STORE_UNPITCHED_ROOT;
    asset.manifest.root_cents = 5;
    CHECK(ss_sample_asset_pitch(&asset, NULL, &pitch) == SS_AUDIO_INVALID);
}

static void loop_bounds_and_crossfade_clamp(void)
{
    ss_sample_store_asset_t asset = forged_asset(1000, 22050);
    ss_sample_asset_options_t o;
    ss_sample_loop_t loop;
    asset.manifest.loop_mode = 1;
    asset.manifest.loop_start = 100;
    asset.manifest.loop_end = 400;
    REQUIRE(ss_sample_asset_loop(&asset, NULL, &loop) == SS_AUDIO_OK);
    CHECK(loop.crossfade_frames == 64);
    memset(&o, 0, sizeof o);
    o.gain = 1.0f;
    o.crossfade_frames = 150;
    CHECK(ss_sample_asset_loop(&asset, &o, &loop) == SS_AUDIO_OK);
    CHECK(loop.crossfade_frames == 150);
    o.crossfade_frames = 151;
    CHECK(ss_sample_asset_loop(&asset, &o, &loop) == SS_AUDIO_OK);
    CHECK(loop.crossfade_frames == 150);
    o.crossfade_frames = UINT32_MAX;
    CHECK(ss_sample_asset_loop(&asset, &o, &loop) == SS_AUDIO_OK);
    CHECK(loop.crossfade_frames == 150);
    o.crossfade_frames = 0;
    CHECK(ss_sample_asset_loop(&asset, &o, &loop) == SS_AUDIO_OK);
    CHECK(loop.crossfade_frames == 0 && loop.enabled == 1);
    o.crossfade_frames = 1;
    CHECK(ss_sample_asset_loop(&asset, &o, &loop) == SS_AUDIO_OK);
    CHECK(loop.crossfade_frames == 1);

    /* Loop enorme: half > UINT32_MAX, ningún uint32 se acota. */
    asset = forged_asset(UINT64_MAX, 22050);
    asset.manifest.loop_mode = 1;
    asset.manifest.loop_start = 0;
    asset.manifest.loop_end = UINT64_MAX;
    o.crossfade_frames = UINT32_MAX;
    CHECK(ss_sample_asset_loop(&asset, &o, &loop) == SS_AUDIO_OK);
    CHECK(loop.crossfade_frames == UINT32_MAX);

    asset = forged_asset(1000, 22050);
    asset.manifest.loop_mode = 1;
    asset.manifest.loop_start = 400;
    asset.manifest.loop_end = 100;
    CHECK(ss_sample_asset_loop(&asset, NULL, &loop) == SS_AUDIO_RANGE);
    CHECK(loop.enabled == 0 && loop.start_frame == 0);
    asset.manifest.loop_start = 100;
    asset.manifest.loop_end = 1001;
    CHECK(ss_sample_asset_loop(&asset, NULL, &loop) == SS_AUDIO_RANGE);
    asset.manifest.loop_end = 101;
    CHECK(ss_sample_asset_loop(&asset, NULL, &loop) == SS_AUDIO_RANGE);
    asset.manifest.loop_end = 102;
    CHECK(ss_sample_asset_loop(&asset, NULL, &loop) == SS_AUDIO_OK);
    CHECK(loop.crossfade_frames == 1);
    asset.manifest.loop_mode = 2;
    CHECK(ss_sample_asset_loop(&asset, NULL, &loop) == SS_AUDIO_INVALID);
    asset.manifest.loop_mode = 0;
    asset.manifest.loop_start = 5;
    asset.manifest.loop_end = 0;
    CHECK(ss_sample_asset_loop(&asset, NULL, &loop) == SS_AUDIO_INVALID);
}

static void envelope_and_session_clamps(void)
{
    ss_sample_store_asset_t asset = forged_asset(100, 22050);
    ss_sample_asset_options_t o;
    ss_sample_voice_config_t config;
    memset(&o, 0, sizeof o);
    o.gain = 1.0f;
    o.attack_frames = UINT32_MAX;
    o.release_frames = UINT32_MAX;
    REQUIRE(ss_sample_asset_voice_config(&asset, &o, &config) == SS_AUDIO_OK);
    CHECK(config.attack_frames == SS_SAMPLE_ASSET_MAX_ENVELOPE_FRAMES);
    CHECK(config.release_frames == SS_SAMPLE_ASSET_MAX_ENVELOPE_FRAMES);
    o.attack_frames = 7;
    o.release_frames = 0;
    o.gain = -1.0f;
    REQUIRE(ss_sample_asset_voice_config(&asset, &o, &config) == SS_AUDIO_OK);
    CHECK(config.attack_frames == 7 && config.release_frames == 0);
    CHECK(config.gain == 0.0f);
    o.gain = 2.0f;
    REQUIRE(ss_sample_asset_voice_config(&asset, &o, &config) == SS_AUDIO_OK);
    CHECK(config.gain == 1.0f);
    o.gain = INFINITY;
    REQUIRE(ss_sample_asset_voice_config(&asset, &o, &config) == SS_AUDIO_OK);
    CHECK(config.gain == 1.0f);
    o.gain = -INFINITY;
    REQUIRE(ss_sample_asset_voice_config(&asset, &o, &config) == SS_AUDIO_OK);
    CHECK(config.gain == 0.0f);
    o.gain = NAN;
    CHECK(ss_sample_asset_voice_config(&asset, &o, &config) == SS_AUDIO_INVALID);
    CHECK(config.gain == 0.0f && config.attack_frames == 0);
    o.gain = 0.5f;
    o.target_cents = 1201;
    CHECK(ss_sample_asset_pitch(&asset, &o, &(ss_sample_pitch_t){0})
          == SS_AUDIO_INVALID);
    o.target_cents = -1201;
    CHECK(ss_sample_asset_pitch(&asset, &o, &(ss_sample_pitch_t){0})
          == SS_AUDIO_INVALID);
    o.target_cents = 0;
    o.user_cents = 1201;
    CHECK(ss_sample_asset_pitch(&asset, &o, &(ss_sample_pitch_t){0})
          == SS_AUDIO_INVALID);
    o.user_cents = -1201;
    CHECK(ss_sample_asset_pitch(&asset, &o, &(ss_sample_pitch_t){0})
          == SS_AUDIO_INVALID);
    o.user_cents = 1200;
    o.target_cents = -1200;
    CHECK(ss_sample_asset_pitch(&asset, &o, &(ss_sample_pitch_t){0})
          == SS_AUDIO_OK);
}

static void view_contract_rejects_stale_or_mismatched(void)
{
    ss_sample_store_asset_t asset = forged_asset(100, 22050);
    ss_sample_store_view_t view;
    ss_sample_voice_t voice;
    memset(&view, 0, sizeof view);
    view.pcm = bank_a;
    view.generation = asset.generation;
    view.frame_count = asset.frame_count;
    view.sample_rate_hz = asset.sample_rate_hz;
    REQUIRE(ss_sample_asset_voice_prepare(&voice, &asset, &view, 22050, NULL)
            == SS_AUDIO_OK);
    view.generation += 1;
    CHECK(ss_sample_asset_voice_prepare(&voice, &asset, &view, 22050, NULL)
          == SS_AUDIO_INVALID);
    CHECK(voice.cursor.active == 0 && voice.cursor.source.data == NULL);
    view.generation = asset.generation;
    view.frame_count -= 1;
    CHECK(ss_sample_asset_voice_prepare(&voice, &asset, &view, 22050, NULL)
          == SS_AUDIO_INVALID);
    view.frame_count = asset.frame_count;
    view.sample_rate_hz = 44100;
    CHECK(ss_sample_asset_voice_prepare(&voice, &asset, &view, 22050, NULL)
          == SS_AUDIO_INVALID);
    view.sample_rate_hz = asset.sample_rate_hz;
    view.pcm = NULL;
    CHECK(ss_sample_asset_voice_prepare(&voice, &asset, &view, 22050, NULL)
          == SS_AUDIO_INVALID);
    view.pcm = bank_a;
    CHECK(ss_sample_asset_voice_prepare(NULL, &asset, &view, 22050, NULL)
          == SS_AUDIO_INVALID);
    CHECK(ss_sample_asset_voice_prepare(&voice, NULL, &view, 22050, NULL)
          == SS_AUDIO_INVALID);
    CHECK(ss_sample_asset_voice_prepare(&voice, &asset, NULL, 22050, NULL)
          == SS_AUDIO_INVALID);
    CHECK(ss_sample_asset_pitch(&asset, NULL, NULL) == SS_AUDIO_INVALID);
    CHECK(ss_sample_asset_loop(&asset, NULL, NULL) == SS_AUDIO_INVALID);
    CHECK(ss_sample_asset_voice_config(&asset, NULL, NULL) == SS_AUDIO_INVALID);
}

static void rate_conversion_is_exact(void)
{
    ss_sample_store_asset_t asset = forged_asset(100, 22050);
    ss_sample_store_view_t view;
    ss_sample_voice_t voice;
    ss_sample_asset_options_t o;
    memset(&view, 0, sizeof view);
    view.pcm = bank_a;
    view.generation = asset.generation;
    view.frame_count = asset.frame_count;
    view.sample_rate_hz = asset.sample_rate_hz;
    asset.manifest.tonal_mode = 1;
    asset.manifest.root_midi = SS_STORE_UNPITCHED_ROOT;
    REQUIRE(ss_sample_asset_voice_prepare(&voice, &asset, &view, 44100, NULL)
            == SS_AUDIO_OK);
    CHECK(voice.cursor.step_q32 == (SS_SAMPLE_STEP_ONE >> 1));
    REQUIRE(ss_sample_asset_voice_prepare(&voice, &asset, &view, 22050, NULL)
            == SS_AUDIO_OK);
    CHECK(voice.cursor.step_q32 == SS_SAMPLE_STEP_ONE);

    /* Tonal en la raíz con tasas distintas: sólo el factor de tasa. */
    asset = forged_asset(100, 24000);
    view.sample_rate_hz = 24000;
    memset(&o, 0, sizeof o);
    o.target_midi = asset.manifest.root_midi;
    o.gain = 1.0f;
    REQUIRE(ss_sample_asset_voice_prepare(&voice, &asset, &view, 48000, &o)
            == SS_AUDIO_OK);
    CHECK(voice.cursor.step_q32 == (SS_SAMPLE_STEP_ONE >> 1));
}

static void end_to_end_render_loop_is_continuous(void)
{
    ss_sample_store_manifest_t m = manifest_base();
    ss_sample_store_asset_t asset;
    ss_sample_store_reader_t reader;
    ss_sample_store_view_t view;
    ss_sample_voice_t voice;
    ss_sample_asset_options_t o;
    int16_t pcm[100];
    float out[4000];
    uint32_t i, n;
    float peak, jump;
    double level;
    m.root_midi = 69;
    m.root_cents = 0;
    m.loop_mode = 1;
    m.loop_start = 0;
    m.loop_end = 100;
    /* 100 frames a 22050 Hz con período de 50 frames = 440 Hz. */
    for (i = 0; i < 100; ++i) {
        pcm[i] = (int16_t)lround(24000.0 * sin(6.2831853071795864769 * i / 50.0));
    }
    install_asset(pcm, 100, 22050, &m);
    read_active(&asset, &reader, &view);
    memset(&o, 0, sizeof o);
    o.target_midi = 81; /* +12 semitonos => 880 Hz con paso 2 */
    o.gain = 0.5f;
    o.attack_frames = 0;
    o.release_frames = 64;
    o.crossfade_frames = 50; /* igual a la mitad del loop */
    REQUIRE(ss_sample_asset_voice_prepare(&voice, &asset, &view, 44100, &o)
            == SS_AUDIO_OK);
    CHECK(voice.config.loop.crossfade_frames == 50 && voice.config.loop.enabled == 1);
    /* +12 st (×2) con 22050→44100 (×1/2) vuelve a paso 1: se lee una vez por
     * frame de salida y el seno de 440 Hz a 22050 suena a 880 Hz a 44100. */
    CHECK(voice.cursor.step_q32 == SS_SAMPLE_STEP_ONE);
    REQUIRE(ss_sample_voice_render(&voice, out, 4000, &n) == SS_AUDIO_OK);
    CHECK(n == 4000);
    peak = max_abs(out, 4000);
    jump = max_jump(out, 4000);
    level = rms(out, 4000);
    printf("asset render: peak=%.6f rms=%.6f max_jump=%.6f expected_rms=%.6f\n",
           (double)peak, level, (double)jump,
           0.5 * (24000.0 / 32768.0) / sqrt(2.0));
    CHECK(peak <= 0.5f && peak > 0.35f);
    CHECK(jump < 0.1f);
    CHECK(level > 0.24 && level < 0.28);
    REQUIRE(ss_sample_voice_note_off(&voice) == SS_AUDIO_OK);
    REQUIRE(ss_sample_voice_render(&voice, out, 200, &n) == SS_AUDIO_END);
    CHECK(n == 64 && out[63] == 0.0f && out[64] == 0.0f);
    CHECK(ss_sample_store_release(&store, &reader) == SS_STORE_OK);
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
    const ss_sample_store_backend_t backend = {
        .pcm = {bank_a, bank_b}, .capacity_frames = {FRAMES, FRAMES}
    };
    memset(&persist, 0, sizeof persist);
    CHECK(ss_sample_store_mount(&store, &persist, &backend, 1) == SS_STORE_OK);
    run("store_pitched_asset_drives_voice", store_pitched_asset_drives_voice);
    run("store_unpitched_asset_ignores_tonality",
        store_unpitched_asset_ignores_tonality);
    run("no_manifest_asset_is_rejected", no_manifest_asset_is_rejected);
    run("forged_v1_asset_is_rejected", forged_v1_asset_is_rejected);
    run("root_cents_and_tonal_limits", root_cents_and_tonal_limits);
    run("loop_bounds_and_crossfade_clamp", loop_bounds_and_crossfade_clamp);
    run("envelope_and_session_clamps", envelope_and_session_clamps);
    run("view_contract_rejects_stale_or_mismatched",
        view_contract_rejects_stale_or_mismatched);
    run("rate_conversion_is_exact", rate_conversion_is_exact);
    run("end_to_end_render_loop_is_continuous",
        end_to_end_render_loop_is_continuous);
    printf("asset: groups=%u checks=%u failures=%u\n", groups, checks, failures);
    return failures ? 1 : 0;
}
