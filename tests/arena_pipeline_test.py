#!/usr/bin/env python3
"""Tests of the pipeline `arena` of pipelines.toml against the mahjong arena it starts: the task files, the rules block and the adapter.

    python3 tests/arena_pipeline_test.py

The engine is taken from BAGI_ENGINE_DIR, else engine/. No build and no run is started: a run of the pipeline is a real one and
claims judged seeds for good. BAGI_ARENA_HOME is a temporary folder. Registered as the ctest entry MahjongArenaPipeline.
"""

import json
import os
import shlex
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

if sys.version_info < (3, 11):
    print("skipped: reading pipelines.toml needs Python 3.11")
    sys.exit(77)

import tomllib  # noqa: E402

REPOSITORY = Path(__file__).resolve().parents[1]
ENGINE = Path(os.environ.get("BAGI_ENGINE_DIR") or REPOSITORY / "engine")
sys.dont_write_bytecode = True
sys.path.insert(0, str(ENGINE / "tools" / "arena"))

import arena_project  # noqa: E402
import arena_tasks  # noqa: E402

# The words of the rules block's run tool as a step of the pipeline writes them: the job runs at the root of its checkout.
PLACEHOLDERS = {"{python}": "${python}", "{engine}": "engine", "{root}": "."}
OWNER_CPU = 50  # percent: the most a run from the page may take of the PC somebody works on


def filled(word: str, values: dict) -> str:
    for placeholder, value in values.items():
        word = word.replace(placeholder, value)
    return word


class ArenaPipelineTest(unittest.TestCase):
    def setUp(self):
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        for patch in (mock.patch.dict(os.environ, {arena_project.HOME_ENV: folder.name, "PYTHONDONTWRITEBYTECODE": "1"}),
                      mock.patch.object(sys, "path", list(sys.path))):
            patch.start()
            self.addCleanup(patch.stop)
        self.pipeline = tomllib.loads((REPOSITORY / "pipelines.toml").read_text(encoding="utf-8"))["pipelines"]["arena"]
        self.param = self.pipeline["params"]["task"]
        self.job = self.pipeline["jobs"]["play"]
        self.project = arena_project.load_project(REPOSITORY)

    def test_options_are_the_tasks_of_the_project(self):
        self.assertEqual(sorted(self.param["options"]), arena_tasks.task_names(self.project))

    def test_the_long_run_offers_the_arena_entries_of_this_game(self):
        long_run = self.job["long-run"]
        self.assertEqual(long_run["todo"], {"area": "mahjong", "tag": "arena"})
        self.assertEqual(long_run["task"], "${params.task}")  # the CI refuses a todo key on any other spelling of the parameter
        self.assertEqual(sorted(self.param["options"]), arena_tasks.task_names(self.project))  # the folder's tasks stay offered

    def test_the_default_task_reserves_no_seeds(self):
        self.assertIn(self.param["default"], self.param["options"])
        task = arena_tasks.load_task(arena_tasks.open_catalog(self.project), self.param["default"])
        self.assertEqual([held.name for held in task.ranges if held.judged], [])

    def test_the_long_run_is_the_run_tool_of_the_rules_block(self):
        long_run = self.job["long-run"]
        self.assertEqual(long_run["task"], "${params.task}")
        self.assertEqual(shlex.split(long_run["tool"]), [filled(word, PLACEHOLDERS) for word in self.project.run_tool])

    def test_the_tool_lists_the_tasks_by_contract_1(self):
        tool = [filled(word, {"${python}": sys.executable}) for word in shlex.split(self.job["long-run"]["tool"])]
        answer = subprocess.run([*tool, "list", "--json"], cwd=REPOSITORY, stdin=subprocess.DEVNULL, capture_output=True,
                                encoding="utf-8", timeout=30, check=False)
        self.assertEqual(answer.returncode, 0, answer.stderr)
        listed = json.loads(answer.stdout)
        self.assertEqual(listed["contract"], 1)
        self.assertEqual([task["name"] for task in listed["tasks"]], arena_tasks.task_names(self.project))

    def test_the_steps_build_the_program_the_adapter_plays_on_windows(self):
        adapter = arena_project.load_adapter(self.project.adapter)
        program = Path(sys.modules[type(adapter).__module__].PROGRAMS["win32"])
        preset = program.parts[1]  # a preset builds into build/<preset>/
        steps = [shlex.split(step) for step in self.job["steps"]]
        configure = ["cmake", "--preset", preset]
        build = ["cmake", "--build", "--preset", preset, "--target", program.stem]
        self.assertIn(configure, steps)
        self.assertIn(build, steps)
        self.assertLess(steps.index(configure), steps.index(build))

    def test_a_run_leaves_the_owner_the_pc(self):
        self.assertEqual(self.pipeline["priority"], "low")
        self.assertLessEqual(self.pipeline["cpu"], OWNER_CPU)
        self.assertLessEqual(self.job.get("cpu", self.pipeline["cpu"]), self.pipeline["cpu"])


if __name__ == "__main__":
    unittest.main()
