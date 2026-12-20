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

ROOT = Path(__file__).resolve().parents[1]
EXTRA = ["-std=c11", "-Wno-missing-braces"]
KEEP = [
    "ss_bridge_init", "ss_bridge_publish", "ss_bridge_request_all_off", "ss_safety_init",
    "ss_safety_begin_block", "ss_safety_take", "ss_control_push", "ss_control_drain",
    "ss_control_owner_init", "ss_music_profile_emit", "ss_music_live_response",
    "ss_serrana_frame", "ss_sample_store_mount", "ss_sample_transfer_process",
    "ss_sample_voice_render",
    # F2 música/sonido (ADR-0007 a ADR-0011): forma, armonía, melodía y banco de sonidos.
    "ss_music_form_at", "ss_music_harmony_chord", "ss_music_melody_bar",
    "ss_sound_assign", "ss_sound_step",
]


def sha(data):
    return hashlib.sha256(data).hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--upstream", required=True, type=Path)
    ap.add_argument("--out", required=True, type=Path)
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

    # Tamaño por módulo (secciones del objeto) y uso de pila por función
    # (-fstack-usage, compilación aparte que no entra en ninguna imagen).
    sizes = {}
    for obj in objects:
        text = build.tc("common/bin/objdump", "-h", obj)
        row = {}
        for name, size in re.findall(r"^\s*\d+\s+(\.\S+)\s+([0-9a-f]+)\s", text, re.M):
            key = ("text" if name.startswith(".text") else "rodata" if name.startswith(".rodata")
                   else "data" if name.startswith(".data") else "bss" if name.startswith(".bss") else None)
            if key:
                row[key] = row.get(key, 0) + int(size, 16)
        sizes[obj.name] = row
    report["module_sizes"] = sizes
    sudir = build.OUT / "ss_su"
    sudir.mkdir(parents=True, exist_ok=True)
    stack = {}
    for src in sorted(stage.rglob("*.c")):
        rel = src.relative_to(stage).as_posix()
        obj = sudir / (rel.replace("/", "__")[:-2] + ".o")
        try:
            build.tc("cc", *flags, "-fstack-usage", "-c", src, "-o", obj)
        except SystemExit:
            continue
        su = obj.with_suffix(".su")
        if su.exists():
            for line in su.read_text(errors="replace").splitlines():
                parts = line.split("\t")
                if len(parts) >= 2 and parts[1].strip().isdigit():
                    stack[f"{rel}:{parts[0].split(':')[-1]}"] = int(parts[1])
    report["stack_top"] = dict(sorted(stack.items(), key=lambda kv: -kv[1])[:25])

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
