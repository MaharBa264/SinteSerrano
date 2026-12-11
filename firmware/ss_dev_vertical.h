/* SPDX-License-Identifier: GPL-3.0-only */
#ifndef SS_DEV_VERTICAL_H
#define SS_DEV_VERTICAL_H

#include "ss_control.h"
#include "ss_dev_voice.h"
#include "ss_chaca.h"

enum { SS_DEV_WHITE_KEYS = 16, SS_DEV_BLOCK = 256 };

typedef struct {
    ss_bridge_t bridge;
    ss_control_owner_t control;
    ss_control_queue_t commands;
    ss_control_report_t report;
    ss_safety_mailbox_t mailbox;
    ss_safety_consumer_t safety;
    ss_event_ring_t ring;
    ss_bridge_event_t events[SS_EVENT_RING_SIZE];
    ss_dev_voice_t voice;
    ss_chaca_t chaca;
    uint32_t chaca_seed, chaca_mask;
    bool chaca_started;
    ss_dev_sample_link_t *samples;
    uint64_t whole_tick;
    uint32_t phase;
    uint32_t rate;
    uint16_t previous_keys;
    uint16_t panic_token;
    bool ready;
    bool render_started;
} ss_dev_vertical_t;

/* Estado DEV de dueño único. Inicializar antes de activar el render.
 * El llamador toma una sola lectura alineada de teclas y token por bloque. */
bool ss_dev_vertical_init(ss_dev_vertical_t *dev, uint32_t rate);
/* Sólo durante init, antes del primer render. Link aún cero conserva demo. */
void ss_dev_vertical_chaca(ss_dev_vertical_t *dev, uint32_t seed, uint32_t mask);
bool ss_dev_vertical_attach_samples(ss_dev_vertical_t *dev, ss_dev_sample_link_t *link);
void ss_dev_vertical_render(ss_dev_vertical_t *dev, int32_t *stereo,
    uint32_t frames, uint32_t gain_q12, uint16_t keys, uint16_t panic_token);

#endif
