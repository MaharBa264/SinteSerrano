/* SPDX-License-Identifier: GPL-3.0-only */
/* Empaquetado 7-en-8 (SSXF sobre SysEx): vectores dorados, límites y fuzz. */
#include "ss_sysex.h"
#include "ss_sample_transfer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static unsigned checks, failures, groups;
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define REQUIRE(c) do { ++checks; if (!(c)) { ++failures; \
    printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); return; } } while (0)

static const size_t vector_sizes[] = {1, 6, 7, 8, 9, 14, 15, 16, 60, 547, 548, 1060};
#define VECTOR_COUNT (sizeof vector_sizes / sizeof vector_sizes[0])

static void fill_raw(uint8_t *raw, size_t count)
{
    size_t i;
    for (i = 0; i < count; ++i) {
        /* Siempre impar y distinto de cero para detectar relleno. */
        raw[i] = (uint8_t)(((i * 131u + 7u) & 0xFFu) | 1u);
    }
}

static void print_hex(FILE *file, const uint8_t *bytes, size_t count)
{
    static const char digits[] = "0123456789abcdef";
    size_t i;
    for (i = 0; i < count; ++i) {
        fputc(digits[bytes[i] >> 4], file);
        fputc(digits[bytes[i] & 0x0F], file);
    }
}

static int write_vectors(const char *path)
{
    uint8_t raw[SS_SYSEX_MAX_RAW];
    uint8_t wire[SS_SYSEX_MAX_WIRE];
    FILE *file = fopen(path, "wb");
    size_t k;
    if (file == NULL) return 1;
    fputs("# 7-en-8 para SSXF sobre SysEx (generado por test_sysex --write).\n"
          "# raw.N: datos del marco SSXF; wire.N: bytes de cable 0..127. Patron\n"
          "# raw[i] = ((i*131 + 7) & 0xFF) | 1. El ID de fabricante NO esta aqui.\n",
          file);
    for (k = 0; k < VECTOR_COUNT; ++k) {
        size_t raw_bytes = vector_sizes[k], wire_bytes = 0;
        fill_raw(raw, raw_bytes);
        if (ss_sysex_encode(raw, raw_bytes, wire, sizeof wire, &wire_bytes)
            != SS_SYSEX_OK) {
            fclose(file);
            return 1;
        }
        fprintf(file, "raw.%zu ", raw_bytes);
        print_hex(file, raw, raw_bytes);
        fputc('\n', file);
        fprintf(file, "wire.%zu ", raw_bytes);
        print_hex(file, wire, wire_bytes);
        fputc('\n', file);
    }
    return fclose(file) == 0 ? 0 : 1;
}

