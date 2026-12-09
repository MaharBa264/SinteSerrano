/* SPDX-License-Identifier: GPL-3.0-only */
#include "sample_cursor.h"

/* round(2^(k/12) * 2^31), k=0..11. Generado con decimal de 60 dígitos;
 * ver docs/research/f3-fixed-point.md. Verificado por tests/audio. */
static const uint32_t semitone_q31[12] = {
    0x80000000u, 0x879C7C97u, 0x8FACD61Eu, 0x9837F052u,
    0xA14517CCu, 0xAADC0848u, 0xB504F334u, 0xBFC886BBu,
    0xCB2FF52Au, 0xD744FCCBu, 0xE411F03Au, 0xF1A1BF39u,
};

/* round(2^(c/1200) * 2^31), c=0..99. */
static const uint32_t cent_q31[100] = {
    0x80000000u, 0x8012EEDAu, 0x8025E080u, 0x8038D4F4u,
    0x804BCC35u, 0x805EC645u, 0x8071C323u, 0x8084C2D0u,
    0x8097C54Du, 0x80AACA9Au, 0x80BDD2B6u, 0x80D0DDA4u,
    0x80E3EB62u, 0x80F6FBF2u, 0x810A0F54u, 0x811D2588u,
    0x81303E8Fu, 0x81435A69u, 0x81567916u, 0x81699A98u,
    0x817CBEEEu, 0x818FE619u, 0x81A31019u, 0x81B63CEFu,
    0x81C96C9Bu, 0x81DC9F1Du, 0x81EFD476u, 0x82030CA7u,
    0x821647AFu, 0x82298590u, 0x823CC649u, 0x825009DBu,
    0x82635047u, 0x8276998Cu, 0x8289E5ACu, 0x829D34A7u,
    0x82B0867Cu, 0x82C3DB2Eu, 0x82D732BBu, 0x82EA8D24u,
    0x82FDEA6Bu, 0x83114A8Fu, 0x8324AD90u, 0x8338136Fu,
    0x834B7C2Du, 0x835EE7CAu, 0x83725647u, 0x8385C7A3u,
    0x83993BDFu, 0x83ACB2FCu, 0x83C02CFAu, 0x83D3A9DAu,
    0x83E7299Bu, 0x83FAAC3Fu, 0x840E31C5u, 0x8421BA2Fu,
    0x8435457Du, 0x8448D3AEu, 0x845C64C4u, 0x846FF8BFu,
    0x84838F9Fu, 0x84972965u, 0x84AAC612u, 0x84BE65A4u,
    0x84D2081Eu, 0x84E5AD80u, 0x84F955C9u, 0x850D00FBu,
    0x8520AF15u, 0x85346019u, 0x85481406u, 0x855BCADDu,
    0x856F849Fu, 0x8583414Cu, 0x859700E4u, 0x85AAC368u,
    0x85BE88D8u, 0x85D25135u, 0x85E61C7Fu, 0x85F9EAB6u,
    0x860DBBDBu, 0x86218FEFu, 0x863566F2u, 0x864940E4u,
    0x865D1DC5u, 0x8670FD97u, 0x8684E059u, 0x8698C60Cu,
    0x86ACAEB1u, 0x86C09A47u, 0x86D488D0u, 0x86E87A4Cu,
    0x86FC6EBAu, 0x8710661Du, 0x87246073u, 0x87385DBEu,
    0x874C5DFEu, 0x87606133u, 0x8774675Eu, 0x8788707Fu,
};

/* Bits de guarda para octavas negativas: cents >= -15199 => octava >= -13. */
enum { GUARD_BITS = 16 };

/* Entero sin signo de 128 bits en dos mitades; sólo preparación. */
typedef struct u128 {
    uint64_t hi, lo;
} u128_t;

static u128_t mul_u64_u32(uint64_t a, uint32_t b)
{
    uint64_t low = (a & 0xFFFFFFFFu) * b;
    uint64_t high = (a >> 32) * b + (low >> 32);
    u128_t r;
    r.lo = (high << 32) | (low & 0xFFFFFFFFu);
    r.hi = high >> 32;
    return r;
}

