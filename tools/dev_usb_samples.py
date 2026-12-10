#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Prepara main y CDC fuera del árbol versionado de NACHTFAHRT."""
import hashlib
from pathlib import Path


MAIN_BLOB = "07ae67746db25866854576a0befe69962e1126ba"
USB_BLOB = "0352d87572a7dabff08130882c6f046908d2f3cc"
ROOT = Path(__file__).resolve().parents[1]


def read_pinned(path, expected):
    raw = path.read_bytes()
    blob = hashlib.sha1(f"blob {len(raw)}\0".encode() + raw).hexdigest()
    if blob != expected:
        raise ValueError(f"{path.name} fuera de la revisión auditada: {blob}")
    return raw.decode("utf-8")


def replace_anchor(source, old, new):
    if source.count(old) != 1:
        raise ValueError(f"ancla CDC ambigua o ausente: {old.splitlines()[0]}")
    return source.replace(old, new, 1)


def patch_driver(source):
    indices = "static volatile uint32_t ci_w, ci_r, co_w, co_r;\n"
    source = replace_anchor(source, indices, indices + """static volatile uint32_t ss_cdc_epoch;
static volatile uint8_t ss_cdc_ready;
""")
    config = "        usb.config = s[2];\n"
    source = replace_anchor(source, config, config + """#if FELUCCA_CDC
        cdc.dtr = 0;   /* una configuración nueva empieza con el puerto cerrado */
#endif
""")
    old = """#if FELUCCA_CDC
    if (usb.config) {
        if (ir & 0x08u)
            cdc.rx_pend = 1;
        if (cdc.rx_pend)                                /* not every poll: 3 SIE round trips each */
            ep3_rx();
        if (cdc.dtr)
            ep3_tx();
    }
#endif"""
    new = """#if FELUCCA_CDC
    uint8_t ready = usb.config == 1u && !usb.suspended && cdc.dtr;
    if (ready != ss_cdc_ready) {
        /* El bucle principal toca los índices sólo con interrupciones inhibidas. */
        ci_r = ci_w;
        co_r = co_w;
        if (!ready && usb.config) {
            sie_wr(S_INDEX, 3);
            if (sie_rd(S_TXCSR1) & 0x01u)
                sie_wr(S_TXCSR1, 0x08u);  /* FlushFIFO sin reiniciar el data toggle */
        }
        ss_cdc_ready = ready;
        ++ss_cdc_epoch;
    }
    if (usb.config) {
        if (ir & 0x08u)
            cdc.rx_pend = 1;
        if (cdc.rx_pend)
            ep3_rx();
        if (ready)
            ep3_tx();
        else
            ci_r = ci_w;
    }
#endif"""
    return replace_anchor(source, old, new)


def prepare_usb_main(upstream, stage):
    upstream = upstream.resolve()
    if stage.resolve() != upstream / "build" / "ss_vertical":
        raise ValueError("staging CDC fuera de build/ss_vertical")
    src = upstream / "firmware" / "src"
    main = read_pinned(src / "main.c", MAIN_BLOB)
    driver = patch_driver(read_pinned(src / "usb.c", USB_BLOB))
    main = replace_anchor(main, '#include "usb.c"\n', """#include "ss_dev_usb_driver.c"
#if EN_CDC
#include "ss_dev_usb_cdc.inc"
#endif
""")
    glue = (ROOT / "firmware" / "ss_dev_usb_cdc.inc").read_text(encoding="utf-8")
    for name, content in (("ss_dev_main.c", main), ("ss_dev_usb_driver.c", driver),
                          ("ss_dev_usb_cdc.inc", glue)):
        destination = stage / name
        if destination.resolve().parent != stage.resolve():
            raise ValueError(f"salida CDC fuera del staging: {name}")
        destination.write_text(content, encoding="utf-8", newline="\n")
    return stage / "ss_dev_main.c"
