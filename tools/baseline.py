#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Baseline SinteSerrano: fuentes intactas, dependencias verificadas, sin hardware."""
import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import platform
import re
import subprocess
import sys
import tarfile
import tempfile
import time
import urllib.parse
import urllib.request
import uuid
import zipfile


class BaselineError(RuntimeError):
    pass


def relative_path(value):
    p = PurePosixPath(value)
    if not value or p.is_absolute() or ".." in p.parts or "\\" in value or ":" in value or str(p) == ".":
        raise BaselineError("Ruta relativa insegura: " + value)
    return Path(*p.parts)


def child(root, name):
    root = Path(root).resolve()
    result = root / relative_path(name)
    if not result.resolve().is_relative_to(root):
        raise BaselineError("La ruta sale del directorio permitido: " + name)
    return result


def workspace(root, name=".baseline"):
    if name != ".baseline":
        raise BaselineError("Solo se permite el workspace .baseline")
    result = child(root, name)
    if result.is_symlink():
        raise BaselineError(".baseline no puede ser un enlace")
    return result


def validate_lock(lock):
    try:
        if lock["schema_version"] != 2:
            raise BaselineError("Version de lock no soportada")
        b = lock["build"]
        for sha in [lock["baseline"]["commit"], lock["baseline"]["tree"], b["sdk"]["commit"], b["emsdk"]["commit"]]:
            if not re.fullmatch(r"[0-9a-f]{40}", sha):
                raise BaselineError("Commit/arbol debe ser SHA completo")
        paths = [lock["baseline"]["target_path"], b["toolchain"]["directory"],
                 b["pillow"]["filename"], b["native"]["filename"], b["native"]["library_path"],
                 *b["sdk"]["files"], *b["expected_artifacts"]]
        for path in paths:
            relative_path(path)
        if "/" in b["pillow"]["filename"] or "/" in b["toolchain"]["directory"] or "/" in b["native"]["filename"]:
            raise BaselineError("Nombre de dependencia no es basename")
        for digest in [b["toolchain"]["sha256"], b["pillow"]["sha256"], b["native"]["sha256"],
                       *b["sdk"]["files"].values(), *b["expected_artifacts"].values()]:
            if not re.fullmatch(r"[0-9a-f]{64}", digest):
                raise BaselineError("SHA256 invalido")
        if not re.fullmatch(r"emscripten/emsdk@sha256:[0-9a-f]{64}", b["container"]["image"]):
            raise BaselineError("Imagen debe estar fijada por digest")
        if b["container"]["platform"] != "linux/amd64":
            raise BaselineError("Plataforma de build no soportada")
        for url in [lock["baseline"]["repository"], b["sdk"]["repository"], b["toolchain"]["url"], b["native"]["url"]]:
            parsed = urllib.parse.urlsplit(url)
            if parsed.scheme != "https" or not parsed.hostname or parsed.username or parsed.password:
                raise BaselineError("Origen requiere HTTPS sin credenciales")
        if b["emsdk"]["version"] != b["container"]["emcc"]:
            raise BaselineError("Emsdk y contenedor no coinciden")
        artifacts = {"build/amb.bin", "build/loader/ota.bin", "build/amb.fwsc",
                     "build/emu/amb.wasm", "build/app/amb.wasm"}
        if set(b["expected_artifacts"]) != artifacts:
            raise BaselineError("Faltan hashes de artefactos requeridos")
        if set(b["sdk"]["files"]) != {"cpu/wl82/tools/uboot.boot", "cpu/wl82/tools/cfg_tool.bin",
                                       "cpu/wl82/tools/cfg/eq_cfg_hw.bin"}:
            raise BaselineError("Inventario SDK incompleto")
    except (KeyError, TypeError, ValueError) as exc:
        raise BaselineError("Lock incompleto o invalido: " + str(exc)) from exc
    return lock


def digest(path):
    with Path(path).open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def verify_digest(path, expected):
    if digest(path) != expected:
        raise BaselineError("Checksum incorrecto: " + str(path))


