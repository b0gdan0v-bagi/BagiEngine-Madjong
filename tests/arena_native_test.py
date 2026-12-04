#!/usr/bin/env python3
"""Tests of tools/arena_native/prepare.py: the reading of its command line, what reaches the generator, and the check against fake arenas
(scripts that write a report and the `formulas:` line); no build.

    python3 tests/arena_native_test.py

Registered as the ctest entry MahjongArenaNative.
"""

import sys

if sys.version_info < (3, 8):
    sys.exit(77)

import contextlib
import io
import json
import os
import shutil
import tempfile
import unittest
from pathlib import Path

REPOSITORY = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPOSITORY / "tools" / "arena_native"))

import prepare  # noqa: E402

REPORT = b'{"players":[{"name":"7","points":1.5}]}\n'

# argv: the behaviour, the file every call is recorded in, then the arena's options
FAKE_ARENA = r"""
import json, os, sys
behaviour, record, options = sys.argv[1], sys.argv[2], sys.argv[3:]
with open(record, "a", encoding="utf-8") as file:
    file.write(json.dumps({"behaviour": behaviour, "options": options, "folder": os.getcwd()}) + "\n")
report = %r
lines = [] if behaviour.startswith("plain") else ["formulas: compiled, 12 bound, 0 missed"]
code = 0
if behaviour == "differs":
    report = report.replace(b"1.5", b"1.6")
elif behaviour == "missed":
    lines = ["formulas: compiled, 12 bound, 3 missed"]
elif behaviour == "none-bound":
    lines = ["formulas: compiled, 0 bound, 0 missed"]
elif behaviour == "no-line":
    lines = []
elif behaviour == "interpreted":
    lines = ["formulas: interpreted (--interpreted)"]
elif behaviour.endswith("empty"):
    report = b""
elif behaviour.endswith("fails"):
    lines.insert(0, "error: the fake arena fails")
    code = 2
sys.stdout.buffer.write(report)
for line in lines:
    print(line, file=sys.stderr)
sys.exit(code)
""" % REPORT


class CommandLineTest(unittest.TestCase):
    def test_the_options_of_the_run_are_split_into_checked_and_left_out(self) -> None:
        run = ["--rules=hong-kong", "--focus=7,8", "--others=normal", "--first=100000", "--seeds=20000", "--json", "--time", "--trace=t.json",
               "--preset=my-preset", "--check-seeds=50", "--jobs=3"]
        request = prepare.parse_command_line(run, platform="win32", threads=24)
        self.assertEqual(request.checked, ["--rules=hong-kong", "--focus=7,8", "--others=normal"])
        self.assertEqual((request.preset, request.check_seeds, request.jobs), ("my-preset", 50, 3))
        self.assertEqual(prepare.check_options(request), request.checked + ["--first=4000", "--seeds=50", "--jobs=3", "--json"])

    def test_the_defaults_follow_the_system_and_half_of_its_threads(self) -> None:
        self.assertEqual(prepare.parse_command_line([], platform="win32", threads=24).preset, "windows-clang-release")
        mac = prepare.parse_command_line([], platform="darwin", threads=1)
        self.assertEqual((mac.preset, mac.check_seeds, mac.jobs), ("macos-release", 2000, 1))
        self.assertEqual(prepare.parse_command_line([], platform="win32", threads=24).jobs, 12)
        self.assertEqual(prepare.parse_command_line(["--jobs=0"], platform="win32", threads=24).jobs, 24)
        with self.assertRaises(prepare.BadCommandLine):
            prepare.parse_command_line([], platform="linux", threads=8)
        self.assertEqual(prepare.parse_command_line(["--preset=mine"], platform="linux", threads=8).preset, "mine")

    def test_a_text_mode_is_checked_without_json(self) -> None:
        for mode in (["--table-stats"], ["--plan-study", "--classes-at=6"], ["--plan-failures"]):
            request = prepare.parse_command_line(mode + ["--json"], platform="win32", threads=8)
            self.assertEqual(prepare.check_options(request), mode + ["--first=4000", "--seeds=2000", "--jobs=4"])

    def test_refused_command_lines(self) -> None:
        refused = [["--logs=x"], ["--check"], ["--differences=3"], ["--verbose"], ["--seed=3"], ["normal"], ["--help=1"], ["--rules"],
                   ["--table-stats=1"], ["--json=1"], ["--focus=7", "--focus=8"], ["--jobs=2", "--jobs=2"], ["--seeds=1", "--seeds=2"],
                   ["--check-seeds=0"], ["--check-seeds=many"], ["--jobs=-1"], ["--jobs=257"], ["--preset="]]
        for argv in refused:
            with self.subTest(argv=argv), self.assertRaises(prepare.BadCommandLine):
                prepare.parse_command_line(argv, platform="win32", threads=8)


