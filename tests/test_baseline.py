"""Pruebas del orquestador: validación y rechazo seguro, sin red ni Docker."""
import copy
import importlib.util
import io
import json
import os
from pathlib import Path
import sys
import tarfile
import tempfile
import unittest
import zipfile

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "baseline.py"


class BaselineTests(unittest.TestCase):
    def setUp(self):
        if not SCRIPT.is_file():
            self.fail("F1: el orquestador de baseline todavía no está implementado")
        spec = importlib.util.spec_from_file_location("baseline_under_test", SCRIPT)
        self.b = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(self.b)
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)

    def lock(self):
        return json.loads((ROOT / "upstreams.lock.json").read_text(encoding="utf-8"))

    def archive(self, entries):
        path = self.root / "toolchain.tar.xz"
        with tarfile.open(path, "w:xz") as tf:
            for name, kind, value in entries:
                member = tarfile.TarInfo(name)
                if kind == "file":
                    data = value.encode()
                    member.size = len(data)
                    tf.addfile(member, io.BytesIO(data))
                elif kind == "symlink":
                    member.type = tarfile.SYMTYPE
                    member.linkname = value
                    tf.addfile(member)
                elif kind == "hardlink":
                    member.type = tarfile.LNKTYPE
                    member.linkname = value
                    tf.addfile(member)
                else:
                    member.type = tarfile.FIFOTYPE
                    tf.addfile(member)
        return path

    def test_current_lock_has_immutable_image_and_dependency_hash(self):
        self.b.validate_lock(self.lock())

    def test_image_tag_cannot_replace_digest(self):
        lock = self.lock()
        lock["build"]["container"]["image"] = "emscripten/emsdk:latest"
        with self.assertRaises(self.b.BaselineError):
            self.b.validate_lock(lock)

    def test_source_path_cannot_escape_project(self):
        lock = self.lock()
        lock["baseline"]["target_path"] = "../outside"
        with self.assertRaises(self.b.BaselineError):
            self.b.validate_lock(lock)

    def test_unpinned_commit_is_rejected(self):
        lock = self.lock()
        lock["build"]["sdk"]["commit"] = "main"
        with self.assertRaises(self.b.BaselineError):
            self.b.validate_lock(lock)

    def test_corrupt_dependency_hash_is_rejected(self):
        lock = self.lock()
        lock["build"]["pillow"]["sha256"] = "not-a-hash"
        with self.assertRaises(self.b.BaselineError):
            self.b.validate_lock(lock)

    def test_gitlink_must_be_submodule_at_expected_path(self):
        sha = "a" * 40
        text = "160000 commit " + sha + "\tthird_party/nachtfahrt\n"
        self.assertEqual(self.b.gitlink_sha(text, "third_party/nachtfahrt"), sha)
        with self.assertRaises(self.b.BaselineError):
            self.b.gitlink_sha(text.replace("160000 commit", "100644 blob"), "third_party/nachtfahrt")

    def test_dirty_source_is_rejected(self):
        with self.assertRaises(self.b.BaselineError):
            self.b.assert_clean(" M firmware/src/dsp/amb.c\n")
        self.b.assert_clean("")

    def test_missing_artifact_hash_cannot_drop_required_verification(self):
        lock = self.lock()
        lock["build"]["expected_artifacts"].pop("build/emu/amb.wasm")
        with self.assertRaises(self.b.BaselineError):
            self.b.validate_lock(lock)

    def test_native_dependency_cannot_be_omitted(self):
        lock = self.lock()
        lock["build"].pop("native")
        with self.assertRaises(self.b.BaselineError):
            self.b.validate_lock(lock)

    def test_plain_native_payload_with_root_directory_is_supported(self):
        archive = self.root / "native.tar"
        with tarfile.open(archive, "w") as tf:
            root = tarfile.TarInfo(".")
            root.type = tarfile.DIRTYPE
            tf.addfile(root)
            member = tarfile.TarInfo("./usr/lib/data")
            member.size = 4
            tf.addfile(member, io.BytesIO(b"safe"))
        with archive.open("rb") as payload:
            self.b.extract_toolchain(payload, self.root / "native")
        self.assertEqual((self.root / "native/usr/lib/data").read_bytes(), b"safe")

    def test_host_report_does_not_overwrite_container_report(self):
        inside = self.root / "summary.json"
        inside.write_text('{"result":"pass"}', encoding="utf-8")
        path = self.b.save_report(self.root, {"result": "failed"}, inside=False)
        self.assertNotEqual(path, inside)
        self.assertEqual(json.loads(inside.read_text())["result"], "pass")
        self.assertEqual(json.loads(path.read_text())["result"], "failed")

    def cli_fixture(self):
        (self.root / "tools").mkdir()
        (self.root / "requirements").mkdir()
        (self.root / "upstreams.lock.json").write_text(json.dumps(self.lock()), encoding="utf-8")
        (self.root / "requirements/baseline.txt").write_text(
            (ROOT / "requirements/baseline.txt").read_text(), encoding="utf-8")
        self.b.__file__ = str(self.root / "tools/baseline.py")
        self.b.verify_source = lambda *args: self.root / "third_party/nachtfahrt"
        self.b.git = lambda *args: "a" * 40

    def test_rejected_evidence_destination_is_not_overwritten(self):
        self.cli_fixture()
        (self.root / "docs").mkdir()
        report = self.root / "docs/invocation.json"
        report.write_text("preserve", encoding="utf-8")
        self.assertEqual(self.b.main(["check", "--evidence", "docs"]), 1)
        self.assertEqual(report.read_text(), "preserve")

    @unittest.skipIf(os.name == "nt", "symlink de directorio se comprueba en CI Linux")
    def test_evidence_symlink_cannot_redirect_reports(self):
        self.cli_fixture()
        (self.root / ".baseline").mkdir()
        outside = self.root / "outside"
        outside.mkdir()
        (self.root / ".baseline/evidence").symlink_to(outside, target_is_directory=True)
        self.assertEqual(self.b.main(["check"]), 1)
        self.assertEqual(list(outside.iterdir()), [])

    def test_failed_evidence_directory_creation_does_not_mask_error(self):
        self.cli_fixture()
        (self.root / ".baseline").mkdir()
        (self.root / ".baseline/evidence").write_text("preserve")
        self.assertEqual(self.b.main(["check"]), 1)
        self.assertEqual((self.root / ".baseline/evidence").read_text(), "preserve")

    def test_wheel_traversal_rejected_before_writing(self):
        archive = self.root / "dependency.whl"
        with zipfile.ZipFile(archive, "w") as zf:
            zf.writestr("PIL/good.py", "ok")
            zf.writestr("../outside", "bad")
        dest = self.root / "python"
        with self.assertRaises(self.b.BaselineError):
            self.b.extract_wheel(archive, dest)
        self.assertFalse((dest / "PIL/good.py").exists())

    def test_mutated_wheel_cache_is_rejected(self):
        archive = self.root / "dependency.whl"
        with zipfile.ZipFile(archive, "w") as zf:
            zf.writestr("PIL/core.py", "original")
        dest = self.root / "python"
        self.b.extract_wheel(archive, dest)
        (dest / "PIL/core.py").write_text("modified")
        with self.assertRaises(self.b.BaselineError):
            self.b.extract_wheel(archive, dest)

    def test_checksum_mismatch_preserves_existing_file(self):
        path = self.root / "download"
        path.write_bytes(b"corrupt")
        with self.assertRaises(self.b.BaselineError):
            self.b.verify_digest(path, "0" * 64)
        self.assertEqual(path.read_bytes(), b"corrupt")

    def test_archive_parent_traversal_rejected_before_extract(self):
        archive = self.archive([("good", "file", "ok"), ("../escape", "file", "bad")])
        dest = self.root / "unpacked"
        with self.assertRaises(self.b.BaselineError):
            self.b.extract_toolchain(archive, dest)
        self.assertFalse((self.root / "escape").exists())
        self.assertFalse((dest / "good").exists())

    def test_archive_absolute_or_windows_path_is_rejected(self):
        for name in ["/absolute", "C:/outside", "C:\\outside"]:
            with self.subTest(name=name):
                archive = self.archive([(name, "file", "bad")])
                with self.assertRaises(self.b.BaselineError):
                    self.b.extract_toolchain(archive, self.root / "unpacked")

    def test_archive_external_links_and_devices_rejected(self):
        for kind, target in [("symlink", "../../escape"), ("hardlink", "../escape"), ("fifo", "")]:
            with self.subTest(kind=kind):
                archive = self.archive([("dir/link", kind, target)])
                with self.assertRaises(self.b.BaselineError):
                    self.b.extract_toolchain(archive, self.root / "unpacked")

    def test_cached_extracted_file_mutation_is_rejected_without_overwrite(self):
        archive = self.archive([("bin/compiler", "file", "original")])
        dest = self.root / "unpacked"
        self.b.extract_toolchain(archive, dest)
        self.b.extract_toolchain(archive, dest)
        (dest / "bin/compiler").write_text("modified", encoding="utf-8")
        with self.assertRaises(self.b.BaselineError):
            self.b.extract_toolchain(archive, dest)
        self.assertEqual((dest / "bin/compiler").read_text(), "modified")

    @unittest.skipIf(os.name == "nt", "symlinks sin privilegios se comprueban en CI Linux")
    def test_internal_relative_symlink_is_supported(self):
        archive = self.archive([("common/compiler", "file", "safe"),
                                ("pi32v2/bin/clang", "symlink", "../../common/compiler")])
        dest = self.root / "unpacked"
        self.b.extract_toolchain(archive, dest)
        self.assertEqual((dest / "pi32v2/bin/clang").read_text(), "safe")
        self.b.extract_toolchain(archive, dest)

    def test_failed_command_is_logged_and_not_accepted(self):
        log = self.root / "failure.log"
        with self.assertRaises(self.b.BaselineError):
            self.b.run_command([sys.executable, "-c", "print('evidence'); raise SystemExit(7)"],
                               self.root, log)
        self.assertIn("evidence", log.read_text(encoding="utf-8"))
        self.assertIn("exit_code=7", log.read_text(encoding="utf-8"))

    def test_workspace_cannot_be_the_source_or_outside_project(self):
        for name in ["../outside", "third_party/nachtfahrt", "/tmp/other"]:
            with self.subTest(name=name):
                with self.assertRaises(self.b.BaselineError):
                    self.b.workspace(self.root, name)


if __name__ == "__main__":
    unittest.main()
