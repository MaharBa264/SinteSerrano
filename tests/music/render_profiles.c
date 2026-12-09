/* SPDX-License-Identifier: GPL-3.0-only */
/* Render textual (CSV) de 8 compases/ventanas por perfil para revisión humana.
 * Uso: render_profiles [humanize 0..3] [seed]. Sin WAV ni audio. */
#include "ss_music_profile.h"

#include <stdio.h>
#include <stdlib.h>

static const char *const roles[] = {"?", "abajo", "arriba", "chasquido", "bajo",
                                    "parche", "aro", "caja"};

int main(int argc, char **argv)
{
    static ss_music_profile_event_t ev[256];
    unsigned long h = argc > 1 ? strtoul(argv[1], NULL, 10) : 0ul;
    unsigned long seed = argc > 2 ? strtoul(argv[2], NULL, 10) : 1ul;
    int p;
    if (h > SS_MUSIC_PROFILE_HUMANIZE_MAX) return EXIT_FAILURE;
    printf("perfil,capa,compas,tick_en_compas,tick,nominal,rol,rel_pitch,velocity,gate,acento\n");
    for (p = SS_MUSIC_PROFILE_ZAMBA; p <= SS_MUSIC_PROFILE_LIBRE; ++p) {
        ss_music_profile_info_t info;
        uint8_t layer;
        if (ss_music_profile_info((ss_music_profile_id_t)p, &info) != SS_MUSIC_OK) return EXIT_FAILURE;
        for (layer = 0u; layer < SS_MUSIC_PROFILE_LAYERS; ++layer) {
            ss_music_profile_request_t r;
            size_t n, i;
            uint64_t resume;
            r.profile = (ss_music_profile_id_t)p;
            r.layer = layer;
            r.humanize_ticks = (uint8_t)h;
            r.seed = (uint32_t)seed;
            r.anchor_tick = 0u;
            if (ss_music_profile_emit(&r, 0u, 8u * info.anchor_ticks, ev, 256u, &n, &resume) != SS_MUSIC_OK)
                return EXIT_FAILURE;
            for (i = 0u; i < n; ++i)
                printf("%s,%u,%llu,%llu,%llu,%llu,%s,%d,%u,%u,%u\n", info.name, (unsigned)layer,
                       (unsigned long long)(ev[i].tick / info.anchor_ticks),
                       (unsigned long long)(ev[i].tick % info.anchor_ticks),
                       (unsigned long long)ev[i].tick, (unsigned long long)ev[i].nominal_tick,
                       roles[ev[i].role], (int)ev[i].rel_pitch, (unsigned)ev[i].velocity,
                       (unsigned)ev[i].gate_ticks, (unsigned)ev[i].accent);
        }
    }
    return EXIT_SUCCESS;
}
