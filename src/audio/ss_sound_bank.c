/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_sound_bank.h"

/* Orden de menú dentro de cada capa; el primero es el de defecto. */
static const ss_sound_info_t sounds[] = {
    {SS_SOUND_GUITARRA, 1u, 1u, 0u, "Guitarra"},
    {SS_SOUND_CHARANGO, 1u, 1u, 0u, "Charango"},
    {SS_SOUND_TECLADO, 1u, 1u, 0u, "Teclado"},
    {SS_SOUND_BORDON, 2u, 1u, 0u, "Bordon"},
    {SS_SOUND_BAJO_ELECTRICO, 2u, 1u, 0u, "Bajo electrico"},
    {SS_SOUND_BAJO_SINTE, 2u, 1u, 0u, "Bajo sinte"},
    {SS_SOUND_KIT_LEGUERO, 3u, 0u, 1u, "Bombo leguero"},
    {SS_SOUND_KIT_ELECTRONICO, 3u, 0u, 1u, "Electronico"},
    {SS_SOUND_KIT_CAJON, 3u, 0u, 1u, "Cajon"},
    {SS_SOUND_VIOLIN, 4u, 1u, 0u, "Violin"},
    {SS_SOUND_QUENA, 4u, 1u, 0u, "Quena"},
    {SS_SOUND_ACORDEON, 4u, 1u, 0u, "Acordeon"},
    {SS_SOUND_SINTE, 4u, 1u, 0u, "Sinte"}
};

#define N_SOUNDS (sizeof sounds / sizeof sounds[0])

size_t ss_sound_count(uint8_t layer)
{
    size_t i, n = 0u;
    for (i = 0u; i < N_SOUNDS; ++i) n += sounds[i].layer == layer;
    return n;
}

ss_audio_result_t ss_sound_at(uint8_t layer, size_t index, ss_sound_info_t *out)
{
    size_t i, k = 0u;
    if (!out) return SS_AUDIO_INVALID;
    for (i = 0u; i < N_SOUNDS; ++i) {
        if (sounds[i].layer != layer) continue;
        if (k++ == index) { *out = sounds[i]; return SS_AUDIO_OK; }
    }
    return SS_AUDIO_RANGE;
}

ss_audio_result_t ss_sound_find(uint8_t id, ss_sound_info_t *out)
{
    size_t i;
    if (!out || id == SS_SOUND_NONE) return SS_AUDIO_INVALID;
    for (i = 0u; i < N_SOUNDS; ++i)
        if (sounds[i].id == id) { *out = sounds[i]; return SS_AUDIO_OK; }
    return SS_AUDIO_INVALID;
}

uint8_t ss_sound_default(uint8_t layer)
{
    ss_sound_info_t info;
    return ss_sound_at(layer, 0u, &info) == SS_AUDIO_OK ? info.id : (uint8_t)SS_SOUND_NONE;
}

void ss_sound_assignment_default(ss_sound_assignment_t *out)
{
    uint8_t layer;
    if (!out) return;
    for (layer = 0u; layer < SS_SOUND_LAYERS; ++layer) out->id[layer] = ss_sound_default(layer);
}

ss_audio_result_t ss_sound_assign(ss_sound_assignment_t *a, uint8_t layer, uint8_t id)
{
    ss_sound_info_t info;
    if (!a || layer >= SS_SOUND_LAYERS) return SS_AUDIO_INVALID;
    if (ss_sound_find(id, &info) != SS_AUDIO_OK || info.layer != layer) return SS_AUDIO_INVALID;
    a->id[layer] = id;
    return SS_AUDIO_OK;
}

uint8_t ss_sound_step(uint8_t layer, uint8_t current, int delta)
{
    const size_t n = ss_sound_count(layer);
    size_t i, at = 0u;
    ss_sound_info_t info;
    long pos;
    if (n == 0u) return SS_SOUND_NONE;
    for (i = 0u; i < n; ++i)
        if (ss_sound_at(layer, i, &info) == SS_AUDIO_OK && info.id == current) at = i;
    pos = ((long)at + (long)(delta % (int)n) + (long)n) % (long)n;
    return ss_sound_at(layer, (size_t)pos, &info) == SS_AUDIO_OK ? info.id : (uint8_t)SS_SOUND_NONE;
}
