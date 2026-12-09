/* SPDX-License-Identifier: GPL-3.0-only */
#include "ss_sysex.h"
#include "ss_sample_transfer.h"

_Static_assert(SS_XFER_MAX_FRAME <= SS_SYSEX_MAX_RAW,
               "SS_SYSEX_MAX_RAW debe cubrir SSXF");
_Static_assert((((SS_SYSEX_MAX_RAW + SS_SYSEX_DATA_PER_GROUP - 1u) /
                 SS_SYSEX_DATA_PER_GROUP) * SS_SYSEX_WIRE_PER_GROUP) ==
               SS_SYSEX_MAX_WIRE, "SS_SYSEX_MAX_WIRE incoherente");

int ss_sysex_encoded_size(size_t raw_bytes, size_t *wire_bytes)
{
    size_t groups;
    if (wire_bytes == NULL) return 0;
    if (raw_bytes > SIZE_MAX - (SS_SYSEX_DATA_PER_GROUP - 1u)) return 0;
    groups = (raw_bytes + SS_SYSEX_DATA_PER_GROUP - 1u) /
        SS_SYSEX_DATA_PER_GROUP;
    if (groups > SIZE_MAX / SS_SYSEX_WIRE_PER_GROUP) return 0;
    *wire_bytes = groups * SS_SYSEX_WIRE_PER_GROUP;
    return 1;
}

ss_sysex_result_t ss_sysex_encode(const uint8_t *raw, size_t raw_bytes,
    uint8_t *out, size_t out_cap, size_t *out_len)
{
    size_t wire_bytes, groups, group, i;
    if (out_len == NULL) return SS_SYSEX_INVALID;
    *out_len = 0;
    if ((raw == NULL && raw_bytes != 0) ||
        (out == NULL && raw_bytes != 0)) return SS_SYSEX_INVALID;
    if (!ss_sysex_encoded_size(raw_bytes, &wire_bytes)) return SS_SYSEX_RANGE;
    if (out_cap < wire_bytes) return SS_SYSEX_RANGE;
    groups = (raw_bytes + SS_SYSEX_DATA_PER_GROUP - 1u) /
        SS_SYSEX_DATA_PER_GROUP;
    for (group = 0; group < groups; ++group) {
        uint8_t *dst = out + group * SS_SYSEX_WIRE_PER_GROUP;
        size_t base = group * SS_SYSEX_DATA_PER_GROUP;
        uint8_t msb = 0;
        for (i = 0; i < SS_SYSEX_DATA_PER_GROUP; ++i) {
            size_t index = base + i;
            uint8_t value = index < raw_bytes ? raw[index] : 0;
            if (value & 0x80u) msb |= (uint8_t)(1u << i);
            dst[1u + i] = (uint8_t)(value & 0x7Fu);
        }
        dst[0] = msb;
    }
    *out_len = wire_bytes;
    return SS_SYSEX_OK;
}

/* raw_bytes es la cuenta de datos reales; si require_padding_zero, cualquier
 * byte de relleno (bits bajos o de MSB) distinto de cero es inválido. */
static ss_sysex_result_t decode_groups(const uint8_t *wire, size_t groups,
    size_t raw_bytes, uint8_t *out, int require_padding_zero)
{
    size_t group, i;
    for (group = 0; group < groups; ++group) {
        const uint8_t *src = wire + group * SS_SYSEX_WIRE_PER_GROUP;
        uint8_t msb = src[0];
        if (msb & 0x80u) return SS_SYSEX_INVALID;
        for (i = 0; i < SS_SYSEX_DATA_PER_GROUP; ++i) {
            uint8_t low = src[1u + i];
            size_t index = group * SS_SYSEX_DATA_PER_GROUP + i;
            uint8_t bit = (uint8_t)((msb >> i) & 1u);
            if (low & 0x80u) return SS_SYSEX_INVALID;
            if (index < raw_bytes) {
                out[index] = (uint8_t)(low | (uint8_t)(bit << 7));
            } else if (require_padding_zero && (low != 0 || bit != 0)) {
                return SS_SYSEX_INVALID;
            }
        }
    }
    return SS_SYSEX_OK;
}

