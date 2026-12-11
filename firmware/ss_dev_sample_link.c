/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_dev_sample_link.h"
#include "ss_dev_voice.h"
#include "ss_mem.h"

#define LINK_MAGIC UINT32_C(0x53534c31)
#ifdef _MSC_VER
#include <intrin.h>
#define LINK_PUBLISH() _ReadWriteBarrier()
#else
#define LINK_PUBLISH() __asm__ __volatile__("" ::: "memory")
#endif

static ss_dev_sample_link_t global_link;

ss_dev_sample_link_t *ss_dev_sample_link_global(void) { return &global_link; }

static int ready(const ss_dev_sample_link_t *link)
{
    if (!link || link->initialized != LINK_MAGIC) return 0;
    LINK_PUBLISH();
    return 1;
}

ss_dev_sample_result_t ss_dev_sample_link_init(ss_dev_sample_link_t *link,
    ss_sample_store_t *store, uint32_t rate)
{
    if (!link || !store || rate < 8000u || rate > 192000u)
        return SS_DEV_SAMPLE_INVALID;
    ss_mem_set(link, 0, sizeof *link);
    link->store = store;
    link->output_rate_hz = rate;
    LINK_PUBLISH();
    link->initialized = LINK_MAGIC; /* audio puede haber empezado con demo */
    return SS_DEV_SAMPLE_OK;
}

ss_dev_sample_result_t ss_dev_sample_link_reclaim(ss_dev_sample_link_t *link)
{
    uint32_t request, ack, refs;
    int released = 0;
    if (!ready(link)) return SS_DEV_SAMPLE_INVALID;
    request = link->request_token;
    ack = link->ack_token;
    LINK_PUBLISH();
    if (request == 0 || ack != request) return SS_DEV_SAMPLE_IGNORED;
    refs = link->refs_mask;
    LINK_PUBLISH();
    if (refs & ~UINT32_C(3)) return SS_DEV_SAMPLE_INVALID;
    for (unsigned bank = 0; bank < 2; ++bank) {
        ss_dev_sample_slot_t *slot = &link->slots[bank];
        if (!slot->leased || slot->token == request || (refs & (1u << bank)))
            continue;
        link->last_store_result = ss_sample_store_release(link->store, &slot->reader);
        if (link->last_store_result != SS_STORE_OK) return SS_DEV_SAMPLE_STORE_ERROR;
        slot->leased = 0;
        slot->token = 0;
        released = 1;
    }
    return released ? SS_DEV_SAMPLE_OK : SS_DEV_SAMPLE_IGNORED;
}

