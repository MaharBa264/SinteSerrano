/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_scale.h"

static const uint8_t cardinalities[SS_MUSIC_SCALE_COUNT] = {7,7,7,7,7,7,5,5,7};
static const uint8_t intervals[SS_MUSIC_SCALE_COUNT][7] = {
    {0,2,4,5,7,9,11}, {0,2,3,5,7,9,10}, {0,1,3,5,7,8,10},
    {0,2,4,6,7,9,11}, {0,2,4,5,7,9,10}, {0,2,3,5,7,8,10},
    {0,2,4,7,9,0,0}, {0,3,5,7,10,0,0}, {0,2,3,5,7,8,11}
};

static ss_music_result_t scale_valid(const ss_music_scale_snapshot_t *scale)
{
    if (!scale || (uint32_t)scale->scale_id >= (uint32_t)SS_MUSIC_SCALE_COUNT)
        return SS_MUSIC_INVALID;
    if (scale->root_midi > 127u) return SS_MUSIC_RANGE;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_scale_init(ss_music_scale_snapshot_t *out,
                                     ss_music_scale_id_t id, uint32_t root, uint32_t revision)
{
    ss_music_scale_snapshot_t value;
    if (!out || (uint32_t)id >= (uint32_t)SS_MUSIC_SCALE_COUNT) return SS_MUSIC_INVALID;
    if (root > 127u) return SS_MUSIC_RANGE;
    value.scale_id = id;
    value.root_midi = (uint8_t)root;
    value.revision = revision;
    *out = value;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_scale_map_white(const ss_music_scale_snapshot_t *scale,
                                          int32_t index, uint8_t *pitch)
{
    int32_t octave, degree, count;
    int64_t value;
    ss_music_result_t status;
    if (!pitch) return SS_MUSIC_INVALID;
    status = scale_valid(scale);
    if (status != SS_MUSIC_OK) return status;
    count = cardinalities[scale->scale_id];
    /* Aritmética de 32 bits: pi32v2 no enlaza helpers de división de 64. */
    octave = index / count;
    degree = index % count;
    if (degree < 0) { degree += count; --octave; }
    value = (int64_t)scale->root_midi + 12 * (int64_t)octave + intervals[scale->scale_id][degree];
    if (value < 0 || value > 127) return SS_MUSIC_RANGE;
    *pitch = (uint8_t)value;
    return SS_MUSIC_OK;
}

ss_music_result_t ss_music_scale_contains(const ss_music_scale_snapshot_t *scale,
                                         uint32_t pitch, uint8_t *contains)
{
    uint32_t relative, i;
    uint8_t result = 0u;
    ss_music_result_t status;
    if (!contains) return SS_MUSIC_INVALID;
    status = scale_valid(scale);
    if (status != SS_MUSIC_OK) return status;
    if (pitch > 127u) return SS_MUSIC_RANGE;
    relative = (pitch + 132u - scale->root_midi) % 12u;
    for (i = 0; i < cardinalities[scale->scale_id]; ++i)
        if (intervals[scale->scale_id][i] == relative) result = 1u;
    *contains = result;
    return SS_MUSIC_OK;
}
