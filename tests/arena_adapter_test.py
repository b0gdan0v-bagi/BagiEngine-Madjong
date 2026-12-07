#!/usr/bin/env python3
"""Tests of tools/arena_project/, the mahjong arena's side of the engine's arena runner: its adapter, task files and seed list.

    python3 tests/arena_adapter_test.py

The engine is taken from BAGI_ENGINE_DIR, else engine/. No build: a whole run plays tests/arena_fake_program.py in a temporary
checkout, and BAGI_ARENA_HOME is a temporary folder, so no run and no seed register of this PC is touched. Registered as the
ctest entry MahjongArenaAdapter.
"""

import copy
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

if sys.version_info < (3, 10):
    print("skipped: the engine's arena runner needs Python 3.10")
    sys.exit(77)

REPOSITORY = Path(__file__).resolve().parents[1]
ENGINE = Path(os.environ.get("BAGI_ENGINE_DIR") or REPOSITORY / "engine")
sys.path.insert(0, str(ENGINE / "tools" / "arena"))

import arena_api  # noqa: E402
import arena_project  # noqa: E402
import arena_run  # noqa: E402
import arena_tasks  # noqa: E402

PROJECT = Path("tools") / "arena_project"
GOLDEN = REPOSITORY / "tests" / "golden" / "arena_paired.json"  # BagiMahjongArena's own bytes
FAKE_PROGRAM = REPOSITORY / "tests" / "arena_fake_program.py"
NOT_BUILT = "the program is not built"
NET_ENTRY = "mahjong-bot-net-night-run"


def golden_call(**changes) -> arena_api.Call:
    """The call that the golden report answers, with `changes` over it."""
    call = {"participants": ("normal", "normal:skipClaimPercent=20", "random"), "first": 4000, "seeds": 4, "others": "normal",
            "threads": 1, "fields": {"rules": "classic"}, "root": REPOSITORY}
    call.update(changes)
    return arena_api.Call(**call)


