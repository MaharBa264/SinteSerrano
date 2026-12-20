/* SPDX-License-Identifier: GPL-3.0-only */
/* Motor del FM-1 en host: el mismo código que corre en la interrupción de
 * audio, en bloques de 256 frames a 44,1 kHz. */
#include "ss_engine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks;
#define CHECK(c) do { ++checks; if (!(c)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); \
    exit(EXIT_FAILURE); \
} } while (0)

#define FS 44100u
#define BLOCK 256u

typedef struct { uint64_t hash; double peak; uint32_t silent_seconds; } run_t;

static run_t run(ss_engine_t *e, uint32_t seconds)
{
    run_t r = {UINT64_C(0xCBF29CE484222325), 0.0, 0u};
    int32_t buf[2u * BLOCK];
    uint64_t done = 0u, total = (uint64_t)seconds * FS;
    double sec_peak = 0.0;
    uint64_t sec_frames = 0u;
    while (done < total) {
        uint32_t i;
        ss_engine_render(e, buf, BLOCK, 1.0f);
        for (i = 0u; i < BLOCK; ++i) {
            const int32_t v = buf[2u * i];
            const double a = v < 0 ? -(double)v / 8388607.0 : (double)v / 8388607.0;
            CHECK(buf[2u * i + 1u] == v);                 /* Mono duplicado. */
            CHECK(v >= -8388607 && v <= 8388607);        /* Sin desborde de 24 bits. */
            if (a > r.peak) r.peak = a;
            if (a > sec_peak) sec_peak = a;
            r.hash = (r.hash ^ (uint32_t)v) * UINT64_C(0x100000001B3);
            if (++sec_frames == FS) {
                r.silent_seconds += sec_peak < 0.001;
                sec_peak = 0.0;
                sec_frames = 0u;
            }
        }
        done += BLOCK;
    }
    return r;
}

static void check_stats(const ss_engine_t *e)
{
    CHECK(e->stats.errors == 0u && e->stats.late == 0u && e->stats.capacity == 0u);
    CHECK(e->stats.all_off == 0u && e->synth.steals == 0u);
    CHECK(e->stats.ons == e->stats.submitted);
    CHECK(e->stats.offs <= e->stats.ons && e->stats.ons - e->stats.offs <= SS_BRIDGE_NOTES);
}

int main(int argc, char **argv)
{
    static ss_engine_t a, b;
    static const uint8_t sets[][4] = {
        {0u, 0u, 0u, 0u},
        {SS_SOUND_CHARANGO, SS_SOUND_BAJO_ELECTRICO, SS_SOUND_KIT_ELECTRONICO, SS_SOUND_QUENA},
        {SS_SOUND_TECLADO, SS_SOUND_BAJO_SINTE, SS_SOUND_KIT_CAJON, SS_SOUND_ACORDEON},
        {SS_SOUND_GUITARRA, SS_SOUND_BORDON, SS_SOUND_KIT_LEGUERO, SS_SOUND_SINTE}
    };
    const uint32_t seconds = argc > 1 ? (uint32_t)strtoul(argv[1], NULL, 10) : 180u;
    int p;
    size_t k;
    CHECK(seconds >= 10u && seconds <= 3600u);
    printf("engine: ram del motor %zu B (sintetizador %zu B)\n", sizeof(ss_engine_t), sizeof(ss_synth_t));
    for (p = SS_MUSIC_PROFILE_ZAMBA; p <= SS_MUSIC_PROFILE_LIBRE; ++p) {
        for (k = 0u; k < sizeof sets / sizeof sets[0]; ++k) {
            ss_sound_assignment_t s;
            run_t r1, r2;
            uint8_t l;
            const uint32_t secs = k == 0u ? seconds : 45u;
            ss_sound_assignment_default(&s);
            for (l = 0u; l < 4u; ++l) if (sets[k][l]) CHECK(ss_sound_assign(&s, (uint8_t)(l + 1u), sets[k][l]) == SS_AUDIO_OK);
            CHECK(ss_engine_init(&a, (ss_music_profile_id_t)p, 7u, &s, FS) == 0);
            r1 = run(&a, secs);
            check_stats(&a);
            CHECK(r1.peak > 0.05 && r1.peak <= 1.0);
            CHECK(r1.silent_seconds <= 1u);              /* Ningún tramo largo mudo (arranque aparte). */
            if (k == 0u) {
                CHECK(ss_engine_init(&b, (ss_music_profile_id_t)p, 7u, &s, FS) == 0);
                r2 = run(&b, secs);
                CHECK(r1.hash == r2.hash);               /* Determinista: cada PLAY repite la pieza. */
                printf("engine perfil %d: %u s, pico=%.3f ataques=%llu apagados=%llu silenciados_por_forma=%llu\n", p,
                       (unsigned)secs, r1.peak, (unsigned long long)a.stats.ons,
                       (unsigned long long)a.stats.offs, (unsigned long long)a.stats.form_muted);
            }
        }
    }
    /* Parada inmediata y entradas inválidas. */
    CHECK(ss_engine_init(&a, SS_MUSIC_PROFILE_CHACARERA, 1u, NULL, FS) == 0);
    (void)run(&a, 10u);
    ss_engine_silence(&a);
    CHECK(ss_synth_active(&a.synth) == 0u);
    CHECK(ss_engine_init(&a, (ss_music_profile_id_t)0, 1u, NULL, FS) != 0);
    CHECK(ss_engine_init(&a, (ss_music_profile_id_t)6, 1u, NULL, FS) != 0);
    {
        ss_sound_assignment_t bad;
        memset(&bad, 0, sizeof bad);
        bad.id[1] = SS_SOUND_VIOLIN;
        CHECK(ss_engine_init(&a, SS_MUSIC_PROFILE_ZAMBA, 1u, &bad, FS) != 0);
    }
    CHECK(ss_engine_init(&a, SS_MUSIC_PROFILE_ZAMBA, 1u, NULL, 4000u) != 0);
    CHECK(ss_engine_init(&a, SS_MUSIC_PROFILE_ZAMBA, 1u, NULL, FS) == 0);
    CHECK(ss_engine_set_sound(&a, 4u, SS_SOUND_QUENA) == 0 && a.sounds.id[4] == SS_SOUND_QUENA);
    CHECK(ss_engine_set_sound(&a, 4u, SS_SOUND_GUITARRA) != 0);
    printf("engine: checks=%u failures=0\n", checks);
    return EXIT_SUCCESS;
}