ss_dev_sample_result_t ss_dev_sample_link_publish(ss_dev_sample_link_t *link)
{
    ss_sample_store_asset_t asset;
    ss_sample_store_view_t view;
    ss_sample_store_reader_t reader = {0};
    ss_dev_sample_desc_t desc = {0};
    ss_sample_asset_options_t options = {0};
    ss_dev_sample_result_t reclaimed;
    ss_store_result_t stored;
    ss_audio_result_t audio;
    int bank;
    if (!ready(link)) return SS_DEV_SAMPLE_INVALID;
    /* Sólo el dueño main puede observar estas metadata sin acceso al PCM.
     * Mantener este fast path ANTES de active_asset/acquire/view (hacen CRC). */
    bank = link->store->active_bank;
    if (bank == -1) return SS_DEV_SAMPLE_EMPTY;
    if (bank < -1 || bank > 1) return SS_DEV_SAMPLE_INVALID;
    if (link->published_generation != 0 &&
        link->store->persist->records[bank].generation == link->published_generation)
        return SS_DEV_SAMPLE_IGNORED;
    if (link->last_token == UINT32_MAX) return SS_DEV_SAMPLE_OVERFLOW;
    reclaimed = ss_dev_sample_link_reclaim(link);
    if (reclaimed != SS_DEV_SAMPLE_OK && reclaimed != SS_DEV_SAMPLE_IGNORED)
        return reclaimed;
    stored = ss_sample_store_active_asset(link->store, &asset);
    if (stored != SS_STORE_OK) {
        link->last_store_result = stored;
        return SS_DEV_SAMPLE_STORE_ERROR;
    }
    stored = ss_sample_store_acquire(link->store, &reader);
    if (stored != SS_STORE_OK) {
        link->last_store_result = stored;
        return SS_DEV_SAMPLE_STORE_ERROR;
    }
    stored = ss_sample_store_view(link->store, &reader, &view);
    if (stored != SS_STORE_OK) goto store_error;
    if (view.generation != asset.generation || view.frame_count != asset.frame_count ||
        view.sample_rate_hz != asset.sample_rate_hz ||
        view.pcm != link->store->backend.pcm[bank] || link->slots[bank].leased) {
        stored = SS_STORE_CONFLICT;
        goto store_error;
    }
    options.target_midi = asset.manifest.tonal_mode == 0 ?
        asset.manifest.root_midi : SS_SAMPLE_ASSET_DEFAULT_TARGET_MIDI;
    options.attack_frames = (link->output_rate_hz + 199u) / 200u;
    options.release_frames = (link->output_rate_hz * 3u + 99u) / 100u;
    options.crossfade_frames = SS_SAMPLE_ASSET_DEFAULT_CROSSFADE_FRAMES;
    options.gain = 1.0f;
    audio = ss_sample_asset_pitch(&asset, &options, &desc.pitch);
    if (audio == SS_AUDIO_OK)
        audio = ss_sample_asset_voice_config(&asset, &options, &desc.config);
    if (audio == SS_AUDIO_OK)
        audio = ss_pcm_source_init(&desc.source, view.pcm, view.frame_count, view.sample_rate_hz);
    if (audio != SS_AUDIO_OK) {
        link->last_audio_result = audio;
        stored = ss_sample_store_release(link->store, &reader);
        link->last_store_result = stored;
        return stored == SS_STORE_OK ? SS_DEV_SAMPLE_AUDIO_ERROR : SS_DEV_SAMPLE_STORE_ERROR;
    }
    desc.generation = view.generation;
    desc.output_rate_hz = link->output_rate_hz;
    desc.bank_mask = 1u << (unsigned)bank;
    ss_mem_copy(&link->slots[bank].desc, &desc, sizeof desc);
    link->slots[bank].reader = reader;
    link->slots[bank].leased = 1;
    link->slots[bank].token = ++link->last_token;
    link->published_generation = view.generation;
    link->last_store_result = SS_STORE_OK;
    link->last_audio_result = SS_AUDIO_OK;
    LINK_PUBLISH();
    link->request_token = link->last_token;
    return SS_DEV_SAMPLE_OK;

store_error:
    link->last_store_result = stored;
    (void)ss_sample_store_release(link->store, &reader);
    return SS_DEV_SAMPLE_STORE_ERROR;
}

ss_dev_sample_result_t ss_dev_sample_link_audio_begin(ss_dev_sample_link_t *link,
    struct ss_dev_voice *voice)
{
    uint32_t request;
    if (!link || !voice) return SS_DEV_SAMPLE_INVALID;
    if (!ready(link)) return SS_DEV_SAMPLE_IGNORED;
    request = link->request_token;
    LINK_PUBLISH();
    if (request != voice->sample_token) {
        unsigned bank;
        for (bank = 0; bank < 2; ++bank)
            if (link->slots[bank].token == request && request != 0) break;
        if (bank == 2) return SS_DEV_SAMPLE_INVALID;
        if (ss_dev_voice_select_sample(voice, &link->slots[bank].desc, request) != SS_DEV_VOICE_OK)
            return SS_DEV_SAMPLE_AUDIO_ERROR;
    }
    return ss_dev_sample_link_audio_end(link, voice);
}

ss_dev_sample_result_t ss_dev_sample_link_audio_end(ss_dev_sample_link_t *link,
    const struct ss_dev_voice *voice)
{
    if (!link || !voice) return SS_DEV_SAMPLE_INVALID;
    if (!ready(link)) return SS_DEV_SAMPLE_IGNORED;
    link->refs_mask = ss_dev_voice_sample_refs(voice);
    LINK_PUBLISH();
    link->ack_token = voice->sample_token;
    return SS_DEV_SAMPLE_OK;
}