class ArenaTestCase(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        self.temp = Path(folder.name)
        for patch in (mock.patch.dict(os.environ, {arena_project.HOME_ENV: str(self.temp / "home")}),
                      mock.patch.object(sys, "path", list(sys.path)),
                      mock.patch.object(sys, "dont_write_bytecode", True)):
            patch.start()
            self.addCleanup(patch.stop)

    def adapter(self) -> arena_api.Arena:
        return arena_project.load_adapter(REPOSITORY / PROJECT / "adapter.py")

    def checkout(self) -> Path:
        """This checkout's arena in a temporary folder, with the fake program for the built one."""
        root = self.temp / "game"
        shutil.copytree(REPOSITORY / PROJECT, root / PROJECT, ignore=shutil.ignore_patterns("__pycache__"))
        rules = root / arena_project.RULES_FILE
        rules.parent.mkdir(parents=True)
        shutil.copyfile(REPOSITORY / arena_project.RULES_FILE, rules)
        with (root / PROJECT / "adapter.py").open("a", encoding="utf-8", newline="\n") as adapter:
            adapter.write("\n\nArena.program = lambda self: Path('fake/arena.py')\n")
        (root / "fake").mkdir()
        shutil.copyfile(FAKE_PROGRAM, root / "fake" / "arena.py")
        (root / "house").mkdir()
        for name in ("rules.xml", "eight.xml"):
            (root / "house" / name).write_text("<fake/>\n", encoding="utf-8")
        return root


class ReadTest(ArenaTestCase):
    def test_the_arenas_own_report_gives_the_cells(self):
        cells = self.adapter().read(golden_call(), GOLDEN.read_text(encoding="utf-8"))
        self.assertIsNone(cells[0].paired)
        self.assertEqual(cells[1].own["points"], arena_api.Cell(-22.5, 34.358284, 4))
        self.assertEqual(cells[1].own["wins"], arena_api.Cell(18.75, 12.25, 4))
        self.assertEqual(cells[1].paired["wins"], arena_api.Cell(-6.25, 12.25, 4))
        self.assertEqual(cells[2].paired["points"], arena_api.Cell(-49.375, 22.665259, 4))

    def test_a_report_that_does_not_answer_the_call_is_refused_by_its_field(self):
        adapter, golden = self.adapter(), json.loads(GOLDEN.read_text(encoding="utf-8"))

        def altered(change):
            document = copy.deepcopy(golden)
            change(document)
            return json.dumps(document)

        same = altered(lambda document: None)
        cases = [("format", golden_call(), altered(lambda document: document.update(format="bagi-arena-logs"))),
                 ("version", golden_call(), altered(lambda document: document.update(version=2))),
                 ("first", golden_call(first=4001), same),
                 ("seeds", golden_call(seeds=5), same),
                 ("others", golden_call(others="easy"), same),
                 ("focus has 3", golden_call(participants=("normal", "random")), same),
                 (r"focus\[1\]\.name", golden_call(participants=("normal", "random", "easy")), same),
                 ("rules", golden_call(fields={"rules": "hong-kong"}), same),
                 ("rules", golden_call(), altered(lambda document: document.update(rules={"name": "hong-kong", "hash": "1"}))),
                 (r"rules\.name", golden_call(fields={"rules": "hong-kong"}),
                  altered(lambda document: document.update(rules={"name": "no-calling", "hash": "1"}))),
                 (r"focus\[2\]\.paired\.winPercent", golden_call(), altered(lambda document: document["focus"][2]["paired"].pop("winPercent"))),
                 ("not JSON", golden_call(), "points per hand")]
        for field, call, output in cases:
            with self.subTest(field), self.assertRaisesRegex(arena_api.ArenaError, field):
                adapter.read(call, output)

    def test_a_preset_file_may_hold_the_classic_or_rules_of_its_own_name(self):
        adapter, call = self.adapter(), golden_call(fields={"rules": "my/house.xml"})
        document = json.loads(GOLDEN.read_text(encoding="utf-8"))
        self.assertEqual(len(adapter.read(call, json.dumps(document))), 3)
        document["rules"] = {"name": "house", "hash": "1"}
        self.assertEqual(len(adapter.read(call, json.dumps(document))), 3)


class CallTest(ArenaTestCase):
    def test_a_portion_is_the_arenas_command_line(self):
        call = arena_api.Call(("7", "8:planMemory=1"), 5000, 250, "normal", 6, {"rules": "hong-kong"}, REPOSITORY)
        self.assertEqual(self.adapter().command(call),
                         ["--focus=7,8:planMemory=1", "--others=normal", "--first=5000", "--seeds=250", "--jobs=6", "--rules=hong-kong", "--json"])

    def test_a_run_copies_every_file_a_task_names_by_path(self):
        task = {"rules": "house/rules.xml",
                "players": ["8", "8@profiles/a@b.xml", "net:nets/one.net", "netsearch:net:net:2:3:30:nets/one.net",
                            "netsearch:normal:net:2:3:30:C:/nets/at@two.net"],
                "ranges": [{"others": "normal@profiles/calm.xml"}, {"others": "net:nets/one.net"},
                           {"others": "netsearch:net:net:2:3:30:nets/three.net"}]}
        self.assertEqual([path.as_posix() for path in self.adapter().files(task)],
                         ["house/rules.xml", "profiles/a@b.xml", "nets/one.net", "C:/nets/at@two.net", "profiles/calm.xml", "nets/three.net"])
        no_file = ["7", "8:planMemory=1", "netsearch:net:net:2:3:30", "netsearch:net:net:2:3:30:", "netsearch:net@two.net"]
        self.assertEqual(self.adapter().files({"rules": "classic", "players": no_file, "ranges": [{"others": "random"}]}), [])


class RunTest(ArenaTestCase):
    def test_a_comparison_runs_to_its_report_and_verdict(self):
        root = self.checkout()
        task = {"title": "Eight from a file against seven", "kind": "compare", "rules": "house/rules.xml", "portionCells": 2000,
                "players": ["7", "8@house/eight.xml"],
                "ranges": [{"name": "decision", "first": 123000000, "seeds": 3000, "judged": True, "others": "normal"},
                           {"name": "explored", "first": 4000, "seeds": 100, "others": "random"}],
                "verdict": {"player": "8@house/eight.xml", "metric": "points", "above": ["decision"]}}
        (root / PROJECT / "tasks" / "whole.json").write_text(json.dumps(task), encoding="utf-8")
        catalog = arena_tasks.open_catalog(arena_project.load_project(root))
        self.assertEqual(arena_tasks.problems(catalog, "whole"), [])

        folder = arena_run.create(catalog, "whole")
        arena_run.execute(folder)

        report = (folder / arena_run.REPORT_FILE).read_text(encoding="utf-8")
        self.assertIn("decision: 3000 of 3000 seeds", report)
        self.assertIn("explored: 100 of 100 seeds", report)
        self.assertIn("**passed**", report)
        self.assertEqual(len((folder / arena_run.JOURNAL_FILE).read_bytes().splitlines()), 4)


class CheckoutTest(ArenaTestCase):
    def test_the_schema_file_is_what_the_adapter_says(self):
        done = subprocess.run([sys.executable, str(ENGINE / "tools" / "arena" / "arena.py"), "--root", str(REPOSITORY), "schema", "--check"],
                              capture_output=True, text=True, encoding="utf-8", errors="replace", env={**os.environ, "PYTHONDONTWRITEBYTECODE": "1"})
        self.assertEqual(done.returncode, 0, done.stdout + done.stderr)

    def test_every_shipped_task_loads_and_its_seeds_are_free(self):
        catalog = arena_tasks.open_catalog(arena_project.load_project(REPOSITORY))
        names = arena_tasks.task_names(catalog.project)
        self.assertTrue(names)
        for name, checked in arena_tasks.check_tasks(catalog, names).items():
            with self.subTest(name):
                self.assertEqual([problem for problem in checked.problems if not problem.startswith(NOT_BUILT)], [])

    def test_every_file_a_shipped_task_names_is_in_the_repository(self):
        adapter = self.adapter()
        for held in sorted((REPOSITORY / PROJECT / "tasks").glob("*.json")):
            for named in adapter.files(json.loads(held.read_text(encoding="utf-8"))):
                with self.subTest(task=held.stem, file=named.as_posix()):
                    self.assertTrue((REPOSITORY / named).is_file())

    def test_the_seed_list_reads_and_keeps_the_networks_judged_ranges(self):
        played = arena_tasks.register_of(arena_project.load_project(REPOSITORY)).played_by_game()
        kept = [(held.first, held.seeds) for held in played if held.judged and NET_ENTRY in held.what]
        self.assertEqual(kept, [(900000000, 100000), (910000000, 100000), (920000000, 50000), (930000000, 50000)])


if __name__ == "__main__":
    unittest.main()
