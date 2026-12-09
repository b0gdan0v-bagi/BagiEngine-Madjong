#!/usr/bin/env python3
"""Tests of tools/android_notices.py on a fake NDK tree and APK-like zips in temp folders, and of the release pipeline's APK job; no NDK, no build.

    python3 tests/android_notices_test.py

The pipeline case reads pipelines.toml and needs Python 3.11; under an older one it is skipped. Registered as the ctest entry
MahjongAndroidNotices.
"""

import contextlib
import io
import sys
import tempfile
import unittest
import zipfile
from pathlib import Path

REPOSITORY = Path(__file__).resolve().parents[1]
sys.dont_write_bytecode = True
sys.path.insert(0, str(REPOSITORY / "tools"))

import android_notices  # noqa: E402

try:
    import tomllib
except ModuleNotFoundError:  # Python < 3.11
    tomllib = None

ENGINE_TEXT = "THIRD-PARTY NOTICES\n\n* SDL 3\n    path: external/SDL\n\nLicence file: external/SDL/LICENSE.txt\n\nzlib text\n"
LLVM_TEXT = "LLVM text\nApache 2.0 with LLVM Exceptions\n"
BIONIC_TEXT = "bionic text\nBSD\n"
CPUFEATURES_NOTICE = "cpufeatures NOTICE\nApache 2.0\n"
CPUFEATURES_SOURCE = "/*\n * Copyright (C) 2010 The Android Open Source Project\n * BSD text\n */\n\n#include \"cpu-features.h\"\n/* not licence */\n"


def run(*argv: str) -> tuple[int, str]:
    err = io.StringIO()
    with contextlib.redirect_stderr(err):
        try:
            code = android_notices.main(list(argv))
        except SystemExit as stop:
            code = stop.code
    return code, err.getvalue()