def gitlink_sha(text, expected_path):
    match = re.fullmatch(r"160000 commit ([0-9a-f]{40})\t" + re.escape(expected_path) + r"\n?", text)
    if not match:
        raise BaselineError("No hay gitlink exacto en el superproyecto")
    return match.group(1)


def assert_clean(status):
    if status.strip():
        raise BaselineError("Fuentes modificadas o archivos no ignorados: " + status.strip())


def git(directory, *args):
    command = ["git", "-c", "safe.directory=" + str(Path(directory).resolve()), "-C", str(directory), *args]
    result = subprocess.run(command, capture_output=True, text=True, encoding="utf-8")
    if result.returncode:
        raise BaselineError("Git fallo: " + result.stderr.strip())
    return result.stdout


def verify_source(root, lock):
    name = lock["baseline"]["target_path"]
    source = child(root, name)
    expected = lock["baseline"]["commit"]
    if gitlink_sha(git(root, "ls-tree", "HEAD", "--", name), name) != expected:
        raise BaselineError("Gitlink distinto del lock")
    if not source.is_dir() or git(source, "rev-parse", "HEAD").strip() != expected:
        raise BaselineError("Inicializar submodulo exacto antes del build")
    if git(source, "rev-parse", "HEAD^{tree}").strip() != lock["baseline"]["tree"]:
        raise BaselineError("Arbol upstream distinto del lock")
    assert_clean(git(source, "status", "--porcelain", "--untracked-files=all"))
    return source


def run_command(args, cwd, log, env=None):
    log = Path(log)
    log.parent.mkdir(parents=True, exist_ok=True)
    with log.open("w", encoding="utf-8") as stream:
        stream.write("command=" + json.dumps([str(a) for a in args]) + "\n")
        stream.write("cwd=" + str(cwd) + "\n")
        stream.flush()
        result = subprocess.run([str(a) for a in args], cwd=cwd, env=env,
                                stdout=stream, stderr=subprocess.STDOUT)
        stream.write("\nexit_code=" + str(result.returncode) + "\n")
    if result.returncode:
        print("\n".join(log.read_text(encoding="utf-8", errors="replace").splitlines()[-24:]),
              file=sys.stderr)
        raise BaselineError("Comando fallo (exit " + str(result.returncode) + "); log: " + str(log))


def save_report(evidence, report, inside):
    path = Path(evidence) / ("summary.json" if inside else "invocation.json")
    path.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    return path


def evidence_directory(root, relative=None):
    work = workspace(root)
    base = child(work, "evidence")
    if base.is_symlink():
        raise BaselineError("La base de evidencia no puede ser un enlace")
    name = time.strftime("%Y%m%dT%H%M%SZ", time.gmtime()) + "-" + uuid.uuid4().hex[:8]
    candidate = child(root, relative) if relative else base / name
    if not candidate.resolve().is_relative_to(base.resolve()):
        raise BaselineError("Destino de evidencia invalido")
    candidate.mkdir(parents=True, exist_ok=True)
    return candidate


def archive_members(tf):
    members = [m for m in tf.getmembers() if not (m.isdir() and str(PurePosixPath(m.name)) == ".")]
    if len(members) > 50000 or sum(m.size for m in members) > 2 * 1024**3:
        raise BaselineError("Archivo excede limites de extraccion")
    for m in members:
        relative_path(m.name)
        if not (m.isfile() or m.isdir() or m.issym() or m.islnk()):
            raise BaselineError("Tipo tar no permitido: " + m.name)
        if m.issym() or m.islnk():
            target = PurePosixPath(m.linkname)
            if target.is_absolute() or "\\" in m.linkname or ":" in m.linkname:
                raise BaselineError("Enlace externo en tar")
            parts = list(PurePosixPath(m.name).parent.parts) if m.issym() else []
            for part in target.parts:
                if part == "..":
                    if not parts:
                        raise BaselineError("Enlace sale del destino")
                    parts.pop()
                elif part != ".":
                    parts.append(part)
    return members


