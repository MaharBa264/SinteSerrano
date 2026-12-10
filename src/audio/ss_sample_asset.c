/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_sample_asset.h"

/* Mismos límites de tasa del modelo de almacén host; no son capacidad FM-1. */
#define SS_ASSET_MIN_RATE_HZ 8000u
#define SS_ASSET_MAX_RATE_HZ 192000u

/* Valida lo que el adaptador consume del asset: schema v2 con manifest, forma
 * tonal, límites del loop contra frame_count y tasa. No valida el nombre: la
 * reproducción no lo usa. INVALID para forma, RANGE para loop/frames. */
static ss_audio_result_t asset_valid(const ss_sample_store_asset_t *asset)
{
    const ss_sample_store_manifest_t *m;
    uint64_t length;
    if (asset == NULL) return SS_AUDIO_INVALID;
    if (asset->schema_version != SS_STORE_SCHEMA_V2) return SS_AUDIO_INVALID;
    if (asset->frame_count == 0 || asset->sample_rate_hz < SS_ASSET_MIN_RATE_HZ ||
        asset->sample_rate_hz > SS_ASSET_MAX_RATE_HZ) {
        return SS_AUDIO_INVALID;
    }
    m = &asset->manifest;
    if (m->format != SS_STORE_FORMAT_PCM16_MONO) return SS_AUDIO_INVALID;
    if (m->tonal_mode == 0) {
        if (m->root_midi > 127u || m->root_cents < -99 || m->root_cents > 99) {
            return SS_AUDIO_INVALID;
        }
    } else if (m->tonal_mode == 1) {
        if (m->root_midi != SS_STORE_UNPITCHED_ROOT || m->root_cents != 0) {
            return SS_AUDIO_INVALID;
        }
    } else {
        return SS_AUDIO_INVALID;
    }
    if (m->loop_mode == 0) {
        return m->loop_start == 0 && m->loop_end == 0 ?
            SS_AUDIO_OK : SS_AUDIO_INVALID;
    }
    if (m->loop_mode != 1) return SS_AUDIO_INVALID;
    if (m->loop_start >= m->loop_end || m->loop_end > asset->frame_count) {
        return SS_AUDIO_RANGE;
    }
    length = m->loop_end - m->loop_start;
    if (length < 2) return SS_AUDIO_RANGE;
    return SS_AUDIO_OK;
}

ss_audio_result_t ss_sample_asset_pitch(const ss_sample_store_asset_t *asset,
                                        const ss_sample_asset_options_t *options,
                                        ss_sample_pitch_t *out)
{
    ss_sample_pitch_t pitch = {0};
    ss_audio_result_t result;
    uint8_t target;
    int16_t target_cents = 0, user_cents = 0;
    if (out == NULL) return SS_AUDIO_INVALID;
    *out = (ss_sample_pitch_t){0};
    result = asset_valid(asset);
    if (result != SS_AUDIO_OK) return result;
    if (options != NULL) {
        /* target_midi es uint8: >127 es el único valor inválido posible. */
        if (options->target_midi > 127u ||
            options->target_cents < -1200 || options->target_cents > 1200 ||
            options->user_cents < -1200 || options->user_cents > 1200) {
            return SS_AUDIO_INVALID;
        }
        target = options->target_midi;
        target_cents = options->target_cents;
        user_cents = options->user_cents;
    } else {
        target = asset->manifest.tonal_mode == 0 ?
            asset->manifest.root_midi : SS_SAMPLE_ASSET_DEFAULT_TARGET_MIDI;
    }
    if (asset->manifest.tonal_mode == 0) {
        pitch.tonal = 1;
        pitch.root_midi = asset->manifest.root_midi;
        pitch.root_cents = asset->manifest.root_cents;
    } else {
        /* Sin tono: la raíz del registro es 0xFF y sample_cursor la ignora.
         * Se deja cero para no exponer un MIDI de relleno como raíz. */
        pitch.tonal = 0;
    }
    pitch.target_midi = target;
    pitch.target_cents = target_cents;
    pitch.user_cents = user_cents;
    *out = pitch;
    return SS_AUDIO_OK;
}