/* 0 < shift < 64. */
static u128_t shl_u128(u128_t v, unsigned shift)
{
    u128_t r;
    r.hi = (v.hi << shift) | (v.lo >> (64 - shift));
    r.lo = v.lo << shift;
    return r;
}

/* Cociente floor(n/d) por resta y desplazamiento, sin `/` ni `%` de 64 bits
 * (en CPU de 32 bits generarían __udivdi3). 128 iteraciones; sólo prepare. */
static u128_t div_u128_u32(u128_t n, uint32_t d)
{
    u128_t q = {0, 0};
    uint64_t rem = 0;
    int bit;
    for (bit = 127; bit >= 0; --bit) {
        uint64_t in = bit >= 64 ? (n.hi >> (bit - 64)) & 1u : (n.lo >> bit) & 1u;
        rem = (rem << 1) | in; /* rem < 2d < 2^33. */
        if (rem >= d) {
            rem -= d;
            if (bit >= 64) q.hi |= UINT64_C(1) << (bit - 64);
            else q.lo |= UINT64_C(1) << bit;
        }
    }
    return q;
}

ss_audio_result_t ss_sample_step(uint32_t source_rate_hz,
                                 uint32_t output_rate_hz,
                                 const ss_sample_pitch_t *pitch,
                                 uint64_t *out_step_q32)
{
    int32_t cents = 0, octave, rest;
    uint64_t ratio_q32, step;
    u128_t scaled;
    unsigned shift;
    if (out_step_q32 == NULL) return SS_AUDIO_INVALID;
    *out_step_q32 = 0;
    if (pitch == NULL || source_rate_hz == 0 || output_rate_hz == 0 ||
        (pitch->tonal != 0 && pitch->tonal != 1)) {
        return SS_AUDIO_INVALID;
    }
    if (pitch->tonal) {
        if (pitch->root_midi > 127 || pitch->target_midi > 127 ||
            pitch->root_cents < -99 || pitch->root_cents > 99 ||
            pitch->target_cents < -1200 || pitch->target_cents > 1200 ||
            pitch->user_cents < -1200 || pitch->user_cents > 1200) {
            return SS_AUDIO_INVALID;
        }
        /* Convertir antes de restar para evitar promoción unsigned/MIDI.
         * |cents| <= 12700+2400+99: cabe en int32 y en 32-bit sin helpers. */
        cents = 100 * ((int32_t)pitch->target_midi - (int32_t)pitch->root_midi) +
                pitch->target_cents + pitch->user_cents - pitch->root_cents;
    }
    /* Octava por piso (cents negativos) y resto en [0,1200). */
    octave = cents / 1200;
    rest = cents - octave * 1200;
    if (rest < 0) {
        rest += 1200;
        --octave;
    }
    /* Q31*Q31 = Q62 en [2^62, 2^63); redondeo a Q32 en [2^32, 2^33). */
    ratio_q32 = ((uint64_t)semitone_q31[rest / 100] * cent_q31[rest % 100] +
                 (UINT64_C(1) << 29)) >> 30;
    /* step*2^G = ratio*Fs_fuente*2^(octava+G) / Fs_salida. octava+G en
     * [3,28]: numerador < 2^33 * 2^32 * 2^28 = 2^93, cabe en 128 bits. */
    scaled = mul_u64_u32(ratio_q32, source_rate_hz);
    shift = (unsigned)(octave + GUARD_BITS);
    scaled = shl_u128(scaled, shift);
    scaled = div_u128_u32(scaled, output_rate_hz);
    /* Paso válido <= 2^34, es decir cociente <= 2^(34+G) << 2^64. */
    if (scaled.hi != 0 || scaled.lo > (SS_SAMPLE_MAX_STEP_Q32 << GUARD_BITS)) {
        return SS_AUDIO_RANGE;
    }
    step = (scaled.lo + (UINT64_C(1) << (GUARD_BITS - 1))) >> GUARD_BITS;
    if (step < SS_SAMPLE_MIN_STEP_Q32 || step > SS_SAMPLE_MAX_STEP_Q32) {
        return SS_AUDIO_RANGE;
    }
    *out_step_q32 = step;
    return SS_AUDIO_OK;
}