def extract_toolchain(archive, dest):
    dest = Path(dest)
    if dest.is_symlink():
        raise BaselineError("Destino tar no puede ser symlink")
    source = {"fileobj": archive} if hasattr(archive, "read") else {"name": archive}
    with tarfile.open(mode="r:*", **source) as tf:
        members = archive_members(tf)  # Validar TODO antes de escribir.
        if not dest.exists():
            dest.mkdir(parents=True)
            tf.extractall(dest, members=members, filter="data")
        allowed = {str(relative_path(m.name)).replace("\\", "/") for m in members}
        for m in members:
            allowed.update(p.as_posix() for p in PurePosixPath(m.name).parents if str(p) != ".")
        for m in members:
            path = child(dest, m.name)
            if m.issym():
                if not path.is_symlink() or os.readlink(path) != m.linkname:
                    raise BaselineError("Enlace de toolchain alterado: " + m.name)
            elif m.isdir():
                if not path.is_dir() or path.is_symlink():
                    raise BaselineError("Directorio toolchain alterado")
            else:
                if not path.is_file() or path.is_symlink():
                    raise BaselineError("Archivo toolchain ausente/alterado")
                expected = hashlib.sha256(tf.extractfile(m).read()).hexdigest()
                verify_digest(path, expected)
        for path in dest.rglob("*"):
            if path.relative_to(dest).as_posix() not in allowed:
                raise BaselineError("Archivo ajeno en toolchain: " + str(path))


def extract_wheel(archive, dest):
    dest = Path(dest)
    if dest.is_symlink():
        raise BaselineError("Destino wheel no puede ser symlink")
    with zipfile.ZipFile(archive) as zf:
        entries = zf.infolist()
        if sum(m.file_size for m in entries) > 256 * 1024**2:
            raise BaselineError("Wheel demasiado grande")
        allowed = set()
        for m in entries:
            path = relative_path(m.filename.rstrip("/"))
            if ((m.external_attr >> 16) & 0o170000) == 0o120000:
                raise BaselineError("Symlink inesperado en wheel")
            allowed.add(path.as_posix())
            allowed.update(p.as_posix() for p in path.parents if str(p) != ".")
        if not dest.exists():
            dest.mkdir(parents=True)
            zf.extractall(dest)
        for m in entries:
            path = child(dest, m.filename.rstrip("/"))
            if m.is_dir():
                if not path.is_dir() or path.is_symlink():
                    raise BaselineError("Directorio wheel alterado")
            elif path.is_symlink() or not path.is_file() or digest(path) != hashlib.sha256(zf.read(m)).hexdigest():
                raise BaselineError("Contenido wheel alterado: " + m.filename)
        for path in dest.rglob("*"):
            if path.relative_to(dest).as_posix() not in allowed:
                raise BaselineError("Archivo ajeno en wheel: " + str(path))


def download(url, path, expected, offline=False):
    if path.exists():
        verify_digest(path, expected)
        return
    if offline:
        raise BaselineError("Dependencia ausente: ejecutar prepare")
    path.parent.mkdir(parents=True, exist_ok=True)
    partial = path.with_name(path.name + ".part")
    if partial.exists():
        raise BaselineError("Descarga parcial existente; inspeccionar sin sobreescribir: " + str(partial))
    with urllib.request.urlopen(url, timeout=60) as response:
        if urllib.parse.urlsplit(response.geturl()).scheme != "https":
            raise BaselineError("Redireccion sin HTTPS")
        with partial.open("xb") as stream:
            total = 0
            while chunk := response.read(1024 * 1024):
                total += len(chunk)
                if total > 512 * 1024**2:
                    raise BaselineError("Descarga excede limite")
                stream.write(chunk)
    verify_digest(partial, expected)
    partial.replace(path)