class GeneratorInputsTest(unittest.TestCase):
    def setUp(self) -> None:
        self.folder = os.path.abspath(os.sep + "caller")
        self.root = self.folder.replace(os.sep, "/")

    def inputs(self, *argv: str):
        return prepare.generator_inputs(prepare.parse_command_line(argv, platform="win32", threads=8).values, self.folder)

    def test_only_the_preset_files_of_the_run_are_named(self) -> None:
        self.assertEqual(self.inputs("--rules=hong-kong", "--focus=7,8", "--others=normal"), ([], []))
        self.assertEqual(self.inputs("--rules=a.xml")[0], [self.root + "/a.xml"])
        self.assertEqual(self.inputs("--matrix=classic,sub/b.xml,c.xml,sub/b.xml")[0], [self.root + "/sub/b.xml", self.root + "/c.xml"])
        self.assertEqual(self.inputs("--rules=a.xml", "--compare-rules=%s/other/d.xml" % self.root)[0], [self.root + "/a.xml", self.root + "/other/d.xml"])

    def test_the_players_of_a_profile_file_are_named(self) -> None:
        rules, players = self.inputs("--focus=normal,7@bots/a.xml,8:planWorthMin=0,searchWorlds=2,net:n@t/w.bin,easy@%s/b@c.xml" % self.root,
                                     "--others=normal@bots/a,b.xml")
        self.assertEqual(rules, [])
        self.assertEqual(players, ["7@" + self.root + "/bots/a.xml", "easy@" + self.root + "/b@c.xml", "normal@" + self.root + "/bots/a,b.xml"])
        self.assertEqual(self.inputs("--others=net:n@w.bin"), ([], []))

    def test_a_path_that_would_split_a_cmake_list_is_refused(self) -> None:
        for argv in (("--rules=a;b.xml",), ("--others=normal@a;b.xml",)):
            with self.subTest(argv=argv), self.assertRaises(prepare.BadCommandLine):
                self.inputs(*argv)

    def test_both_lists_reach_every_configure(self) -> None:
        request = prepare.parse_command_line(["--jobs=5"], platform="win32", threads=8)
        configure, build = prepare.build_commands(request, [], [])
        self.assertEqual(configure, ["cmake", "--preset", "windows-clang-release", "-DMAHJONG_ARENA_NATIVE_RULES=", "-DMAHJONG_ARENA_NATIVE_PLAYERS="])
        self.assertEqual(build, ["cmake", "--build", "--preset", "windows-clang-release", "--target", "BagiMahjongArena", "BagiMahjongArenaNative", "--parallel", "5"])
        configure = prepare.build_commands(request, ["/r/a.xml", "/r/b.xml"], ["7@/p/c.xml"])[0]
        self.assertEqual(configure[-2:], ["-DMAHJONG_ARENA_NATIVE_RULES=/r/a.xml;/r/b.xml", "-DMAHJONG_ARENA_NATIVE_PLAYERS=7@/p/c.xml"])


