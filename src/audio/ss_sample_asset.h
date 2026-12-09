/* SPDX-License-Identifier: GPL-3.0-only */
/* A09-asset: adapta el manifest persistido v2 del almacén y una vista
 * prestada de sus bancos a los tipos de reproducción (pitch, loop, config) y
 * prepara una voz para un target MIDI. Sólo preparación/control, fuera del
 * callback: sin heap, sin libm, sin coma flotante de doble precisión, sin
 * división nativa de 64 bits ni escritura de flash.
 * Ver docs/research/f3-asset.md. */
#ifndef SS_SAMPLE_ASSET_H
#define SS_SAMPLE_ASSET_H

#include "sample_voice.h"
#include "ss_sample_store.h"

/* Política del adaptador, no un campo persistido: el registro v2 no guarda
 * crossfade. 64 frames de fuente (~2,9 ms a 22050 Hz) acotados a la mitad del
 * loop; el editor puede pedir otro valor en options. */
#define SS_SAMPLE_ASSET_DEFAULT_CROSSFADE_FRAMES 64u
/* Techo de ataque/release en frames de salida (~21,8 s a 48000 Hz). Los
 * valores mayores se acotan; no se rechazan para no romper un preset. */
#define SS_SAMPLE_ASSET_MAX_ENVELOPE_FRAMES (UINT32_C(1) << 20)
/* Target por defecto para un asset sin tono (en tonal es root_midi). */
#define SS_SAMPLE_ASSET_DEFAULT_TARGET_MIDI 60u

/* Parámetros de sesión para preparar la voz. No se persisten. options NULL
 * usa: target_midi = root_midi (tonal) o 60 (sin tono), cents 0, ataque 0,
 * release 0, gain 1.0 y crossfade = SS_SAMPLE_ASSET_DEFAULT_CROSSFADE_FRAMES.
 * Con options no NULL, crossfade 0 pide loop duro. */
typedef struct ss_sample_asset_options {
    uint8_t target_midi;      /* 0..127 */
    int16_t target_cents;     /* -1200..1200; positivo sube el objetivo */
    int16_t user_cents;       /* -1200..1200; positivo sube el objetivo */
    uint32_t attack_frames;   /* frames de salida; se acota al máximo */
    uint32_t release_frames;  /* frames de salida; se acota al máximo */
    uint32_t crossfade_frames; /* frames de fuente; se acota a (end-start)/2 */
    float gain;               /* 0..1; se acota. NaN se rechaza. */
} ss_sample_asset_options_t;

/* Traduce el manifest a pitch. Sin tono => tonal=0 y raíz/cents a cero; tonal
 * => root_midi/root_cents del manifest y target de options. Valida el target
 * 0..127 y los cents de sesión aunque el asset sea sin tono.
 * Requiere schema v2 con manifest (format PCM16 mono): un asset NO_MANIFEST o
 * v1 devuelve INVALID porque no hay raíz ni loop que traducir.
 * En error (o out NULL) deja *out a cero. */
ss_audio_result_t ss_sample_asset_pitch(const ss_sample_store_asset_t *asset,
                                        const ss_sample_asset_options_t *options,
                                        ss_sample_pitch_t *out);

/* Traduce el loop del manifest. loop_mode 0 => enabled=0 y demás campos a
 * cero. loop_mode 1 exige 0 <= start < end <= frame_count y longitud >= 2;
 * el crossfade pedido (o el default) se acota a (end-start)/2. En error deja
 * *out a cero. */
ss_audio_result_t ss_sample_asset_loop(const ss_sample_store_asset_t *asset,
                                       const ss_sample_asset_options_t *options,
                                       ss_sample_loop_t *out);

/* Config de voz = loop + ataque/release acotados + gain acotado. En error deja
 * *out a cero. */
ss_audio_result_t ss_sample_asset_voice_config(
    const ss_sample_store_asset_t *asset,
    const ss_sample_asset_options_t *options,
    ss_sample_voice_config_t *out);

/* Prepara voice con la fuente de view y el pitch/config del manifest. Antes de
 * preparar exige que view.generation, frame_count y sample_rate_hz coincidan
 * con el asset (una vista de otra generación daría datos equivocados). La
 * lease que produjo view debe seguir viva hasta que la voz termine de sonar.
 * En error deja *voice a cero. voice no debe solapar asset/view. */
ss_audio_result_t ss_sample_asset_voice_prepare(
    ss_sample_voice_t *voice, const ss_sample_store_asset_t *asset,
    const ss_sample_store_view_t *view, uint32_t output_rate_hz,
    const ss_sample_asset_options_t *options);

#endif
