/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_dev_vertical.h"
#include "ss_mem.h"

bool ss_dev_vertical_init(ss_dev_vertical_t *dev, uint32_t rate)
{
    if (dev == NULL) return false;
    ss_mem_set(dev, 0, sizeof *dev);
    ss_music_tempo_t tempo = {rate, 120000, SS_MUSIC_QUARTER};
    ss_music_scale_snapshot_t scale;
    dev->rate = rate;
    if (ss_music_scale_init(&scale, SS_MUSIC_IONIAN, 60, 1) != SS_MUSIC_OK ||
        ss_bridge_init(&dev->bridge, tempo, 0, 0, 1) != SS_BRIDGE_OK ||
        ss_control_owner_init(&dev->control, &dev->bridge, &scale, 0) != SS_BRIDGE_OK ||
        ss_safety_init(&dev->ring, &dev->mailbox, &dev->safety, 1) != SS_BRIDGE_OK) return false;
    ss_control_queue_init(&dev->commands);
    if (ss_dev_voice_init(&dev->voice, rate) != SS_DEV_VOICE_OK) return false;
    dev->ready = true;
    return true;
}

bool ss_dev_vertical_attach_samples(ss_dev_vertical_t *dev, ss_dev_sample_link_t *link)
{
    if (dev == NULL || !dev->ready || dev->render_started || link == NULL) return false;
    dev->samples = link;
    return true;
}

void ss_dev_vertical_chaca(ss_dev_vertical_t *dev, uint32_t seed, uint32_t mask)
{
    if (!dev || !dev->ready) return;
    if (!dev->chaca_started || seed != dev->chaca_seed) {
        ss_chaca_init(&dev->chaca, dev->rate, seed);
        dev->chaca_seed = seed;
        dev->chaca_started = true;
    }
    dev->chaca_mask = mask & 3u;
}

static void all_off(void *context)
{
    ss_dev_vertical_t *dev = context;
    ss_dev_voice_all_off(&dev->voice, dev->mailbox.request);
}

static bool request_panic(ss_dev_vertical_t *dev)
{
    ss_control_queue_init(&dev->commands);
    dev->control.session_ready = false;
    return ss_bridge_request_all_off(&dev->bridge, &dev->mailbox) == SS_BRIDGE_OK;
}

static bool input(ss_dev_vertical_t *dev, uint16_t keys, uint16_t token, uint64_t tick)
{
    static const uint8_t white[] = {0, 2, 4, 5, 7, 9, 11};
    uint16_t changed = dev->previous_keys ^ keys;
    dev->previous_keys = keys; /* Parked keys are not replayed after recovery. */
    if (token != dev->panic_token) {
        dev->panic_token = token;
        return request_panic(dev);
    }
    if (ss_bridge_recovering(&dev->bridge)) return true;

    /* Send all releases first. New attacks cannot occupy their reservations. */
    for (unsigned pass = 0; pass < 2; ++pass) {
        uint32_t mask = changed & (pass ? keys : (uint16_t)~keys);
        for (unsigned i = 0; i < SS_DEV_WHITE_KEYS; ++i) {
            if (!(mask & (1u << i))) continue;
            ss_control_command_t cmd = {
                .tick = tick, .kind = pass ? SS_CONTROL_KEY_DOWN : SS_CONTROL_KEY_UP,
                .key = (uint8_t)(12 * (i / 7) + white[i % 7]), .velocity = 100
            };
            if (ss_control_push(&dev->commands, cmd) != SS_BRIDGE_OK) return request_panic(dev);
        }
    }
    return true;
}