def prepare(root, lock, evidence, offline=False):
    work, b = workspace(root), lock["build"]
    downloads = child(work, "downloads")
    downloads.mkdir(parents=True, exist_ok=True)
    archive = downloads / "jieli.tar.xz"
    download(b["toolchain"]["url"], archive, b["toolchain"]["sha256"], offline)
    extract_toolchain(archive, work / "toolchain")
    sdk = child(work, "sdk")
    if not sdk.exists():
        if offline:
            raise BaselineError("SDK ausente: ejecutar prepare")
        run_command(["git", "clone", "--depth", "1", "--single-branch", "--branch",
                     b["sdk"]["ref"], b["sdk"]["repository"], str(sdk)],
                    root, evidence / "sdk-clone.log")
    if git(sdk, "rev-parse", "HEAD").strip() != b["sdk"]["commit"]:
        raise BaselineError("SDK distinto del lock")
    assert_clean(git(sdk, "status", "--porcelain", "--untracked-files=all"))
    for name, expected in b["sdk"]["files"].items():
        verify_digest(child(sdk, name), expected)
    wheel = downloads / b["pillow"]["filename"]
    if not wheel.exists():
        if offline:
            raise BaselineError("Pillow ausente: ejecutar prepare")
        run_command([sys.executable, "-m", "pip", "download", "--only-binary=:all:",
                     "--no-deps", "--require-hashes", "-r", str(root / "requirements/baseline.txt"),
                     "--dest", str(downloads)], root, evidence / "pillow-download.log")
    verify_digest(wheel, b["pillow"]["sha256"])
    extract_wheel(wheel, work / "python")
    native = b["native"]
    deb = downloads / native["filename"]
    download(native["url"], deb, native["sha256"], offline)
    # Leer datos del .deb; no ejecutar instalacion ni scripts del paquete.
    with tempfile.TemporaryFile(dir=downloads) as payload:
        result = subprocess.run(["dpkg-deb", "--fsys-tarfile", str(deb)],
                                stdout=payload, stderr=subprocess.PIPE)
        if result.returncode:
            raise BaselineError("No se pudo leer payload nativo: " + result.stderr.decode(errors="replace"))
        payload.seek(0)
        extract_toolchain(payload, work / "native")
    env = os.environ.copy()
    env.update(PYTHONDONTWRITEBYTECODE="1", PYTHONPATH=str(work / "python"),
               AC79_SDK=str(sdk), JIELI_DOCKER="0", CC=b["host_cc"],
               JIELI_TOOLCHAIN=str(work / "toolchain" / b["toolchain"]["directory"]))
    library = child(work / "native", native["library_path"])
    env["LD_LIBRARY_PATH"] = ":".join(filter(None, [str(library), env.get("LD_LIBRARY_PATH")]))
    return env


def check_suite(log, source):
    text = log.read_text(encoding="utf-8")
    required = {"fastmath", "encoder", "uac", "trs", "amb", "golden", "seq", "storage",
                "flash-wait", "ota-identity", "ota-entry", "update-loader", "installer",
                "rescue", "host-build", "emu", "app"}
    required.update("scenario-" + p.stem for p in (source / "tests/scenarios").glob("*.amb"))
    passed = set(re.findall(r"^\s*ok\s+(\S+)\s*$", text, re.M))
    if required - passed or "all tests passed" not in text or re.search(r"^\s*(FAIL|skip)\b", text, re.M):
        raise BaselineError("Suite incompleta: " + ", ".join(sorted(required - passed)))
    return sorted(passed)


