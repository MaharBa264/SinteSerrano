#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Sonda pi32v2: compila los módulos propios de src/ con el toolchain JieLi.

No enlaza ni produce firmware instalable, no toca el submódulo baseline y no
flashea. Compila cada .c con las banderas de la aplicación upstream (CFLAGS y
FPU de tools/build.py de NACHTFAHRT v1.0.2), mide secciones y lista símbolos
externos. Falla si aparece un helper soft-double, porque la FPU del AC79 es
de precisión simple y el verificador upstream los rechaza en la imagen.

Uso: python3 tools/firmware_probe.py --toolchain DIR --out DIR
"""
import argparse
import json
import re
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
# Tomado de NACHTFAHRT 5c3d69c tools/build.py: CFLAGS + FPU de build_app().
CFLAGS = ["-Os", "-ffunction-sections", "-fno-builtin", "-Wall", "-Wno-unused-function"]
FPU = ["-mcpu=r3", "-mfprev1", "-ffp-contract=off"]
# clang 4.0.1 advierte -Wmissing-braces ante el inicializador universal {0}
# (falso positivo corregido en versiones posteriores); el resto sigue con -Werror.
EXTRA = ["-std=c11", "-Werror", "-Wno-missing-braces"]
SOFT_DOUBLE = re.compile(
    r"^__(?:add|sub|mul|div|neg|cmp|eq|ne|lt|le|gt|ge|un|extendsf|truncdf|fixdf|"
    r"fixunsdf|floatsidf|floatunsidf|floatdidf|floatundidf)\w*df\w*$")
SOFT_DOUBLE_EXTRA = re.compile(r"^__(?:floatundidf|floatdidf|fixdfdi|fixunsdfdi|extendsfdf2|truncdfsf2)$")
INT64_HELPERS = re.compile(r"^__(?:u?divdi3|u?moddi3|udivmoddi4|muldi3|ashldi3|lshrdi3|ashrdi3)$")
LIBM = re.compile(r"^(?:sinf?|cosf?|expf?|exp2f?|powf?|logf?|log2f?|sqrtf?|floorf?|ceilf?|fabsf?|lrintf?|roundf?)$")


def find_tool(toolchain: Path, names):
    for name in names:
        for candidate in sorted(toolchain.rglob(name)):
            if candidate.is_file():
                return candidate
    return None


def run(cmd):
    proc = subprocess.run([str(c) for c in cmd], capture_output=True, text=True)
    return proc.returncode, proc.stdout, proc.stderr


def parse_sections(text):
    sizes = {}
    for line in text.splitlines():
        parts = line.split()
        # objdump -h: Idx Name Size VMA ...
        if len(parts) >= 3 and parts[0].isdigit():
            try:
                sizes[parts[1]] = sizes.get(parts[1], 0) + int(parts[2], 16)
            except ValueError:
                pass
    group = {"text": 0, "rodata": 0, "data": 0, "bss": 0}
    for name, size in sizes.items():
        for key in group:
            if name == f".{key}" or name.startswith(f".{key}."):
                group[key] += size
    return group


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--toolchain", required=True, type=Path)
    ap.add_argument("--out", required=True, type=Path)
    args = ap.parse_args()
    tc = args.toolchain.resolve()
    clang = find_tool(tc, ["clang"])
    clang = next((p for p in tc.rglob("clang") if p.parent.parent.name == "pi32v2"), clang)
    objdump = find_tool(tc, ["llvm-objdump", "objdump"])
    nm = find_tool(tc, ["llvm-nm", "nm"])
    if clang is None or objdump is None or nm is None:
        print(f"FAIL: herramientas no encontradas clang={clang} objdump={objdump} nm={nm}")
        return 2
    out = args.out.resolve()
    if out.exists():
        shutil.rmtree(out)
    (out / "obj").mkdir(parents=True)
    includes = sorted({f"-I{p.parent}" for p in (ROOT / "src").rglob("*.h")})
    _, version, _ = run([clang, "--version"])
    report = {"compiler": version.strip().splitlines()[:1], "objdump": str(objdump.name),
              "nm": str(nm.name), "flags": CFLAGS + FPU + EXTRA, "modules": [], "failures": []}
    for src in sorted((ROOT / "src").rglob("*.c")):
        rel = src.relative_to(ROOT).as_posix()
        obj = out / "obj" / (rel.replace("/", "__") + ".o")
        code, so, se = run([clang, "-target", "pi32v2", *CFLAGS, *FPU, *EXTRA, *includes,
                            "-c", src, "-o", obj])
        entry = {"source": rel, "compiled": code == 0}
        if code != 0:
            entry["error"] = (so + se)[-4000:]
            report["failures"].append(f"{rel}: no compila con pi32v2")
            report["modules"].append(entry)
            continue
        _, head, _ = run([objdump, "-h", obj])
        _, undef, _ = run([nm, "-u", obj])
        symbols = sorted({line.split()[-1] for line in undef.splitlines() if line.strip()})
        entry["sections"] = parse_sections(head)
        entry["undefined"] = symbols
        entry["soft_double"] = [s for s in symbols if SOFT_DOUBLE.match(s) or SOFT_DOUBLE_EXTRA.match(s)]
        entry["int64_helpers"] = [s for s in symbols if INT64_HELPERS.match(s)]
        entry["libm"] = [s for s in symbols if LIBM.match(s)]
        if entry["soft_double"]:
            report["failures"].append(f"{rel}: soft-double {entry['soft_double']}")
        report["modules"].append(entry)
    totals = {"text": 0, "rodata": 0, "data": 0, "bss": 0}
    for m in report["modules"]:
        for k, v in m.get("sections", {}).items():
            totals[k] += v
    report["totals"] = totals
    (out / "probe.json").write_text(json.dumps(report, indent=2, ensure_ascii=False) + "\n",
                                    encoding="utf-8")
    lines = ["| Módulo | compila | .text | .rodata | .data | .bss | soft-double | helpers 64 bits | libm |",
             "|---|---|---|---|---|---|---|---|---|"]
    for m in report["modules"]:
        s = m.get("sections", {})
        lines.append("| {} | {} | {} | {} | {} | {} | {} | {} | {} |".format(
            m["source"], "sí" if m["compiled"] else "NO", s.get("text", "-"), s.get("rodata", "-"),
            s.get("data", "-"), s.get("bss", "-"), " ".join(m.get("soft_double", [])) or "-",
            " ".join(m.get("int64_helpers", [])) or "-", " ".join(m.get("libm", [])) or "-"))
    lines.append(f"| **Total** | | {totals['text']} | {totals['rodata']} | {totals['data']} | {totals['bss']} | | | |")
    summary = "\n".join(lines) + "\n"
    (out / "probe.md").write_text(summary, encoding="utf-8")
    print(report["compiler"])
    print(summary)
    for failure in report["failures"]:
        print("FAIL:", failure)
    for m in report["modules"]:
        if "error" in m:
            print(f"--- {m['source']}\n{m['error']}")
    print("Alcance: objetos sueltos, sin enlace, sin SDK ni firmware instalable; no flashea.")
    return 1 if report["failures"] else 0


if __name__ == "__main__":
    sys.exit(main())