ss_audio_result_t ss_sample_cursor_prepare(ss_sample_cursor_t *cursor,
                                           const ss_pcm_source_t *source,
                                           uint32_t output_rate_hz,
                                           const ss_sample_pitch_t *pitch)
{
    ss_sample_cursor_t candidate = {0};
    ss_audio_result_t result;
    if (cursor == NULL) return SS_AUDIO_INVALID;
    result = ss_pcm_source_validate(source);
    if (result == SS_AUDIO_OK) {
        candidate.source = *source;
        result = ss_sample_step(source->sample_rate_hz, output_rate_hz,
                                pitch, &candidate.step_q32);
    }
    /* Completar lecturas antes de escribir: source puede ser cursor.source. */
    *cursor = (ss_sample_cursor_t){0};
    if (result == SS_AUDIO_OK) {
        candidate.active = 1;
        *cursor = candidate;
    }
    return result;
}

static ss_audio_result_t validate_cursor(const ss_sample_cursor_t *cursor)
{
    ss_audio_result_t result;
    if (cursor == NULL) return SS_AUDIO_INVALID;
    result = ss_pcm_source_validate(&cursor->source);
    if (result != SS_AUDIO_OK) return result;
    if (cursor->step_q32 < SS_SAMPLE_MIN_STEP_Q32 ||
        cursor->step_q32 > SS_SAMPLE_MAX_STEP_Q32 ||
        (cursor->active != 0 && cursor->active != 1) ||
        cursor->source_frame > cursor->source.frame_count ||
        (cursor->active && cursor->source_frame == cursor->source.frame_count)) {
        return SS_AUDIO_INVALID;
    }
    return SS_AUDIO_OK;
}

static void advance_cursor(ss_sample_cursor_t *cursor)
{
    /* fracción < 2^32 y paso <= 2^34: fase < 5*2^32, entero <= 4.
     * Sólo suma, desplazamiento y truncado; sin división ni seek. */
    uint64_t phase = (uint64_t)cursor->fraction_q32 + cursor->step_q32;
    uint32_t whole = (uint32_t)(phase >> 32);
    uint64_t remaining = cursor->source.frame_count - cursor->source_frame;
    if ((uint64_t)whole >= remaining) {
        cursor->source_frame = cursor->source.frame_count;
        cursor->fraction_q32 = 0;
        cursor->active = 0;
    } else {
        cursor->source_frame += whole;
        cursor->fraction_q32 = (uint32_t)phase;
    }
}

ss_audio_result_t ss_sample_cursor_render(ss_sample_cursor_t *cursor,
                                          float *out, uint32_t out_frames,
                                          uint32_t *rendered_frames)
{
    ss_audio_result_t result;
    uint32_t i, rendered = 0;
    if (rendered_frames != NULL) *rendered_frames = 0;
    /* Un buffer de este tamaño debe ser representable antes de escribirlo.
     * Comparación con constante: sin división en tiempo de ejecución. */
    if (!ss_audio_block_fits(out_frames)) return SS_AUDIO_RANGE;
    if (out_frames != 0 && out == NULL) return SS_AUDIO_INVALID;
    for (i = 0; i < out_frames; ++i) out[i] = 0.0f;
    if (rendered_frames == NULL) return SS_AUDIO_INVALID;
    result = validate_cursor(cursor);
    if (result != SS_AUDIO_OK) return result;
    for (i = 0; i < out_frames && cursor->active; ++i) {
        result = ss_pcm_linear(&cursor->source, cursor->source_frame,
                               cursor->fraction_q32, &out[i]);
        if (result != SS_AUDIO_OK) {
            cursor->active = 0;
            *rendered_frames = rendered;
            return result;
        }
        ++rendered;
        advance_cursor(cursor);
    }
    *rendered_frames = rendered;
    return rendered == out_frames ? SS_AUDIO_OK : SS_AUDIO_END;
}