def build(root, lock, evidence, report):
    source = verify_source(root, lock)
    env = prepare(root, lock, evidence, offline=True)
    versions = ("import sys,PIL,platform;from PIL import features;print(sys.version);"
                "print(PIL.__version__);print(platform.platform());"
                "print('raqm='+str(features.check_feature('raqm')));assert features.check_feature('raqm')")
    run_command([sys.executable, "-c", versions], root, evidence / "versions-python.log", env)
    for name, command in {"cc": ["cc", "--version"], "node": ["node", "--version"],
                          "emcc": ["emcc", "--version"]}.items():
        run_command(command, root, evidence / ("versions-" + name + ".log"), env)
    run_command([sys.executable, "tools/build.py"], source, evidence / "firmware-first.log", env)
    first = {}
    for name, expected in lock["build"]["expected_artifacts"].items():
        if name.endswith(".wasm"):
            continue
        path = child(source, name)
        verify_digest(path, expected)
        first[name] = digest(path)
    run_command(["bash", "tests/run_tests.sh"], source, evidence / "suite.log", env)
    report["checks"] = check_suite(evidence / "suite.log", source)
    run_command([sys.executable, "tools/build.py"], source, evidence / "firmware-repeat.log", env)
    second = {}
    for name, expected in lock["build"]["expected_artifacts"].items():
        path = child(source, name)
        verify_digest(path, expected)
        second[name] = digest(path)
    if any(second[name] != value for name, value in first.items()):
        raise BaselineError("Build repetido no es identico")
    report["artifacts"] = second
    report["repeat_identical"] = True
    verify_source(root, lock)


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=["check", "prepare", "all"])
    parser.add_argument("--config-only", action="store_true")
    parser.add_argument("--inside", action="store_true", help=argparse.SUPPRESS)
    parser.add_argument("--evidence", help=argparse.SUPPRESS)
    args = parser.parse_args(argv)
    root = Path(__file__).resolve().parents[1]
    evidence, report = None, {"result": "failed", "action": args.action}
    try:
        lock = validate_lock(json.loads((root / "upstreams.lock.json").read_text(encoding="utf-8")))
        pillow = lock["build"]["pillow"]
        expected_requirement = "Pillow==" + pillow["version"] + " --hash=sha256:" + pillow["sha256"]
        if (root / "requirements/baseline.txt").read_text(encoding="utf-8").strip() != expected_requirement:
            raise BaselineError("Requirements y lock no coinciden")
        if args.config_only:
            if args.action != "check":
                raise BaselineError("--config-only requiere check")
            print("Configuracion fijada: OK (sin comprobar checkout/build)")
            return 0
        verify_source(root, lock)
        evidence = evidence_directory(root, args.evidence)
        report.update(project_commit=git(root, "rev-parse", "HEAD").strip(),
                      upstream_commit=lock["baseline"]["commit"],
                      lock_sha256=digest(root / "upstreams.lock.json"),
                      container=lock["build"]["container"], platform=platform.platform(),
                      omissions=["Sin paquetes stock V15/V16", "Sin hardware ni escucha humana",
                                 "Sin voz opcional fm1-reader; pruebas WASM en Node"])
        if args.action == "check":
            report["result"] = "pass"
        elif args.inside:
            if sys.platform != "linux" or platform.machine() not in ("x86_64", "AMD64"):
                raise BaselineError("El build requiere Linux amd64")
            if platform.python_version() != lock["build"]["container"]["python"]:
                raise BaselineError("Version Python distinta de la imagen fijada")
            if args.action == "prepare":
                prepare(root, lock, evidence)
            else:
                build(root, lock, evidence, report)
            report["result"] = "pass"
        else:
            image = lock["build"]["container"]["image"]
            run_command(["docker", "pull", "--platform", "linux/amd64", image],
                        root, evidence / "docker-pull.log")
            relative = evidence.relative_to(root).as_posix()
            phases = ["prepare", "all"] if args.action == "all" else ["prepare"]
            for phase in phases:
                command = ["docker", "run", "--rm", "--platform", "linux/amd64",
                           "--network", "none" if phase == "all" else "bridge",
                           "-v", str(root) + ":/work", "-w", "/work",
                           "-e", "PYTHONDONTWRITEBYTECODE=1", image, "python3",
                           "tools/baseline.py", phase, "--inside", "--evidence", relative]
                run_command(command, root, evidence / ("container-" + phase + ".log"))
            report = json.loads((evidence / "summary.json").read_text(encoding="utf-8"))
        return 0
    except (BaselineError, OSError, ValueError, tarfile.TarError, zipfile.BadZipFile) as exc:
        report["error"] = str(exc)
        print("ERROR: " + str(exc), file=sys.stderr)
        return 1
    finally:
        if evidence:
            path = save_report(evidence, report, args.inside)
            print(json.dumps({"result": report["result"], "summary": str(path)}))


if __name__ == "__main__":
    raise SystemExit(main())
