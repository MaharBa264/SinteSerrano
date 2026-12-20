/* SPDX-License-Identifier: GPL-3.0-only */
/* Render de host del motor del FM-1 (src/engine/ss_engine.c) a WAV mono de 16
 * bits a 44,1 kHz: lo mismo que sonará en el aparato, bloque por bloque de 256
 * frames como la interrupción de audio de NACHTFAHRT. */
#include "ss_engine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define FS 44100u
#define BLOCK 256u

static void le32(FILE *f, uint32_t v) { fputc((int)(v & 255u), f); fputc((int)(v >> 8 & 255u), f); fputc((int)(v >> 16 & 255u), f); fputc((int)(v >> 24), f); }
static void le16(FILE *f, uint32_t v) { fputc((int)(v & 255u), f); fputc((int)(v >> 8 & 255u), f); }

int main(int argc, char **argv)
{
    static ss_engine_t engine;
    ss_sound_assignment_t sounds;
    unsigned long profile, seed, seconds;
    uint64_t frames, done = 0u, clipped = 0u;
    int32_t buf[2u * BLOCK];
    double peak = 0.0;
    FILE *f;
    if (argc < 5 || argc > 6) {
        fprintf(stderr, "Uso: %s perfil(1..5) semilla segundos salida.wav [rasguido,bajo,percusion,lead]\n", argv[0]);
        return EXIT_FAILURE;
    }
    profile = strtoul(argv[1], NULL, 10);
    seed = strtoul(argv[2], NULL, 10);
    seconds = strtoul(argv[3], NULL, 10);
    ss_sound_assignment_default(&sounds);
    if (argc == 6) {
        unsigned long v[4];
        uint8_t l;
        if (sscanf(argv[5], "%lu,%lu,%lu,%lu", &v[0], &v[1], &v[2], &v[3]) != 4) return EXIT_FAILURE;
        for (l = 0u; l < 4u; ++l)
            if (v[l] && ss_sound_assign(&sounds, (uint8_t)(l + 1u), (uint8_t)v[l]) != SS_AUDIO_OK) return EXIT_FAILURE;
    }
    if (profile < 1ul || profile > 5ul || seconds == 0ul || seconds > 3600ul ||
        ss_engine_init(&engine, (ss_music_profile_id_t)profile, (uint32_t)seed, &sounds, FS) != 0) {
        fprintf(stderr, "render_engine: argumentos fuera de rango\n");
        return EXIT_FAILURE;
    }
    f = fopen(argv[4], "wb");
    if (!f) { perror(argv[4]); return EXIT_FAILURE; }
    frames = (uint64_t)seconds * FS;
    fwrite("RIFF", 1, 4, f); le32(f, (uint32_t)(36u + frames * 2u)); fwrite("WAVEfmt ", 1, 8, f);
    le32(f, 16u); le16(f, 1u); le16(f, 1u); le32(f, FS); le32(f, FS * 2u); le16(f, 2u); le16(f, 16u);
    fwrite("data", 1, 4, f); le32(f, (uint32_t)(frames * 2u));
    while (done < frames) {
        uint32_t i;
        ss_engine_render(&engine, buf, BLOCK, 1.0f);
        for (i = 0u; i < BLOCK && done < frames; ++i, ++done) {
            const double x = (double)buf[2u * i] / 8388607.0;
            const double a = x < 0.0 ? -x : x;
            if (a > peak) peak = a;
            if (a >= 0.999) ++clipped;
            le16(f, (uint32_t)(uint16_t)(int16_t)(x * 32767.0));
        }
    }
    fclose(f);
    printf("engine: perfil=%lu frames=%llu pico=%.4f clip=%llu ons=%llu offs=%llu submit=%llu late=%llu "
           "capacidad=%llu errores=%llu robos=%u ram_motor=%zu B\n",
           profile, (unsigned long long)frames, peak, (unsigned long long)clipped,
           (unsigned long long)engine.stats.ons, (unsigned long long)engine.stats.offs,
           (unsigned long long)engine.stats.submitted, (unsigned long long)engine.stats.late,
           (unsigned long long)engine.stats.capacity, (unsigned long long)engine.stats.errors,
           (unsigned)engine.synth.steals, sizeof engine);
    return engine.stats.errors || engine.stats.late ? EXIT_FAILURE : EXIT_SUCCESS;
}