ss_audio_result_t ss_sample_asset_loop(const ss_sample_store_asset_t *asset,
                                       const ss_sample_asset_options_t *options,
                                       ss_sample_loop_t *out)
{
    ss_sample_loop_t loop = {0};
    ss_audio_result_t result;
    uint64_t half;
    uint32_t crossfade;
    if (out == NULL) return SS_AUDIO_INVALID;
    *out = (ss_sample_loop_t){0};
    result = asset_valid(asset);
    if (result != SS_AUDIO_OK) return result;
    if (asset->manifest.loop_mode == 0) return SS_AUDIO_OK;
    loop.enabled = 1;
    loop.start_frame = asset->manifest.loop_start;
    loop.end_frame = asset->manifest.loop_end;
    crossfade = options != NULL ? options->crossfade_frames :
        SS_SAMPLE_ASSET_DEFAULT_CROSSFADE_FRAMES;
    half = (loop.end_frame - loop.start_frame) >> 1; /* /2 sin división */
    /* Si half > UINT32_MAX ningún uint32 pedido puede superarlo. */
    if (half <= UINT32_MAX && (uint64_t)crossfade > half) {
        crossfade = (uint32_t)half;
    }
    loop.crossfade_frames = crossfade;
    *out = loop;
    return SS_AUDIO_OK;
}

static uint32_t envelope_clamped(uint32_t frames)
{
    return frames > SS_SAMPLE_ASSET_MAX_ENVELOPE_FRAMES ?
        SS_SAMPLE_ASSET_MAX_ENVELOPE_FRAMES : frames;
}

ss_audio_result_t ss_sample_asset_voice_config(
    const ss_sample_store_asset_t *asset,
    const ss_sample_asset_options_t *options,
    ss_sample_voice_config_t *out)
{
    ss_sample_voice_config_t config = {{0, 0, 0, 0}, 0, 0, 1.0f};
    ss_audio_result_t result;
    float gain;
    if (out == NULL) return SS_AUDIO_INVALID;
    *out = (ss_sample_voice_config_t){{0, 0, 0, 0}, 0, 0, 0.0f};
    result = ss_sample_asset_loop(asset, options, &config.loop);
    if (result != SS_AUDIO_OK) return result;
    if (options == NULL) {
        config.attack_frames = 0;
        config.release_frames = 0;
        config.gain = 1.0f;
        *out = config;
        return SS_AUDIO_OK;
    }
    config.attack_frames = envelope_clamped(options->attack_frames);
    config.release_frames = envelope_clamped(options->release_frames);
    gain = options->gain;
    if (gain < 0.0f) gain = 0.0f;
    else if (gain > 1.0f) gain = 1.0f;
    /* NaN no cumple ninguna comparación y sobrevive al recorte: se rechaza.
     * Los infinitos ya quedaron acotados a 0 o 1. */
    if (!(gain >= 0.0f && gain <= 1.0f)) return SS_AUDIO_INVALID;
    config.gain = gain;
    *out = config;
    return SS_AUDIO_OK;
}

ss_audio_result_t ss_sample_asset_voice_prepare(
    ss_sample_voice_t *voice, const ss_sample_store_asset_t *asset,
    const ss_sample_store_view_t *view, uint32_t output_rate_hz,
    const ss_sample_asset_options_t *options)
{
    ss_sample_voice_t candidate = {0};
    ss_pcm_source_t source;
    ss_sample_pitch_t pitch;
    ss_sample_voice_config_t config;
    ss_audio_result_t result;
    if (voice == NULL) return SS_AUDIO_INVALID;
    *voice = (ss_sample_voice_t){0};
    result = ss_sample_asset_pitch(asset, options, &pitch);
    if (result == SS_AUDIO_OK) {
        result = ss_sample_asset_voice_config(asset, options, &config);
    }
    if (result != SS_AUDIO_OK) return result;
    /* La vista debe ser de la MISMA generación y describir los mismos frames y
     * tasa que el registro; si no, el manifest no aplica al PCM prestado. */
    if (view == NULL || view->pcm == NULL ||
        view->generation != asset->generation ||
        view->frame_count != asset->frame_count ||
        view->sample_rate_hz != asset->sample_rate_hz) {
        return SS_AUDIO_INVALID;
    }
    result = ss_pcm_source_init(&source, view->pcm, view->frame_count,
                                view->sample_rate_hz);
    if (result == SS_AUDIO_OK) {
        result = ss_sample_voice_prepare(&candidate, &source, output_rate_hz,
                                         &pitch, &config);
    }
    if (result == SS_AUDIO_OK) *voice = candidate;
    return result;
}