class CheckTest(unittest.TestCase):
    def setUp(self) -> None:
        self.temp = Path(tempfile.mkdtemp(prefix="arena_native_test_")).resolve()
        self.fake = self.temp / "fake_arena.py"
        self.fake.write_text(FAKE_ARENA, encoding="utf-8")
        self.record = self.temp / "calls.jsonl"
        self.builds = []
        self.previous = os.getcwd()
        os.chdir(self.temp)

    def tearDown(self) -> None:
        os.chdir(self.previous)
        shutil.rmtree(self.temp, ignore_errors=True)

    def run_tool(self, argv, interpreted: str = "plain", native: str = "native", build_problem: str = ""):
        def build(request, rules, players) -> None:
            self.builds.append((rules, players))
            if build_problem:
                raise prepare.Refused(build_problem)

        def programs(preset):
            return tuple([sys.executable, str(self.fake), behaviour, str(self.record)] for behaviour in (interpreted, native))

        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = prepare.main(["--preset=p"] + list(argv), build=build, programs=programs)
        return code, out.getvalue(), err.getvalue()

    def calls(self):
        return [json.loads(line) for line in self.record.read_text(encoding="utf-8").splitlines()] if self.record.exists() else []

    def test_equal_reports_make_the_program_ready(self) -> None:
        code, out, err = self.run_tool(["--rules=mine.xml", "--focus=7", "--first=100000", "--seeds=20000", "--jobs=2"])
        self.assertEqual((code, err), (0, ""))
        self.assertIn("ready: %s\n" % " ".join([sys.executable, str(self.fake), "native", str(self.record)]), out)
        self.assertIn("12 bound, 0 missed", out)
        self.assertRegex(out, r"build: \d+\.\d s\ncheck: \d+\.\d s\n")
        self.assertEqual(self.builds, [([(self.temp / "mine.xml").as_posix()], [])])
        # The fake's own arguments are its prefix: what follows is the arena's command line, the same for both, without the run's seeds
        expected = ["--rules=mine.xml", "--focus=7", "--first=4000", "--seeds=2000", "--jobs=2", "--json"]
        self.assertEqual([(call["behaviour"], call["options"]) for call in self.calls()], [("plain", expected), ("native", expected)])
        self.assertEqual({os.path.realpath(call["folder"]) for call in self.calls()}, {os.path.realpath(self.temp)})

    def test_every_failed_condition_refuses_the_run(self) -> None:
        cases = [("plain", "differs", "the reports differ in line 1"), ("plain", "missed", "3 formulas had no function"),
                 ("plain", "none-bound", "bound no formula"), ("plain", "no-line", "wrote no \"formulas:\" line"),
                 ("plain", "interpreted", "ran in the interpreter"), ("plain-empty", "empty", "BagiMahjongArena wrote no report"),
                 ("plain", "empty", "BagiMahjongArenaNative wrote no report"), ("plain-fails", "native", "BagiMahjongArena exited with 2"),
                 ("plain", "fails", "BagiMahjongArenaNative exited with 2")]
        for interpreted, native, reason in cases:
            with self.subTest(native=native, interpreted=interpreted):
                code, out, err = self.run_tool([], interpreted, native)
                self.assertEqual(code, 1)
                self.assertIn("the run is refused", err)
                self.assertIn(reason, err)
                self.assertNotIn("ready:", out)

    def test_a_failed_build_plays_nothing(self) -> None:
        code, out, err = self.run_tool([], build_problem="the build failed")
        self.assertEqual(code, 1)
        self.assertIn("the run is refused: the build failed", err)
        self.assertEqual(self.calls(), [])
        self.assertNotIn("ready:", out)

    def test_a_refused_command_line_builds_nothing(self) -> None:
        for argv in (["--logs=x"], ["--rules=a;b.xml"]):
            with self.subTest(argv=argv):
                self.assertEqual(self.run_tool(argv)[0], 2)
        self.assertEqual(self.builds, [])


class ContractTest(unittest.TestCase):
    def test_the_lines_the_script_reads_are_the_ones_the_arena_writes(self) -> None:
        source = (REPOSITORY / "tools" / "arena" / "main.cpp").read_text(encoding="utf-8")
        compiled = "formulas: compiled, {} bound, {} missed"
        self.assertIn(compiled + "\\n", source)
        self.assertIsNotNone(prepare.FORMULAS_LINE.fullmatch(compiled.format(1, 0)))
        self.assertIn(prepare.INTERPRETED_LINE + "\\n", source)


if __name__ == "__main__":
    unittest.main()