class AndroidNoticesTest(unittest.TestCase):
    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.root = Path(folder.name)
        self.ndk = self.root / "ndk"
        self.host = self.ndk / "toolchains/llvm/prebuilt/darwin-x86_64"
        self.write(self.host / "NOTICE", LLVM_TEXT)
        self.write(self.host / "sysroot/NOTICE", BIONIC_TEXT)
        self.write(self.ndk / "sources/android/cpufeatures/NOTICE", CPUFEATURES_NOTICE)
        self.write(self.ndk / "sources/android/cpufeatures/cpu-features.c", CPUFEATURES_SOURCE)
        self.notices = self.root / "THIRD_PARTY_NOTICES.txt"
        self.write(self.notices, ENGINE_TEXT)

    @staticmethod
    def write(path: Path, text: str) -> None:
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(text.encode("utf-8"))

    def append(self, build_type: str = "Release") -> tuple[int, str]:
        return run("append", "--notices", str(self.notices), "--ndk", str(self.ndk), "--build-type", build_type)

    def text(self) -> str:
        return self.notices.read_bytes().decode("utf-8")

    def apk(self, entries: dict[str, str]) -> Path:
        path = self.root / "game.apk"
        with zipfile.ZipFile(path, "w") as archive:
            for name, text in entries.items():
                archive.writestr(name, text)
        return path

    def test_append_keeps_the_engines_text_and_adds_the_section_once(self) -> None:
        self.assertEqual(self.append()[0], 0)
        text = self.text()
        self.assertTrue(text.startswith(ENGINE_TEXT + "\n" + android_notices.MARKER + "\n"))
        self.assertEqual(text.count(android_notices.MARKER), 1)
        self.assertIn(LLVM_TEXT, text)
        self.assertIn(BIONIC_TEXT, text)

    def test_a_second_append_gives_the_same_bytes(self) -> None:
        self.append()
        first = self.notices.read_bytes()
        self.assertEqual(self.append()[0], 0)
        self.assertEqual(self.notices.read_bytes(), first)

    def test_an_older_section_is_replaced_not_doubled(self) -> None:
        self.append()
        self.write(self.host / "NOTICE", "LLVM text of a newer NDK\n")
        self.assertEqual(self.append()[0], 0)
        text = self.text()
        self.assertEqual(text.count(android_notices.MARKER), 1)
        self.assertIn("LLVM text of a newer NDK", text)
        self.assertNotIn(LLVM_TEXT, text)
        self.assertTrue(text.startswith(ENGINE_TEXT + "\n" + android_notices.MARKER))

    def test_the_engine_rewriting_the_file_gives_the_same_bytes_as_the_first_append(self) -> None:
        self.append()
        first = self.notices.read_bytes()
        self.write(self.notices, ENGINE_TEXT)
        self.append()
        self.assertEqual(self.notices.read_bytes(), first)

    def test_cpufeatures_only_in_a_debug_build(self) -> None:
        self.append("Release")
        self.assertNotIn("cpufeatures", self.text())
        self.assertEqual(self.append("Debug")[0], 0)
        text = self.text()
        self.assertIn(CPUFEATURES_NOTICE, text)
        self.assertIn("BSD text", text)
        self.assertNotIn("not licence", text)
        self.assertEqual(self.append("Release")[0], 0)
        self.assertNotIn("cpufeatures", self.text())

    def test_a_missing_text_fails_and_leaves_the_file_untouched(self) -> None:
        (self.host / "sysroot/NOTICE").unlink()
        code, err = self.append()
        self.assertEqual(code, 1)
        self.assertIn(str(self.host / "sysroot/NOTICE"), err)
        self.assertEqual(self.text(), ENGINE_TEXT)

    def test_a_missing_cpufeatures_text_fails_only_for_debug(self) -> None:
        (self.ndk / "sources/android/cpufeatures/NOTICE").unlink()
        self.assertEqual(self.append("Release")[0], 0)
        self.write(self.notices, ENGINE_TEXT)
        self.assertEqual(self.append("Debug")[0], 1)
        self.assertEqual(self.text(), ENGINE_TEXT)

    def test_two_host_folders_are_not_guessed(self) -> None:
        (self.ndk / "toolchains/llvm/prebuilt/linux-x86_64").mkdir()
        code, err = self.append()
        self.assertEqual(code, 1)
        self.assertIn("more than one host folder", err)
        self.assertEqual(self.text(), ENGINE_TEXT)

    def test_no_notices_file_fails(self) -> None:
        self.notices.unlink()
        self.assertEqual(self.append()[0], 1)

    def test_bad_usage_is_exit_2(self) -> None:
        self.assertEqual(run("append", "--ndk", str(self.ndk))[0], 2)
        self.assertEqual(run()[0], 2)

    def test_verify_passes_on_an_apk_with_the_section(self) -> None:
        self.append()
        apk = self.apk({android_notices.APK_ENTRY: self.text()})
        self.assertEqual(run("verify", "--apk", str(apk)), (0, ""))

    def test_verify_fails_without_the_section_the_entry_or_a_body(self) -> None:
        code, err = run("verify", "--apk", str(self.apk({android_notices.APK_ENTRY: ENGINE_TEXT})))
        self.assertEqual(code, 1)
        self.assertIn(android_notices.MARKER, err)
        code, err = run("verify", "--apk", str(self.apk({"assets/other.txt": "x"})))
        self.assertEqual(code, 1)
        self.assertIn(android_notices.APK_ENTRY, err)
        self.write(self.host / "NOTICE", "\n")
        self.append()
        code, err = run("verify", "--apk", str(self.apk({android_notices.APK_ENTRY: self.text()})))
        self.assertEqual(code, 1)
        self.assertIn(android_notices.LLVM_TITLE, err)
        self.assertNotIn(android_notices.BIONIC_TITLE, err)

    def test_verify_fails_when_a_required_text_is_missing(self) -> None:
        self.append()
        text = self.text().replace(android_notices.TITLE_PREFIX + android_notices.BIONIC_TITLE, "Licence text: renamed")
        code, err = run("verify", "--apk", str(self.apk({android_notices.APK_ENTRY: text})))
        self.assertEqual(code, 1)
        self.assertIn(android_notices.BIONIC_TITLE, err)

    def test_verify_on_a_file_that_is_not_a_zip_fails(self) -> None:
        path = self.root / "bad.apk"
        path.write_bytes(b"not a zip")
        self.assertEqual(run("verify", "--apk", str(path))[0], 1)

    @unittest.skipIf(tomllib is None, "reading pipelines.toml needs Python 3.11")
    def test_the_release_pipeline_verifies_the_apk_it_publishes_as_its_artifact(self) -> None:
        release = tomllib.loads((REPOSITORY / "pipelines.toml").read_text(encoding="utf-8"))["pipelines"]["release"]
        job = release["jobs"]["apk"]
        steps = job["steps"]
        build = next(index for index, step in enumerate(steps) if "apk_target.py" in step)
        check = next(index for index, step in enumerate(steps) if "android_notices.py verify" in step)
        self.assertGreater(check, build)
        self.assertIn(f"--apk {job['artifacts']['apk']}", steps[check])


if __name__ == "__main__":
    if tomllib is None:
        print("note: the pipeline case is skipped, it needs Python 3.11")
    unittest.main()