static bool render_block(ss_dev_vertical_t *dev, int32_t *out, uint32_t n,
                         uint32_t gain_q12, uint16_t keys, uint16_t panic_token)
{
    if (dev->samples != NULL) {
        ss_dev_sample_result_t result = ss_dev_sample_link_audio_begin(dev->samples, &dev->voice);
        if (result != SS_DEV_SAMPLE_OK && result != SS_DEV_SAMPLE_IGNORED) return false;
    }
    /* Ceil on the input timeline. The bridge emits live input at next_frame. */
    uint64_t tick = dev->whole_tick + (dev->phase != 0);
    uint64_t first = dev->bridge.next_frame;
    size_t published;
    if (!input(dev, keys, panic_token, tick) ||
        ss_control_drain(&dev->control, &dev->commands, &dev->bridge,
                         &dev->mailbox, tick, &dev->report) != SS_BRIDGE_OK) return false;
    ss_safety_begin_block(&dev->safety, &dev->mailbox, &dev->ring, all_off, dev);
    if (ss_bridge_publish(&dev->bridge, n, &dev->ring, &dev->mailbox, &published) != SS_BRIDGE_OK) return false;
    ss_safety_begin_block(&dev->safety, &dev->mailbox, &dev->ring, all_off, dev);
    size_t count = ss_safety_take(&dev->safety, &dev->ring, dev->bridge.next_frame,
                                  dev->events, SS_EVENT_RING_SIZE);
    uint32_t at = 0;
    for (size_t i = 0; i < count; ++i) {
        const ss_bridge_event_t *event = &dev->events[i];
        if (event->audio_frame < first + at) return false;
        uint32_t next = (uint32_t)(event->audio_frame - first);
        if (next > at) ss_dev_voice_render(&dev->voice, out + 2 * at, next - at, gain_q12);
        (void)ss_dev_voice_event(&dev->voice, event);
        at = next;
    }
    ss_dev_voice_render(&dev->voice, out + 2 * at, n - at, gain_q12);
    if (dev->samples != NULL)
        (void)ss_dev_sample_link_audio_end(dev->samples, &dev->voice);
    if (dev->chaca_started) {
        int32_t gain = (int32_t)(gain_q12 > 4096u ? 4096u : gain_q12);
        for (uint32_t i = 0; i < n; ++i) {
            int32_t bombo, guitar;
            ss_chaca_frame(&dev->chaca, &bombo, &guitar);
            /* Balance fijo de escena: el parche marca el cruce y el lead
             * conserva su nivel al silenciar o reactivar otras partes. */
            int32_t mix = ((dev->chaca_mask & 1u) ? bombo * 5 / 4 : 0)
                        + ((dev->chaca_mask & 2u) ? guitar * 7 / 8 : 0);
            mix = (mix / 16) * gain / 256;
            out[i * 2] = out[i * 2] * 3 / 4 + mix;
            out[i * 2 + 1] = out[i * 2 + 1] * 3 / 4 + mix;
        }
    }
    /* 120 negras/min × 96 ticks/negra; n nunca supera 256. */
    uint32_t phase = dev->phase + 192u * n;
    dev->whole_tick += phase / dev->rate;
    dev->phase = phase % dev->rate;
    return true;
}

void ss_dev_vertical_render(ss_dev_vertical_t *dev, int32_t *stereo,
    uint32_t frames, uint32_t gain_q12, uint16_t keys, uint16_t panic_token)
{
    if (stereo == NULL || (frames != 0 && SIZE_MAX / frames < 2u * sizeof *stereo)) return;
    if (dev != NULL && frames != 0) dev->render_started = true;
    while (frames != 0) {
        uint32_t n = frames > SS_DEV_BLOCK ? SS_DEV_BLOCK : frames;
        if (dev == NULL || !dev->ready || !render_block(dev, stereo, n, gain_q12, keys, panic_token)) {
            if (dev != NULL) {
                (void)ss_dev_voice_all_off(&dev->voice, dev->voice.epoch);
                if (dev->samples != NULL)
                    (void)ss_dev_sample_link_audio_end(dev->samples, &dev->voice);
                dev->ready = false;
            }
            for (uint32_t i = 0; i < 2 * n; ++i) stereo[i] = 0;
        }
        stereo += 2 * n;
        frames -= n;
    }
}
