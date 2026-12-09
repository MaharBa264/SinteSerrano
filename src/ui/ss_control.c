/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_control.h"

ss_bridge_result_t ss_control_key_role(uint8_t key, ss_control_role_t *role,
                                       int32_t *white_index, uint8_t *fx)
{
    /* Do Do# Re Re# Mi Fa Fa# Sol Sol# La La# Si. */
    static const int8_t white[12] = {0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6};
    static const int8_t black[12] = {-1, 0, -1, 1, -1, -1, 2, -1, 3, -1, 4, -1};
    if (role == NULL || white_index == NULL || fx == NULL) return SS_BRIDGE_INVALID;
    if (key >= SS_CONTROL_KEYS) return SS_BRIDGE_RANGE;
    unsigned pc = key % 12u, octave = key / 12u;
    if (white[pc] >= 0) {
        *role = SS_CONTROL_NOTE;
        *white_index = (int32_t)(octave * 7u) + white[pc];
    } else {
        *role = SS_CONTROL_FX;
        *fx = (uint8_t)black[pc];
    }
    return SS_BRIDGE_OK;
}

void ss_control_queue_init(ss_control_queue_t *queue)
{
    *queue = (ss_control_queue_t){0};
}

static uint32_t popcount32(uint32_t v)
{
    uint32_t n = 0;
    for (; v != 0; v &= v - 1) ++n;
    return n;
}

static void enqueue(ss_control_queue_t *queue, ss_control_command_t command)
{
    queue->slots[queue->head & (SS_CONTROL_QUEUE_SIZE - 1)] = command;
    ++queue->head; /* Después del payload. */
}

ss_bridge_result_t ss_control_push(ss_control_queue_t *queue, ss_control_command_t command)
{
    if (queue == NULL) return SS_BRIDGE_INVALID;
    uint32_t used = queue->head - queue->tail;
    uint32_t room = SS_CONTROL_QUEUE_SIZE - used;
    uint32_t reserved = popcount32(queue->held_mask);
    switch (command.kind) {
    case SS_CONTROL_KEY_DOWN: {
        if (command.key >= SS_CONTROL_KEYS) return SS_BRIDGE_RANGE;
        if (command.velocity == 0 || command.velocity > 127) return SS_BRIDGE_RANGE;
        uint32_t bit = UINT32_C(1) << command.key;
        if (queue->held_mask & bit) return SS_BRIDGE_OK;
        /* Este DOWN, su UP futuro y los UP ya reservados. */
        if (room < reserved + 2) return SS_BRIDGE_CAPACITY;
        enqueue(queue, command);
        queue->held_mask |= bit;
        return SS_BRIDGE_OK;
    }
    case SS_CONTROL_KEY_UP: {
        if (command.key >= SS_CONTROL_KEYS) return SS_BRIDGE_RANGE;
        uint32_t bit = UINT32_C(1) << command.key;
        if (!(queue->held_mask & bit)) return SS_BRIDGE_OK;
        enqueue(queue, command); /* Siempre cabe: estaba reservado. */
        queue->held_mask &= ~bit;
        return SS_BRIDGE_OK;
    }
    case SS_CONTROL_SCALE:
    case SS_CONTROL_PANIC:
        if (room < reserved + 1) return SS_BRIDGE_CAPACITY;
        enqueue(queue, command);
        return SS_BRIDGE_OK;
    default:
        return SS_BRIDGE_INVALID;
    }
}

ss_bridge_result_t ss_control_owner_init(ss_control_owner_t *owner, ss_bridge_t *bridge,
    const ss_music_scale_snapshot_t *scale, uint64_t tick)
{
    if (owner == NULL || bridge == NULL || scale == NULL) return SS_BRIDGE_INVALID;
    ss_control_owner_t candidate = {.scale = *scale, .scale_revision = scale->revision};
    ss_bridge_result_t result = ss_manual_session_init(&candidate.session, bridge, scale, tick);
    if (result != SS_BRIDGE_OK) return result;
    candidate.session_ready = true;
    *owner = candidate;
    return SS_BRIDGE_OK;
}

static void note_update(const ss_music_live_update_t *update, ss_control_report_t *report)
{
    if (update->action.kind == SS_MUSIC_LIVE_ACTION_ON) ++report->notes_on;
    if (update->action.kind == SS_MUSIC_LIVE_ACTION_OFF) ++report->notes_off;
    if (update->closed_motif_id != 0) {
        ++report->motifs;
        report->last_motif_id = update->closed_motif_id;
    }
}

static uint64_t session_tick(const ss_control_owner_t *owner, uint64_t tick)
{
    uint64_t last = owner->session.live.last_tick;
    return tick < last ? last : tick;
}