ss_sysex_result_t ss_sysex_decode(const uint8_t *wire, size_t wire_bytes,
    size_t raw_bytes, uint8_t *out, size_t out_cap, size_t *out_len)
{
    size_t expected_wire, groups;
    if (out_len == NULL) return SS_SYSEX_INVALID;
    *out_len = 0;
    if (!ss_sysex_encoded_size(raw_bytes, &expected_wire)) {
        return SS_SYSEX_RANGE;
    }
    if (wire_bytes != expected_wire) return SS_SYSEX_INVALID;
    if (wire == NULL && wire_bytes != 0) return SS_SYSEX_INVALID;
    if (out_cap < raw_bytes || (out == NULL && raw_bytes != 0)) {
        return SS_SYSEX_RANGE;
    }
    groups = expected_wire / SS_SYSEX_WIRE_PER_GROUP;
    if (decode_groups(wire, groups, raw_bytes, out, 1) != SS_SYSEX_OK) {
        return SS_SYSEX_INVALID;
    }
    *out_len = raw_bytes;
    return SS_SYSEX_OK;
}

static uint32_t read_u16(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | ((uint32_t)bytes[1] << 8);
}

ss_sysex_result_t ss_sysex_encode_xfer(const uint8_t *frame, size_t frame_bytes,
    uint8_t *out, size_t out_cap, size_t *out_len)
{
    size_t total;
    if (frame == NULL || out_len == NULL) return SS_SYSEX_INVALID;
    *out_len = 0;
    if (frame_bytes < SS_XFER_HEADER_BYTES + SS_XFER_TRAILER_BYTES ||
        frame_bytes > SS_SYSEX_MAX_RAW) return SS_SYSEX_RANGE;
    total = (size_t)SS_XFER_HEADER_BYTES + read_u16(frame + 12) +
        SS_XFER_TRAILER_BYTES;
    if (total != frame_bytes) return SS_SYSEX_INVALID;
    return ss_sysex_encode(frame, frame_bytes, out, out_cap, out_len);
}

ss_sysex_result_t ss_sysex_decode_xfer(const uint8_t *wire, size_t wire_bytes,
    uint8_t *out, size_t out_cap, size_t *out_len)
{
    size_t groups, decoded, expected, i;
    if (out_len == NULL) return SS_SYSEX_INVALID;
    *out_len = 0;
    if (wire == NULL && wire_bytes != 0) return SS_SYSEX_INVALID;
    if (wire_bytes % SS_SYSEX_WIRE_PER_GROUP != 0) return SS_SYSEX_INVALID;
    groups = wire_bytes / SS_SYSEX_WIRE_PER_GROUP;
    decoded = groups * SS_SYSEX_DATA_PER_GROUP;
    if (decoded < SS_XFER_HEADER_BYTES + SS_XFER_TRAILER_BYTES) {
        return SS_SYSEX_INVALID;
    }
    if (out == NULL || out_cap < decoded) return SS_SYSEX_RANGE;
    if (decode_groups(wire, groups, decoded, out, 0) != SS_SYSEX_OK) {
        return SS_SYSEX_INVALID;
    }
    expected = (size_t)SS_XFER_HEADER_BYTES + read_u16(out + 12) +
        SS_XFER_TRAILER_BYTES;
    if (expected > decoded || expected > SS_SYSEX_MAX_RAW) {
        return SS_SYSEX_INVALID;
    }
    /* Representación mínima: un marco no puede viajar con un grupo vacío de
     * más. Evita dos cables distintos para el mismo marco. */
    {
        size_t canonical = 0;
        if (!ss_sysex_encoded_size(expected, &canonical) ||
            canonical != wire_bytes) {
            return SS_SYSEX_INVALID;
        }
    }
    /* El relleno del último grupo debe ser cero: así el mensaje tiene una
     * única representación canónica y no se confunden datos con padding. */
    for (i = expected; i < decoded; ++i) {
        if (out[i] != 0) return SS_SYSEX_INVALID;
    }
    *out_len = expected;
    return SS_SYSEX_OK;
}
