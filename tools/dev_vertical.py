#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Copia de amb.c para la sonda y el emulador DEV. Conserva el upstream."""
import argparse
import hashlib
from pathlib import Path

AMB_BLOB = "05febdfdec8f862397c1328291d9b6a1a558e0d0"
AMB_PATH = Path("firmware/src/dsp/amb.c")
HOOKS = (
    ('#include "seq.c"\n', '''#include "seq.c"
#include "ss_dev_vertical.h"
#include "ss_dev_sample_link.h"

static ss_dev_vertical_t ss_dev;
static uint32_t ss_piece_seed = 0x51a7u;
#ifdef EN_WEB
__attribute__((used, visibility("default"))) void web_chaca(uint32_t seed, uint32_t mask)
{
    ss_dev_vertical_chaca(&ss_dev, seed, mask);
}
__attribute__((used, visibility("default"))) void web_chaca_tempo(uint32_t bpm)
{
    if (ss_dev.chaca_started) ss_chaca_tempo(&ss_dev.chaca, bpm);
}
#endif
/* Un productor UI, una lectura alineada del audio, sin payload adicional.
 * Bits bajos: teclas. Bits altos: contador de pánico módulo 65536. */
static volatile uint32_t ss_dev_input;
'''),
    ("        case C_SEED:\n", "        case C_SEED:\n            ss_piece_seed = (uint32_t)b;\n"),
    ("void en_lead_key(int d, int on) { post(C_LKEY, d, on); }",
     '''void en_lead_key(int d, int on)
{
    if (d < 0 || d >= SS_DEV_WHITE_KEYS) return;
    uint32_t bit = UINT32_C(1) << d;
    uint32_t value = ss_dev_input;
    ss_dev_input = on ? value | bit : value & ~bit;
}'''),
    ("void en_panic(void) { post(C_PANIC, 0, 0); }",
     '''void en_panic(void)
{
    ss_dev_input += UINT32_C(65536);
    post(C_PANIC, 0, 0); /* El UI de referencia también sigue su ciclo normal. */
}'''),
    ("void en_init(void)\n{\n    int i;", '''void en_init(void)
{
    int i;
    ss_dev_input = 0;
    (void)ss_dev_vertical_init(&ss_dev, (uint32_t)EN_SR);
    (void)ss_dev_vertical_attach_samples(&ss_dev, ss_dev_sample_link_global());'''),
    ("void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)\n{\n",
     '''void en_render(int32_t *out, uint32_t n, uint32_t gain_q12)
{
    drain(); /* UI/DSP de referencia consume su propia cola. */
#ifndef EN_WEB
    if (en_playing) {
        uint32_t parts = ((mutes & EN_M_KICK) ? 0u : 1u) | ((mutes & EN_M_CHORD) ? 0u : 2u);
        ss_dev_vertical_chaca(&ss_dev, ss_piece_seed, parts);
        ss_chaca_tempo(&ss_dev.chaca, (uint32_t)par[P_TEMPO]);
    }
    else if (ss_dev.chaca_started)
        ss_dev.chaca_mask = 0;
#endif
    uint32_t input = ss_dev_input;
    ss_dev_vertical_render(&ss_dev, out, n, gain_q12,
                           (uint16_t)input, (uint16_t)(input >> 16));
    return; /* En esta compilación el bus es exclusivamente DEV. */
'''),
)


def patch_amb(source: bytes) -> str:
    blob = hashlib.sha1(f"blob {len(source)}\0".encode() + source).hexdigest()
    if blob != AMB_BLOB:
        raise ValueError(f"amb.c fuera de la revisión auditada: {blob}")
    text = source.decode("utf-8")
    for old, new in HOOKS:
        if text.count(old) != 1:
            raise ValueError(f"ancla ambigua o ausente: {old.splitlines()[0]}")
        text = text.replace(old, new, 1)
    return text


def prepare_amb(upstream: Path) -> Path:
    upstream = upstream.resolve()
    original = upstream / AMB_PATH
    stage = upstream / "build" / "ss_vertical" / "amb.c"
    if not stage.resolve().is_relative_to(upstream) or stage.resolve() == original.resolve():
        raise ValueError("salida de amb.c fuera del staging")
    patched = patch_amb(original.read_bytes())
    stage.parent.mkdir(parents=True, exist_ok=True)
    stage.write_text(patched, encoding="utf-8", newline="\n")
    return stage


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--upstream", type=Path, required=True)
    args = parser.parse_args()
    print(prepare_amb(args.upstream))


if __name__ == "__main__":
    main()
