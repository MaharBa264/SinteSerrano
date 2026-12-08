/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_music_phrase.h"

ss_music_result_t ss_music_motif_capture(ss_music_motif_t *out, uint64_t id,
    const ss_music_scale_snapshot_t *scale, const ss_music_phrase_note_t *notes,
    uint32_t count, uint32_t duration)
{ (void)out; (void)id; (void)scale; (void)notes; (void)count; (void)duration; return SS_MUSIC_INVALID; }
ss_music_result_t ss_music_motif_validate(const ss_music_motif_t *motif)
{ (void)motif; return SS_MUSIC_INVALID; }
ss_music_result_t ss_music_phrase_respond(ss_music_response_t *out,
    const ss_music_motif_t *motif, uint32_t seed)
{ (void)out; (void)motif; (void)seed; return SS_MUSIC_INVALID; }
