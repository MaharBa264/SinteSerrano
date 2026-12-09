/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_serrana.h"
#include <stdio.h>
#include <stdlib.h>

#define CHECK(c) do { \
    if (!(c)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); exit(EXIT_FAILURE); } \
} while (0)

int main(void)
{
    const uint64_t anchor = UINT64_MAX - 288;
    ss_serrana_frame_t out = {0};
    unsigned accent_mask = 0;
    for (unsigned eighth = 0; eighth < 6; ++eighth) {
        CHECK(ss_serrana_frame(SS_MUSIC_3_4, anchor, anchor + eighth * 48, false, &out) == SS_MUSIC_OK);
        CHECK(out.eighth == eighth);
        if (out.pulse == 18) accent_mask |= 1u << eighth;
    }
    CHECK(accent_mask == 0x15);
    accent_mask = 0;
    for (unsigned eighth = 0; eighth < 6; ++eighth) {
        CHECK(ss_serrana_frame(SS_MUSIC_6_8, 0, eighth * 48, false, &out) == SS_MUSIC_OK);
        if (out.pulse == 18) accent_mask |= 1u << eighth;
    }
    CHECK(accent_mask == 0x09);
    CHECK(ss_serrana_frame(SS_MUSIC_3_4, 0, 72, false, &out) == SS_MUSIC_OK);
    CHECK(out.eighth == 1 && out.pulse == 0 && out.sway == 12);
    CHECK(ss_serrana_frame(SS_MUSIC_6_8, 0, 145, false, &out) == SS_MUSIC_OK);
    CHECK(out.eighth == 3 && out.pulse == 17 && out.sway == 0);
    CHECK(ss_serrana_frame(SS_MUSIC_6_8, 0, 216, false, &out) == SS_MUSIC_OK);
    CHECK(out.eighth == 4 && out.pulse == 0 && out.sway == -12);
    CHECK(ss_serrana_frame(SS_MUSIC_6_8, anchor, UINT64_MAX, false, &out) == SS_MUSIC_OK);
    CHECK(out.eighth == 0 && out.pulse == 18 && out.sway == 0);
    CHECK(ss_serrana_frame(SS_MUSIC_6_8, 0, 145, true, &out) == SS_MUSIC_OK);
    CHECK(out.eighth == 0 && out.pulse == 0 && out.sway == 0);
    CHECK(ss_serrana_frame(SS_MUSIC_6_8, 1, 0, false, &out) == SS_MUSIC_RANGE);
    CHECK(ss_serrana_frame(SS_MUSIC_4_4, 0, 0, false, &out) == SS_MUSIC_RANGE);
    puts("serrana: frase visual, acentos 3/4 y 6/8, fase y movimiento reducido verificados");
    return 0;
}
