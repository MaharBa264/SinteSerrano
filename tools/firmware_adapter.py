#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Imagen DEV de SinteSerrano sobre NACHTFAHRT (adaptador fm1/ss_fm1_glue.c).

Como tools/firmware_overlay.py, no modifica archivos versionados del upstream:
copia src/ y fm1/ al árbol de salida, compila con las banderas de la aplicación
y enlaza con --wrap=en_render --wrap=en_play, de modo que la interrupción de audio
de NACHTFAHRT llama al motor de SinteSerrano (src/engine). Corre los
verificadores upstream (soft-double, .ram_text, límites de RAM y pool, MMIO).

Con --sdk arma además el paquete instalable .fwsc con el loader y el empaquetador
del propio NACHTFAHRT (sin cambios de loader, particiones ni rescate). Este
script nunca flashea: instalar es una decisión humana. Uso:
  python3 tools/firmware_adapter.py --upstream third_party/nachtfahrt --out DIR [--sdk SDK]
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
WRAP = ["en_render", "en_play"]
VERSION = "SS-DEV"
NAME = "sinteserrano-dev"


def sha(data):
    return hashlib.sha256(data).hexdigest()


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--upstream", required=True, type=Path)
    ap.add_argument("--out", required=True, type=Path)
    ap.add_argument("--sdk", type=Path, help="SDK JieLi AC79 para empaquetar el .fwsc")
    args = ap.parse_args()
    upstream = args.upstream.resolve()
    out = args.out.resolve()
    out.mkdir(parents=True, exist_ok=True)
    sys.path.insert(0, str(upstream / "tools"))
    import build  # noqa: E402  (tools/build.py de NACHTFAHRT)
    import fm1pkg_make  # noqa: E402

    report = {"upstream": str(upstream), "wrap": WRAP, "modules": {}, "failures": []}
    build.OUT.mkdir(parents=True, exist_ok=True)
    build.VERSION = VERSION
    build.generate()

    stage = build.OUT / "ss_src"
    if stage.exists():
        shutil.rmtree(stage)
    shutil.copytree(ROOT / "src", stage / "src")
    shutil.copytree(ROOT / "fm1", stage / "fm1")
    objdir = build.OUT / "ss_adapter_obj"
    if objdir.exists():
        shutil.rmtree(objdir)
    objdir.mkdir(parents=True)
    includes = sorted({f"-I{p.parent}" for p in (stage / "src").rglob("*.h")})
    upstream_inc = [f"-I{upstream / 'firmware' / 'hal'}", f"-I{upstream / 'firmware' / 'src'}",
                    f"-I{build.OUT / 'gen'}"]
    flags = [*build.CFLAGS, *build.FPU, *EXTRA, *includes]
    objects = []
    for src in sorted(stage.rglob("*.c")):
        rel = src.relative_to(stage).as_posix()
        obj = objdir / (rel.replace("/", "__")[:-2] + ".o")
        extra = [f'-DEN_VERSION="{VERSION}"', *upstream_inc] if rel.startswith("fm1/") else []
        try:
            build.tc("cc", *flags, *extra, "-c", src, "-o", obj)
            objects.append(obj)
            report["modules"][rel] = "compilado"
        except SystemExit as error:
            report["modules"][rel] = f"no compila: {error}"
            report["failures"].append(f"{rel}: no compila: {error}")

    original_tc = build.tc

    def tc(tool, *a):
        if tool == "pi32v2/bin/ld":
            a = list(a)
            at = a.index("-o")
            a[at:at] = [*(f"--wrap={s}" for s in WRAP), *objects]
        return original_tc(tool, *a)

    captured = io.StringIO()
    real_stderr = sys.stderr
    build.tc = tc
    img = None
    try:
        sys.stderr = captured
        try:
            img, syms, dis, ram_text = build.build_app()
        finally:
            sys.stderr = real_stderr
        errors, notes = build.check(img, syms, dis, ram_text)
        errors += build.mmio_check()
        report["image_bytes"] = len(img)
        report["image_sha256"] = sha(img)
        report["checks"] = notes
        report["errors"] = errors
        report["failures"] += [f"verificador upstream: {e}" for e in errors]
        for s in WRAP:
            if not re.search(r"\s__wrap_" + s + r"$", syms, re.M):
                report["failures"].append(f"__wrap_{s} no quedó enlazado")
        m = re.search(r"^([0-9a-f]+) .*\.pool.*\sengine$", syms, re.M)
        report["engine_in_pool"] = bool(m)
        (out / f"{NAME}.symbols.txt").write_text(syms)
        (out / f"{NAME}.bin").write_bytes(img)
    except SystemExit as error:
        undefined = sorted(set(re.findall(r"undefined (?:symbol|reference to)[: `']+(\w+)", captured.getvalue())))
        lines = [l for l in captured.getvalue().splitlines() if l.strip()]
        report["failures"].append(f"enlace falló: {error}; indefinidos: {', '.join(undefined) or '?'}; "
                                  + " | ".join(lines[:6]))
    finally:
        build.tc = original_tc

    if img is not None and args.sdk and not report["failures"]:
        fm1pkg_make.SDK = args.sdk.resolve()
        bad = [rel for rel, digest in build.SDK_SHA256.items()
               if hashlib.sha256(fm1pkg_make.sdk_file(rel)).hexdigest() != digest]
        if bad:
            report["failures"].append("SDK distinto del probado por NACHTFAHRT: " + ", ".join(bad))
        else:
            ota = build.build_loader()
            pkg = fm1pkg_make.ufw(fm1pkg_make.flash_image(img, fm1pkg_make.KEY), ota, build.PRODUCT)
            (out / f"{NAME}.fwsc").write_bytes(pkg)
            report["package"] = f"{NAME}.fwsc"
            report["package_bytes"] = len(pkg)
            report["package_sha256"] = sha(pkg)
            report["identity"] = build.PRODUCT

    (out / f"{NAME}.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps({k: v for k, v in report.items() if k != "checks"}, indent=2, ensure_ascii=False))
    for note in report.get("checks", []):
        print("CHECK:", note)
    print("Imagen DEV: no se instala ni se flashea desde aquí.")
    return 1 if report["failures"] else 0


if __name__ == "__main__":
    sys.exit(main())