/* Tras un cambio de epoch la sesión vieja ya no es válida. */
static void refresh_session(ss_control_owner_t *owner, ss_bridge_t *bridge,
                            uint64_t now_tick, ss_control_report_t *report)
{
    if (owner->session_ready && owner->session.epoch != bridge->epoch) {
        owner->session_ready = false;
    }
    if (owner->session_ready || ss_bridge_recovering(bridge)) return;
    ss_manual_session_t fresh;
    if (ss_manual_session_init(&fresh, bridge, &owner->scale, now_tick) == SS_BRIDGE_OK) {
        owner->session = fresh;
        owner->session_ready = true;
        ++report->session_resets;
    }
}

static void handle(ss_control_owner_t *owner, ss_bridge_t *bridge,
                   ss_safety_mailbox_t *mailbox, const ss_control_command_t *command,
                   uint64_t now_tick, ss_control_report_t *report)
{
    ss_music_live_update_t update;
    ss_control_role_t role;
    int32_t white_index = 0;
    uint8_t fx = 0;
    switch (command->kind) {
    case SS_CONTROL_KEY_DOWN:
    case SS_CONTROL_KEY_UP:
        if (ss_control_key_role(command->key, &role, &white_index, &fx) != SS_BRIDGE_OK) {
            ++report->invalid;
            return;
        }
        if (role == SS_CONTROL_FX) {
            uint8_t bit = (uint8_t)(1u << fx);
            if (command->kind == SS_CONTROL_KEY_DOWN && !(owner->fx_held_mask & bit)) {
                owner->fx_held_mask |= bit;
                ++report->fx_down;
            } else if (command->kind == SS_CONTROL_KEY_UP && (owner->fx_held_mask & bit)) {
                owner->fx_held_mask &= (uint8_t)~bit;
                ++report->fx_up;
            }
            return;
        }
        if (!owner->session_ready) {
            if (command->kind == SS_CONTROL_KEY_DOWN) ++report->rejected;
            return;
        }
        if (command->kind == SS_CONTROL_KEY_DOWN) {
            if (ss_manual_session_down(&owner->session, command->key, white_index,
                    command->velocity, session_tick(owner, command->tick), &update) ==
                SS_BRIDGE_OK) {
                note_update(&update, report);
            } else {
                ++report->rejected;
            }
        } else if (ss_manual_session_up(&owner->session, command->key,
                       session_tick(owner, command->tick), &update) == SS_BRIDGE_OK) {
            note_update(&update, report);
        } else {
            ++report->invalid;
        }
        return;
    case SS_CONTROL_SCALE: {
        ss_music_scale_snapshot_t next;
        if (owner->scale_revision == UINT32_MAX ||
            ss_music_scale_init(&next, (ss_music_scale_id_t)command->scale_id,
                                command->root_midi, owner->scale_revision + 1) != SS_MUSIC_OK) {
            ++report->invalid;
            return;
        }
        if (owner->session_ready &&
            ss_manual_session_scale(&owner->session, &next,
                session_tick(owner, command->tick), &update) != SS_BRIDGE_OK) {
            ++report->invalid;
            return;
        }
        if (owner->session_ready) note_update(&update, report);
        owner->scale = next;
        owner->scale_revision = next.revision;
        return;
    }
    case SS_CONTROL_PANIC:
        if (ss_bridge_request_all_off(bridge, mailbox) != SS_BRIDGE_OK) {
            ++report->invalid;
            return;
        }
        owner->session_ready = false;
        (void)now_tick;
        return;
    default:
        ++report->invalid;
        return;
    }
}

ss_bridge_result_t ss_control_drain(ss_control_owner_t *owner, ss_control_queue_t *queue,
    ss_bridge_t *bridge, ss_safety_mailbox_t *mailbox, uint64_t now_tick,
    ss_control_report_t *report)
{
    if (owner == NULL || queue == NULL || bridge == NULL || mailbox == NULL ||
        report == NULL) {
        return SS_BRIDGE_INVALID;
    }
    refresh_session(owner, bridge, now_tick, report);
    while (queue->tail != queue->head) {
        ss_control_command_t command = queue->slots[queue->tail & (SS_CONTROL_QUEUE_SIZE - 1)];
        ++queue->tail;
        handle(owner, bridge, mailbox, &command, now_tick, report);
    }
    if (owner->session_ready) {
        ss_music_live_update_t update;
        if (ss_manual_session_poll(&owner->session,
                session_tick(owner, now_tick), &update) == SS_BRIDGE_OK) {
            note_update(&update, report);
        }
    }
    report->fx_held_mask = owner->fx_held_mask;
    return SS_BRIDGE_OK;
}
