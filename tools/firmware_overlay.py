#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Overlay de enlace: módulos de SinteSerrano dentro de la imagen DEV de NACHTFAHRT.

No modifica archivos versionados del upstream: copia src/ a build/ss_src (directorio
de salida ignorado por el upstream), compila con las banderas de la aplicación y
agrega los objetos al enlace de tools/build.py. Produce tres imágenes:

1. baseline: build_app() sin cambios.
2. inerte: con los objetos agregados y sin referencias. Con --gc-sections debe
   ser idéntica byte a byte al baseline (los módulos no alteran el firmware).
3. retenida: igual, forzando con --undefined los símbolos públicos elegidos. Mide
   el tamaño real enlazado y corre los verificadores upstream (soft-double,
   llamadas desde .ram_text, límites, MMIO). Nadie llama a esas funciones: no es
   una imagen para instalar ni cambia el comportamiento musical.

No empaqueta, no usa loader ni SDK y no flashea. Uso:
  python3 tools/firmware_overlay.py --upstream third_party/nachtfahrt --out DIR
"""
import argparse
import hashlib
import io
import json
import re
import shutil
import sys
from pathlib import Path
from dev_vertical import AMB_PATH, prepare_amb
from dev_usb_samples import prepare_usb_main

ROOT = Path(__file__).resolve().parents[1]
EXTRA = ["-std=c11", "-Wno-missing-braces"]
KEEP = [
    "ss_bridge_init", "ss_bridge_publish", "ss_bridge_request_all_off", "ss_safety_init",
    "ss_safety_begin_block", "ss_safety_take", "ss_control_push", "ss_control_drain",
    "ss_control_owner_init", "ss_music_profile_emit", "ss_music_live_response",
    "ss_serrana_frame", "ss_sample_store_mount", "ss_sample_transfer_process",
    "ss_sample_voice_render",
    "ss_music_phrase_vary", "ss_sample_asset_voice_prepare", "ss_sysex_encode_xfer", "ss_sysex_decode_xfer",
]
VERTICAL_UNITS = ("ss_dev_vertical", "ss_dev_voice", "ss_dev_sample_link")
SNAPSHOT_HOOKS = ("en_lead_key", "en_panic", "en_render")


def sha(data):
    return hashlib.sha256(data).hexdigest()


def snapshot_listing(symbols, disassembly):
    """Extrae símbolo y código de los accesos al snapshot para auditar pi32v2."""
    def symbol(name):
        entry = re.search(rf"^([0-9a-f]+)[ \t]+[^\n]*\b([0-9a-f]+)[ \t]+{name}$", symbols, re.M)
        if not entry:
            raise ValueError(f"falta {name} en la tabla de símbolos")
        return int(entry[1], 16), int(entry[2], 16), entry[0]

    address, size, entry = symbol("ss_dev_input")
    if address % 4 or size != 4:
        raise ValueError(f"snapshot en {address:#x} con tamaño {size}: se espera una palabra alineada")

    listing = [entry]
    instructions = [
        (int(line[1], 16), line[0])
        for line in re.finditer(r"^[ \t]*([0-9a-f]+):[ \t]+[^\n]+", disassembly, re.M)
    ]
    for hook in SNAPSHOT_HOOKS:
        start, length, entry = symbol(hook)
        code = [line for ip, line in instructions if start <= ip < start + length]
        if not code:
            raise ValueError(f"sin instrucciones para {entry}")
        listing.append("\n".join([entry, *code]))
    return "\n\n".join(listing) + "\n"


def vertical_build(build, upstream, objects, includes, flags, out, report, usb_samples):
    """Una compilación adicional utiliza enganches reales en una copia exacta."""
    patched = prepare_amb(upstream)
    live_dir = patched.parent
    live_inc = f"-I{live_dir.relative_to(build.SRC)}"
    dsp_inc = f"-I{AMB_PATH.parent}"
    units = VERTICAL_UNITS + (("ss_usb_samples",) if usb_samples else ())
    for unit in units:
        for extension in ("h", "c"):
            name = f"{unit}.{extension}"
            shutil.copyfile(ROOT / "firmware" / name, live_dir / name)
    extra = []
    for unit in units:
        obj = live_dir / f"{unit}.o"
        build.tc("cc", *flags, live_inc, "-c", live_dir / f"{unit}.c", "-o", obj)
        extra.append(obj)

    original_tc = build.tc
    original_amb = build.FW / "src/dsp/amb.c"
    original_main = build.FW / "src/main.c"
    usb_main = prepare_usb_main(upstream, live_dir) if usb_samples else None

    def tc(tool, *args):
        a = list(args)
        if tool == "cc" and original_amb in a:
            a[a.index(original_amb)] = patched
            a = [*includes, live_inc, dsp_inc, *a]
        if tool == "cc" and usb_main is not None and original_main in a:
            a[a.index(original_main)] = usb_main
            a = [arg for arg in a if not str(arg).startswith("-DEN_CDC=")]
            a = [*includes, live_inc, "-DEN_CDC=1", *a]
        if tool == "pi32v2/bin/ld":
            at = a.index("-o")
            a[at:at] = [*objects, *extra]
        return original_tc(tool, *a)

    build.tc = tc
    try:
        image, syms, dis, ram_text = build.build_app()
        errors, notes = build.check(image, syms, dis, ram_text)
        errors += build.mmio_check()
    finally:
        build.tc = original_tc
    hooks = ["ss_dev_vertical_init", "ss_dev_vertical_render", "ss_dev_voice_render"]
    if usb_samples:
        hooks += ["ss_usb_samples_init", "ss_usb_samples_rx_push", "ss_usb_samples_disconnect"]
    missing = [name for name in hooks if not re.search(rf"\s{re.escape(name)}$", syms, re.M)]
    try:
        snapshot = snapshot_listing(syms, dis)
    except ValueError as exc:
        errors.append(str(exc))
    else:
        (out / "vertical.snapshot.txt").write_text(snapshot, encoding="utf-8")
        print("CHECK VERTICAL: snapshot pi32v2")
        print(snapshot, end="")
    report["vertical"] = {
        "bytes": len(image), "sha256": sha(image),
        "delta_bytes": len(image) - report["baseline_bytes"],
        "missing_hooks": missing, "checks": notes, "errors": errors,
    }
    if usb_samples:
        state = re.search(r"^[^\n]+\b([0-9a-f]+)[ \t]+ss_dev_usb_samples$", syms, re.M)
        if state is None:
            errors.append("falta el estado RAM del endpoint CDC")
        else:
            state_bytes = int(state[1], 16)
            report["vertical"]["usb_samples_state_bytes"] = state_bytes
            print(f"CHECK VERTICAL: estado USB de muestras {state_bytes} B")
    report["failures"] += [f"vertical: {e}" for e in errors + missing]
    (out / "vertical.symbols.txt").write_text(syms, encoding="utf-8")
    for note in notes:
        print("CHECK VERTICAL:", note)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--upstream", required=True, type=Path)
    ap.add_argument("--out", required=True, type=Path)
    ap.add_argument("--vertical", action="store_true", help="probar además el enganche DEV")
    ap.add_argument("--usb-samples", action="store_true", help="activar CDC en la aplicación DEV")
    args = ap.parse_args()
    upstream = args.upstream.resolve()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    sys.path.insert(0, str(upstream / "tools"))
    import build  # noqa: E402  (tools/build.py de NACHTFAHRT)

    report = {"upstream": str(upstream), "keep_requested": KEEP, "modules": {}, "failures": []}
    build.OUT.mkdir(parents=True, exist_ok=True)
    build.generate()
    base_img, *_ = build.build_app()
    report["baseline_sha256"] = sha(base_img)
    report["baseline_bytes"] = len(base_img)

    # Copia de las fuentes propias dentro del árbol de salida del upstream.
    stage = build.OUT / "ss_src"
    if stage.exists():
        shutil.rmtree(stage)
    shutil.copytree(ROOT / "src", stage)
    objdir = build.OUT / "ss_obj"
    objdir.mkdir(parents=True, exist_ok=True)
    includes = sorted({f"-I{p.parent.relative_to(build.SRC)}" for p in stage.rglob("*.h")})
    flags = [*build.CFLAGS, *build.FPU, *EXTRA, *includes]
    objects = []
    for src in sorted(stage.rglob("*.c")):
        rel = src.relative_to(stage).as_posix()
        obj = objdir / (rel.replace("/", "__")[:-2] + ".o")
        try:
            build.tc("cc", *flags, "-c", src, "-o", obj)
            objects.append(obj)
            report["modules"][rel] = "compilado"
        except SystemExit as error:
            report["modules"][rel] = f"no compila: {error}"
    report["objects"] = len(objects)

    original_tc = build.tc

    def link_with(extra_args):
        def tc(tool, *a):
            if tool == "pi32v2/bin/ld":
                a = list(a)
                at = a.index("-o")
                a[at:at] = [*extra_args, *objects]
            return original_tc(tool, *a)
        return tc

    # Imagen inerte: mismos objetos, sin referencias.
    build.tc = link_with([])
    try:
        inert_img, *_ = build.build_app()
    finally:
        build.tc = original_tc
    report["inert_sha256"] = sha(inert_img)
    report["inert_identical"] = inert_img == base_img
    if not report["inert_identical"]:
        report["failures"].append("la imagen inerte difiere del baseline")

    # Imagen retenida: fuerza los símbolos públicos disponibles.
    available = []
    for obj in objects:
        text = original_tc("common/bin/objdump", "-t", obj)
        available += re.findall(r"\sF\s+\S+\s+[0-9a-f]+\s+(\w+)$", text, re.M)
    keep = [s for s in KEEP if s in available]
    report["keep_linked"] = keep
    report["keep_missing"] = [s for s in KEEP if s not in available]
    # Gate bloqueante (ADR-0005): todo módulo compila y todo símbolo público enlaza.
    report["failures"] += [f"{rel}: {state}" for rel, state in report["modules"].items()
                           if state != "compilado"]
    if report["keep_missing"]:
        report["failures"].append("símbolos no disponibles: " + ", ".join(report["keep_missing"]))
    build.tc = link_with([f"--undefined={s}" for s in keep])
    captured = io.StringIO()
    real_stderr = sys.stderr
    try:
        sys.stderr = captured  # build.tc escribe allí la salida de la herramienta
        try:
            kept_img, syms, dis, ram_text = build.build_app()
        finally:
            sys.stderr = real_stderr
        errors, notes = build.check(kept_img, syms, dis, ram_text)
        errors += build.mmio_check()
        report["kept_sha256"] = sha(kept_img)
        report["kept_bytes"] = len(kept_img)
        report["kept_delta_bytes"] = len(kept_img) - len(base_img)
        report["kept_checks"] = notes
        report["kept_errors"] = errors
        report["failures"] += [f"verificador upstream: {e}" for e in errors]
        (out / "kept.symbols.txt").write_text(syms)
    except SystemExit as error:
        lines = [l for l in captured.getvalue().splitlines() if l.strip()]
        undefined = sorted(set(re.findall(r"undefined (?:symbol|reference to)[: `']+(\w+)",
                                          captured.getvalue())))
        report["kept_undefined"] = undefined
        report["failures"].append(f"enlace retenido falló: {error}; símbolos indefinidos: "
                                  f"{', '.join(undefined) or '?'}; " + " | ".join(lines[:6]))
    finally:
        build.tc = original_tc

    if (args.vertical or args.usb_samples) and not report["failures"]:
        try:
            vertical_build(build, upstream, objects, includes, flags, out, report, args.usb_samples)
        except (OSError, ValueError, SystemExit) as error:
            report["failures"].append(f"compilación vertical falló: {error}")

    (out / "overlay.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n",
                                      encoding="utf-8")
    print(json.dumps({k: v for k, v in report.items() if k != "kept_checks"}, indent=2,
                     ensure_ascii=False))
    for note in report.get("kept_checks", []):
        print("CHECK:", note)
    print("Alcance: imagen DEV app-only sin SDK, loader ni paquete; no se instala ni se flashea.")
    return 1 if report["failures"] else 0


if __name__ == "__main__":
    sys.exit(main())