static int hex_value(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static size_t hex_decode(const char *text, uint8_t *out, size_t cap)
{
    size_t length = strlen(text), i;
    if (length % 2 != 0) return (size_t)-1;
    if (length / 2 > cap) return (size_t)-1;
    for (i = 0; i < length / 2; ++i) {
        int high = hex_value(text[2 * i]);
        int low = hex_value(text[2 * i + 1]);
        if (high < 0 || low < 0) return (size_t)-1;
        out[i] = (uint8_t)((high << 4) | low);
    }
    return length / 2;
}

static void test_layout_exact(void)
{
    static const uint8_t raw[] = {0x7F, 0x80, 0x01, 0x02, 0x03, 0x04, 0x05};
    static const uint8_t expected[] = {0x02, 0x7F, 0x00, 0x01, 0x02, 0x03, 0x04, 0x05};
    static const uint8_t eight[] = {0, 1, 2, 3, 4, 5, 6, 7};
    static const uint8_t eight_wire[] = {0, 0, 1, 2, 3, 4, 5, 6, 0, 7, 0, 0, 0, 0, 0, 0};
    uint8_t wire[16], out[16];
    size_t wire_bytes = 0, out_bytes = 0;
    REQUIRE(ss_sysex_encode(raw, sizeof raw, wire, sizeof wire, &wire_bytes)
            == SS_SYSEX_OK);
    CHECK(wire_bytes == sizeof expected && memcmp(wire, expected, sizeof expected) == 0);
    CHECK(wire[0] == 0x02); /* bit de MSB del byte 0x80 (índice 1) */
    REQUIRE(ss_sysex_decode(wire, wire_bytes, sizeof raw, out, sizeof out,
                            &out_bytes) == SS_SYSEX_OK);
    CHECK(out_bytes == sizeof raw && memcmp(out, raw, sizeof raw) == 0);

    REQUIRE(ss_sysex_encode(eight, sizeof eight, wire, sizeof wire, &wire_bytes)
            == SS_SYSEX_OK);
    CHECK(wire_bytes == sizeof eight_wire);
    CHECK(memcmp(wire, eight_wire, sizeof eight_wire) == 0);
    REQUIRE(ss_sysex_decode(wire, wire_bytes, sizeof eight, out, sizeof out,
                            &out_bytes) == SS_SYSEX_OK);
    CHECK(out_bytes == sizeof eight && memcmp(out, eight, sizeof eight) == 0);

    /* Un solo cero: grupo completo de 8 bytes con relleno a cero. */
    {
        const uint8_t zero = 0, zero_wire[] = {0, 0, 0, 0, 0, 0, 0, 0};
        REQUIRE(ss_sysex_encode(&zero, 1, wire, sizeof wire, &wire_bytes)
                == SS_SYSEX_OK);
        CHECK(wire_bytes == 8 && memcmp(wire, zero_wire, 8) == 0);
    }
}

static void test_sizes_and_roundtrip(void)
{
    uint8_t raw[SS_SYSEX_MAX_RAW], wire[SS_SYSEX_MAX_WIRE], out[SS_SYSEX_MAX_WIRE];
    size_t n;
    for (n = 0; n <= SS_SYSEX_MAX_RAW; ++n) {
        size_t wire_bytes = 0, expect_wire = 0, out_bytes = 0, i;
        int seven_bit = 1;
        fill_raw(raw, n);
        REQUIRE(ss_sysex_encoded_size(n, &expect_wire) == 1);
        CHECK(expect_wire == ((n + 6) / 7) * 8);
        REQUIRE(ss_sysex_encode(raw, n, wire, sizeof wire, &wire_bytes) == SS_SYSEX_OK);
        CHECK(wire_bytes == expect_wire);
        for (i = 0; i < wire_bytes; ++i) {
            if (wire[i] & 0x80u) seven_bit = 0;
        }
        CHECK(seven_bit);
        REQUIRE(ss_sysex_decode(wire, wire_bytes, n, out, sizeof out, &out_bytes)
                == SS_SYSEX_OK);
        CHECK(out_bytes == n && memcmp(out, raw, n) == 0);
        if (n != 0) {
            CHECK(ss_sysex_encode(raw, n, wire, wire_bytes - 1, &out_bytes)
                  == SS_SYSEX_RANGE);
            CHECK(out_bytes == 0);
        }
        /* Un dato de más sólo es observable si amplía el mensaje; si cae en
         * el relleno, el cable no distingue n de n+1 y el byte extra sale 0
         * (representación no canónica, pero el nivel de empaquetado no puede
         * saber la longitud real). --decode_xfer sí la exige. */
        {
            size_t wider = 0;
            ss_sysex_result_t extra;
            REQUIRE(ss_sysex_encoded_size(n + 1, &wider) == 1);
            extra = ss_sysex_decode(wire, wire_bytes, n + 1, out, sizeof out,
                                    &out_bytes);
            if (wider != wire_bytes) {
                CHECK(extra == SS_SYSEX_INVALID);
            } else {
                CHECK(extra == SS_SYSEX_OK);
                CHECK(out_bytes == n + 1 && out[n] == 0);
                CHECK(memcmp(out, raw, n) == 0);
            }
        }
        if (n != 0) {
            CHECK(ss_sysex_decode(wire, wire_bytes, n - 1, out, sizeof out,
                                  &out_bytes) == SS_SYSEX_INVALID);
        }
    }
}

static void test_api_guards(void)
{
    uint8_t raw[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    uint8_t wire[16], out[16];
    size_t length = 99;
    CHECK(ss_sysex_encoded_size(0, &length) == 1 && length == 0);
    CHECK(ss_sysex_encoded_size(SIZE_MAX, &length) == 0);
    CHECK(ss_sysex_encoded_size(8, NULL) == 0);
    CHECK(ss_sysex_encode(NULL, 0, NULL, 0, &length) == SS_SYSEX_OK && length == 0);
    CHECK(ss_sysex_encode(NULL, 1, wire, sizeof wire, &length) == SS_SYSEX_INVALID);
    CHECK(ss_sysex_encode(raw, sizeof raw, wire, sizeof wire, NULL) == SS_SYSEX_INVALID);
    CHECK(ss_sysex_decode(wire, 0, 0, out, sizeof out, &length) == SS_SYSEX_OK
          && length == 0);
    CHECK(ss_sysex_decode(NULL, 8, 7, out, sizeof out, &length) == SS_SYSEX_INVALID);
    REQUIRE(ss_sysex_encode(raw, sizeof raw, wire, sizeof wire, &length) == SS_SYSEX_OK);
    CHECK(ss_sysex_decode(wire, length, sizeof raw, out, 4, &length) == SS_SYSEX_RANGE);
    wire[0] |= 0x80u;
    CHECK(ss_sysex_decode(wire, 16, sizeof raw, out, sizeof out, &length)
          == SS_SYSEX_INVALID);
    wire[0] &= 0x7Fu;
    wire[1] |= 0x80u;
    CHECK(ss_sysex_decode(wire, 16, sizeof raw, out, sizeof out, &length)
          == SS_SYSEX_INVALID);
    wire[1] &= 0x7Fu;
    wire[15] = 1; /* relleno del último dato (índice 8) distinto de cero */
    CHECK(ss_sysex_decode(wire, 16, sizeof raw, out, sizeof out, &length)
          == SS_SYSEX_INVALID);
    wire[15] = 0;
    CHECK(ss_sysex_decode(wire, 16, sizeof raw, out, sizeof out, NULL)
          == SS_SYSEX_INVALID);
}

static void test_xfer_frame(void)
{
    uint8_t frame[SS_XFER_MAX_FRAME];
    uint8_t wire[SS_SYSEX_MAX_WIRE];
    uint8_t out[SS_SYSEX_MAX_WIRE];
    size_t frame_bytes = 0, wire_bytes = 0, out_bytes = 0, i;
    REQUIRE(ss_xfer_encode_frame(SS_XFER_HELLO, 0x53530001u, 0, NULL, 0,
                                 frame, sizeof frame, &frame_bytes) == SS_XFER_OK);
    CHECK(frame_bytes == 20);
    REQUIRE(ss_sysex_encode_xfer(frame, frame_bytes, wire, sizeof wire,
                                 &wire_bytes) == SS_SYSEX_OK);
    CHECK(wire_bytes == 24);
    REQUIRE(ss_sysex_decode_xfer(wire, wire_bytes, out, sizeof out, &out_bytes)
            == SS_SYSEX_OK);
    CHECK(out_bytes == frame_bytes && memcmp(out, frame, frame_bytes) == 0);

    /* padding distinto de cero tras un marco de 20 B */
    wire[23] = 1;
    CHECK(ss_sysex_decode_xfer(wire, wire_bytes, out, sizeof out, &out_bytes)
          == SS_SYSEX_INVALID);
    wire[23] = 0;

    /* longitud interna incoherente */
    frame[12] = 1;
    CHECK(ss_sysex_encode_xfer(frame, frame_bytes, wire, sizeof wire, &wire_bytes)
          == SS_SYSEX_INVALID);
    frame[12] = 0;

    /* truncado, no múltiplo de 8 y capacidad corta */
    REQUIRE(ss_sysex_encode_xfer(frame, frame_bytes, wire, sizeof wire,
                                 &wire_bytes) == SS_SYSEX_OK);
    CHECK(ss_sysex_decode_xfer(wire, wire_bytes - 8, out, sizeof out, &out_bytes)
          == SS_SYSEX_INVALID);
    CHECK(ss_sysex_decode_xfer(wire, wire_bytes - 1, out, sizeof out, &out_bytes)
          == SS_SYSEX_INVALID);
    CHECK(ss_sysex_decode_xfer(wire, wire_bytes, out, 20, &out_bytes)
          == SS_SYSEX_RANGE);
    CHECK(ss_sysex_decode_xfer(NULL, 0, out, sizeof out, &out_bytes)
          == SS_SYSEX_INVALID);
    for (i = 0; i < wire_bytes; ++i) CHECK(wire[i] < 0x80u);
}

static const char *vector_path = "tests/transfer/sysex_vectors.txt";

static void test_vectors(void)
{
    uint8_t raw[SS_SYSEX_MAX_RAW];
    uint8_t wire[SS_SYSEX_MAX_WIRE];
    uint8_t file_wire[SS_SYSEX_MAX_WIRE];
    char line[4096];
    FILE *file = fopen(vector_path, "rb");
    size_t k = 0;
    REQUIRE(file != NULL);
    while (fgets(line, sizeof line, file) != NULL) {
        size_t length = strlen(line);
        char *space, *hex;
        size_t bytes;
        while (length > 0 && (line[length - 1] == '\n' || line[length - 1] == '\r')) {
            line[--length] = 0;
        }
        if (length == 0 || line[0] == '#') continue;
        space = strchr(line, ' ');
        REQUIRE(space != NULL);
        *space = 0;
        hex = space + 1;
        if (strncmp(line, "raw.", 4) == 0) {
            size_t n = (size_t)strtoul(line + 4, NULL, 10);
            REQUIRE(k < VECTOR_COUNT && n == vector_sizes[k]);
            fill_raw(raw, n);
            bytes = hex_decode(hex, file_wire, sizeof file_wire);
            REQUIRE(bytes == n);
            CHECK(memcmp(file_wire, raw, n) == 0);
        } else {
            size_t n, wire_bytes = 0;
            REQUIRE(strncmp(line, "wire.", 5) == 0);
            n = (size_t)strtoul(line + 5, NULL, 10);
            REQUIRE(k < VECTOR_COUNT && n == vector_sizes[k]);
            fill_raw(raw, n);
            REQUIRE(ss_sysex_encode(raw, n, wire, sizeof wire, &wire_bytes)
                    == SS_SYSEX_OK);
            bytes = hex_decode(hex, file_wire, sizeof file_wire);
            REQUIRE(bytes == wire_bytes);
            CHECK(memcmp(file_wire, wire, wire_bytes) == 0);
            ++k;
        }
    }
    CHECK(k == VECTOR_COUNT);
    REQUIRE(fclose(file) == 0);
}

static void test_fuzz(void)
{
    uint8_t frame[SS_XFER_MAX_FRAME];
    uint8_t wire[SS_SYSEX_MAX_WIRE];
    uint8_t out[SS_SYSEX_MAX_WIRE];
    size_t frame_bytes = SS_XFER_HEADER_BYTES + SS_XFER_STATUS_BYTES + SS_XFER_TRAILER_BYTES;
    size_t wire_bytes = 0, out_bytes = 0;
    uint32_t state = 0x53535846u;
    unsigned iteration;
    memset(frame, 0, sizeof frame);
    frame[0] = SS_XFER_VERSION_MAJOR;
    frame[2] = SS_XFER_STATUS_REPLY;
    frame[12] = SS_XFER_STATUS_BYTES;
    REQUIRE(ss_sysex_encode_xfer(frame, frame_bytes, wire, sizeof wire,
                                 &wire_bytes) == SS_SYSEX_OK);
    for (iteration = 0; iteration < 20000; ++iteration) {
        uint8_t mutated[SS_SYSEX_MAX_WIRE];
        size_t changes = 1 + (state % 3u);
        size_t i;
        ss_sysex_result_t result;
        memcpy(mutated, wire, wire_bytes);
        for (i = 0; i < changes; ++i) {
            size_t at;
            state = state * 1664525u + 1013904223u;
            at = state % wire_bytes;
            state = state * 1664525u + 1013904223u;
            mutated[at] = (uint8_t)state;
        }
        result = ss_sysex_decode_xfer(mutated, wire_bytes, out, sizeof out,
                                      &out_bytes);
        if (result == SS_SYSEX_OK) {
            uint8_t again[SS_SYSEX_MAX_WIRE];
            size_t again_bytes = 0, canonical = 0;
            /* El nivel SysEx no valida el CRC interno de SSXF: una mutación en
             * esos bytes decodifica igual. Se exige que la representación sea
             * canónica y que vuelva a producir el mismo cable. */
            CHECK(out_bytes >= SS_XFER_HEADER_BYTES + SS_XFER_TRAILER_BYTES);
            CHECK(ss_sysex_encoded_size(out_bytes, &canonical) == 1);
            CHECK(canonical == wire_bytes);
            CHECK(ss_sysex_encode(out, out_bytes, again, sizeof again,
                                  &again_bytes) == SS_SYSEX_OK);
            CHECK(again_bytes == wire_bytes &&
                  memcmp(again, mutated, wire_bytes) == 0);
        } else {
            CHECK(result == SS_SYSEX_INVALID || result == SS_SYSEX_RANGE);
        }
    }
}

static void run(const char *name, void (*test)(void))
{
    unsigned before = failures;
    ++groups;
    test();
    printf("%s %s\n", failures == before ? "PASS" : "FAIL", name);
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "--write") == 0) return write_vectors(argv[2]);
    if (argc > 1 && strcmp(argv[1], "--write") != 0) vector_path = argv[1];
    run("layout_exact", test_layout_exact);
    run("sizes_and_roundtrip", test_sizes_and_roundtrip);
    run("api_guards", test_api_guards);
    run("xfer_frame", test_xfer_frame);
    run("vectors", test_vectors);
    run("fuzz", test_fuzz);
    printf("sysex: groups=%u checks=%u failures=%u max_raw=%u max_wire=%u\n",
           groups, checks, failures, (unsigned)SS_SYSEX_MAX_RAW,
           (unsigned)SS_SYSEX_MAX_WIRE);
    return failures ? 1 : 0;
}
