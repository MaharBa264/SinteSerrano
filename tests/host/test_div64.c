/* SPDX-License-Identifier: GPL-3.0-only */
/* ss_div64.h contra la división nativa de host: bordes y 2 millones de pares. */
#include "ss_div64.h"
#include <stdio.h>
#include <stdlib.h>

static unsigned long checks;
#define CHECK(c) do { ++checks; if (!(c)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #c); exit(EXIT_FAILURE); } } while (0)

static uint64_t state = 0x9E3779B97F4A7C15u;
static uint64_t next(void)
{
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    return state;
}

static void unsigned_pair(uint64_t n, uint64_t d)
{
    uint64_t r = 0;
    CHECK(ss_udivmod64(n, d, &r) == n / d && r == n % d);
    CHECK(ss_udiv64(n, d) == n / d && ss_umod64(n, d) == n % d);
}

static void signed_pair(int64_t n, int64_t d)
{
    int64_t mod = -1;
    int64_t q = ss_floordiv64(n, d, &mod);
    int64_t tq = n / d, tr = n % d;
    if (tr != 0 && ((tr < 0) != (d < 0))) { --tq; tr += d; }
    CHECK(q == tq && mod == tr && mod >= 0 && mod < d);
}

int main(void)
{
    static const uint64_t edge[] = {0, 1, 2, 3, 7, 12, 96, 288, 0xFFFFFFFFu, 0x100000000u,
        0x100000001u, UINT64_MAX / 3, UINT64_MAX - 1, UINT64_MAX};
    const size_t n_edge = sizeof edge / sizeof edge[0];
    for (size_t i = 0; i < n_edge; ++i) {
        for (size_t j = 1; j < n_edge; ++j) unsigned_pair(edge[i], edge[j]);
    }
    for (int i = 0; i < 1000000; ++i) {
        uint64_t n = next(), d = next() >> (next() & 63);
        if (d == 0) d = 1;
        unsigned_pair(n, d);
        unsigned_pair(n >> (next() & 63), (uint32_t)d | 1u);
    }
    static const int64_t sn[] = {0, 1, -1, 11, -11, 12, -12, -13, INT64_MAX, INT64_MIN + 1};
    static const int64_t sd[] = {1, 2, 7, 12, 288, INT64_MAX};
    for (size_t i = 0; i < sizeof sn / sizeof sn[0]; ++i) {
        for (size_t j = 0; j < sizeof sd / sizeof sd[0]; ++j) signed_pair(sn[i], sd[j]);
    }
    for (int i = 0; i < 200000; ++i) {
        int64_t n = (int64_t)(next() >> 1) * ((next() & 1) ? -1 : 1);
        int64_t d = (int64_t)(next() >> (1 + (next() & 62)));
        if (d <= 0) d = 1;
        signed_pair(n, d);
    }
    printf("div64: checks=%lu failures=0\n", checks);
    return 0;
}
