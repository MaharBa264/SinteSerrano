/* SPDX-License-Identifier: GPL-3.0-only */
/* Render offline del mezclador DEV real. Uso: chaca_wav OUTPUT.wav
 * 120 s exactos, 44100 Hz, PCM16 estéreo. Fixture musical original de teclas;
 * no muestras externas, HAL, hardware ni escritura de flash. */
#include "ss_dev_vertical.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#define RATE 44100u
#define SECONDS 120u
#define TOTAL_FRAMES (RATE * SECONDS)
#define STEP_FRAMES (RATE / 4u) /* corchea a negra=120; 6 corcheas por compás */
#define MIX_LIMIT 8300000
#define SCORE_SEED UINT32_C(0x51a7)

static ss_dev_vertical_t dev;
static int32_t bus[SS_DEV_BLOCK * 2u];
static uint8_t pcm[SS_DEV_BLOCK * 4u];

static void fail(const char *message)
{
    fprintf(stderr, "chaca_wav: %s\n", message);
    exit(EXIT_FAILURE);
}

static void bytes(FILE *file, const void *data, size_t size)
{
    if (fwrite(data, 1, size, file) != size) fail("error al escribir WAV");
}

static void u16(FILE *file, uint16_t value)
{
    const uint8_t data[2] = {(uint8_t)value, (uint8_t)(value >> 8)};
    bytes(file, data, sizeof data);
}

static void u32(FILE *file, uint32_t value)
{
    const uint8_t data[4] = {(uint8_t)value, (uint8_t)(value >> 8),
        (uint8_t)(value >> 16), (uint8_t)(value >> 24)};
    bytes(file, data, sizeof data);
}

/* Índices de teclas blancas DIRECTOS del vertical: Do=0, Re=1, Mi=2,
 * Fa=3, Sol=4, La=5, Si=6, Do5=7. -1 es pausa; no son máscaras UI cromáticas.
 * Dos compases por motivo. Cada octavo motivo queda vacío para respirar.
 * 0..6 s introducción, 6..114 s digitación; 114..120 s cierre y release. */
static uint16_t score(uint32_t step)
{
    static const int8_t motifs[4][12] = {
        {0,-1,2,4,-1,2,1,-1,0,-1,-1,-1},
        {4,-1,5,4,2,-1,1,0,-1,1,2,-1},
        {7,6,5,-1,4,2,1,-1,2,4,-1,-1},
        {2,4,5,-1,7,5,4,-1,2,1,0,-1}
    };
    uint32_t phrase;
    int8_t key;
    if (step < 24u || step >= 456u) return 0;
    phrase = (step - 24u) / 12u;
    if (phrase % 8u == 7u) return 0;
    key = motifs[(phrase / 8u) % 4u][step % 12u];
    return key < 0 ? 0 : (uint16_t)(1u << (unsigned)key);
}

int main(int argc, char **argv)
{
    FILE *file;
    uint32_t frame = 0, peak = 0, final_peak = 0;
    uint64_t nonzero = 0;
    if (argc != 2) {
        fprintf(stderr, "Uso: %s OUTPUT.wav\n", argv[0]);
        return EXIT_FAILURE;
    }
    if (!ss_dev_vertical_init(&dev, RATE)) fail("no inicia el vertical");
    ss_dev_vertical_chaca(&dev, SCORE_SEED, 3u);
    file = fopen(argv[1], "wb");
    if (file == NULL) fail("no se puede crear el WAV solicitado");
    bytes(file, "RIFF", 4); u32(file, 36u + TOTAL_FRAMES * 4u);
    bytes(file, "WAVEfmt ", 8); u32(file, 16);
    u16(file, 1); u16(file, 2); u32(file, RATE); u32(file, RATE * 4u);
    u16(file, 4); u16(file, 16);
    bytes(file, "data", 4); u32(file, TOTAL_FRAMES * 4u);
    while (frame < TOTAL_FRAMES) {
        uint32_t count = STEP_FRAMES - frame % STEP_FRAMES;
        if (count > SS_DEV_BLOCK) count = SS_DEV_BLOCK;
        if (count > TOTAL_FRAMES - frame) count = TOTAL_FRAMES - frame;
        if (frame == 478u * STEP_FRAMES)
            ss_dev_vertical_chaca(&dev, SCORE_SEED, 0u); /* sin reiniciar fase */
        ss_dev_vertical_render(&dev, bus, count, 4096u, score(frame / STEP_FRAMES), 0);
        if (!dev.ready) fail("el vertical interrumpió el render");
        for (uint32_t i = 0; i < count * 2u; ++i) {
            int32_t value = bus[i];
            uint32_t magnitude;
            int16_t sample;
            uint16_t encoded;
            if (value < -MIX_LIMIT || value > MIX_LIMIT) fail("bus fuera de rango");
            magnitude = (uint32_t)(value < 0 ? -value : value);
            if (magnitude > peak) peak = magnitude;
            if (frame >= TOTAL_FRAMES - RATE && magnitude > final_peak) final_peak = magnitude;
            nonzero += value != 0;
            sample = (int16_t)(((int64_t)value * 32767) / MIX_LIMIT);
            encoded = (uint16_t)sample;
            pcm[2u * i] = (uint8_t)encoded;
            pcm[2u * i + 1u] = (uint8_t)(encoded >> 8);
        }
        bytes(file, pcm, count * 4u);
        frame += count;
    }
    if (fclose(file) != 0) fail("no se pudo cerrar el WAV");
    if (nonzero == 0) fail("mezcla completamente silenciosa");
    printf("chaca WAV: frames=%u rate=%u seconds=%u channels=2 PCM16 bytes=%u "
           "seed=%u peak_bus=%u last_second_peak=%u nonzero_samples=%llu\n",
           frame, RATE, SECONDS, 44u + TOTAL_FRAMES * 4u, SCORE_SEED,
           peak, final_peak, (unsigned long long)nonzero);
    return EXIT_SUCCESS;
}
