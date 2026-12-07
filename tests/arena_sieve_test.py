#!/usr/bin/env python3
"""Tests of the kind `sieve` of the mahjong arena (tools/arena_project/sieve.py) and of its task `weights-sieve`.

    python3 tests/arena_sieve_test.py

Whole runs of the engine's runner in a temporary checkout, the arena answering in process: a set is valued by its distance to a best
one (`value_of`). The engine, the temporary BAGI_ARENA_HOME and the checkout are those of arena_adapter_test.py. No build, no seed
register of this PC. Registered as the ctest entry MahjongArenaSieve.

tests/golden/arena_lab/ holds, for each of `SCENARIOS`, the calls and the report's stages, tables and verdict of the script the kind
replaced (tools/mahjong_sieve.py at commit f16f33bf, never in main), run over the same `value_of`: the kind has to ask and say the
same. Nothing here writes it; only a deliberate change of the method replaces it.
"""

import hashlib
import json
import math
import random
import re
import subprocess
import sys
import unittest
from pathlib import Path
from unittest import mock

import arena_adapter_test as adapter_test  # first: it skips an old Python and puts the engine's runner on the path

import arena_api
import arena_host
import arena_project
import arena_run
import arena_tasks

REPOSITORY = adapter_test.REPOSITORY
sys.path.insert(0, str(REPOSITORY / "tools"))
sys.path.insert(0, str(REPOSITORY / adapter_test.PROJECT))

import mahjong_tune as tune  # noqa: E402
import sieve  # noqa: E402

TASK = "weights-sieve"
GOLDEN_DIR = REPOSITORY / "tests" / "golden" / "arena_lab"
PORTION_CELLS = 400000  # the cells of a call of the script the golden was made with
SCENARIOS = {"better-set": {}, "no-gain": {"worse": True}, "below-random": {"random_points": -1.0}}
BEST_ACCEPTANCE = 65  # of the best set of `value_of`, plus 1: about twice the level's
JUDGED_FIRST = 330000000  # of the shipped task
# The judged ranges the golden was made on. The real run of 2026-12-06 spent them (seed_ranges.json) and the shipped task moved on, so the
# runs of this file put them back on the task and take them out of the temporary checkout's list.
GOLDEN_JUDGED_FIRST = {"decision": 300000000, "confirmation": 310000000, "judged random": 320000000}
WINDOWS_COMMAND_LINE = 32767


def as_the_script_named_it(text: str) -> str:
    """`text` with the level's player as the replaced script wrote it, by the level's number: the golden knows no other name, and the
    values of `value_of` are drawn from it."""
    return sieve.BASE if text == sieve.BASE_PLAYER else text.replace(f"{sieve.BASE_PLAYER},", f"{sieve.BASE}:")


def weights_of(spec: str) -> tuple:
    return tuple(int(part.split("=")[1]) for part in as_the_script_named_it(spec).split(",")[1:])


def value_of(spec: str, others: str, first: int, seeds: int, worse: bool = False, random_points: float = 1.0) -> tuple:
    """The paired difference of a set to the level: points, their half-width, wins and theirs. `worse` makes every set lose;
    `random_points` is what each scores against random seats. The golden was made with this function."""
    weights = weights_of(spec)
    if weights == sieve.CENTRE:
        return 0.0, 0.0, 0.0, 0.0
    half = 20 / math.sqrt(seeds)
    noise = random.Random(hashlib.sha256(f"{as_the_script_named_it(spec)} {first}".encode()).hexdigest()).gauss(0, half / 2)
    points = 5 - 10 * abs(math.log((weights[1] + 1) / BEST_ACCEPTANCE)) + noise
    if others == "random":
        points, half = random_points, 0.1
    elif worse:
        points = -5.0
    return points, half, 0.0, 0.1


def golden_text(calls: list, report: str) -> str:
    """What the golden holds of a run: the arena's calls in order, the players by their hash, and the report from its first stage on."""
    lines = [f"call {hashlib.sha256(','.join(map(as_the_script_named_it, players)).encode()).hexdigest()[:16]} {others} {first} {seeds}"
             for players, others, first, seeds in calls]
    held = as_the_script_named_it(report).splitlines()
    start = next(index for index, line in enumerate(held) if line.startswith("## "))
    lines += [line for line in held[start:] if line and not line.startswith("Arena time:")]
    return "\n".join(lines) + "\n"


def players_of(focus: str) -> list:
    """`--focus` as the arena splits it: a part with `=` and neither `:` nor `@` goes on the player before it."""
    players = []
    for part in focus.split(","):
        if players and "=" in part and ":" not in part and "@" not in part:
            players[-1] += f",{part}"
        else:
            players.append(part)
    return players


def interval(mean: float, half: float) -> dict:
    return {"mean": mean, "half": half}


class FakeArena:
    """Stands for `arena_host.run_portion`: the adapter still makes the command and reads the document. `stop_after` portions it
    answers as a run asked to stop."""

    def __init__(self, value=value_of, stop_after=None, **scenario):
        self.calls = []
        self._value = value
        self._stop_after = stop_after
        self._scenario = scenario

    def __call__(self, argv, cwd, stop_requested):
        if len(self.calls) == self._stop_after:
            return None
        flags = dict(argument[2:].partition("=")[::2] for argument in argv[2:])
        players, others, first, seeds = players_of(flags["focus"]), flags["others"], int(flags["first"]), int(flags["seeds"])
        self.calls.append((tuple(players), others, first, seeds))
        entries = []
        for index, spec in enumerate(players):
            entry = {"name": spec, "pointsPerHand": interval(0.0, 0.0), "winPercent": interval(0.0, 0.0)}
            if index:
                points, half, wins, wins_half = self._value(spec, others, first, seeds, **self._scenario)
                entry["paired"] = {"pointsPerHand": interval(points, half), "winPercent": interval(wins, wins_half)}
            entries.append(entry)
        document = {"format": "bagi-arena-report", "version": 1, "first": first, "seeds": seeds, "others": others, "focus": entries}
        return arena_host.Finished(0, json.dumps(document).encode("utf-8"), b"")


def shipped_task() -> dict:
    return json.loads((REPOSITORY / adapter_test.PROJECT / "tasks" / f"{TASK}.json").read_text(encoding="utf-8"))


def stage(task: dict, name: str) -> dict:
    return next(held for held in task["stages"] if held["name"] == name)


class RunTestCase(adapter_test.ArenaTestCase):
    """The shipped task, in calls of the golden's size and on its judged ranges, in a temporary checkout."""

    def setUp(self):
        super().setUp()
        self.root = self.checkout()
        task = shipped_task()
        judged = [{**held, "first": GOLDEN_JUDGED_FIRST[held["name"]]} for held in task["judged"]]
        self.task = {**task, "judged": judged, "portionCells": PORTION_CELLS}
        listed = self.root / adapter_test.PROJECT / "seed_ranges.json"
        ranges = json.loads(listed.read_text(encoding="utf-8"))
        ranges["ranges"] = [held for held in ranges["ranges"] if held["first"] not in GOLDEN_JUDGED_FIRST.values()]
        listed.write_text(json.dumps(ranges), encoding="utf-8")

    def write_task(self, task: dict) -> arena_tasks.Catalog:
        """Over the checkout's own copy: beside it, a second task would declare the same judged seeds."""
        (self.root / adapter_test.PROJECT / "tasks" / f"{TASK}.json").write_text(json.dumps(task), encoding="utf-8")
        return arena_tasks.open_catalog(arena_project.load_project(self.root))

    def new_run(self) -> Path:
        catalog = self.write_task(self.task)
        self.assertEqual(arena_tasks.problems(catalog, TASK), [])
        return arena_run.create(catalog, TASK)

    def execute(self, folder: Path, arena: FakeArena) -> str:
        with mock.patch.object(arena_host, "run_portion", arena):
            arena_run.execute(folder)
        return (folder / arena_run.REPORT_FILE).read_text(encoding="utf-8")


class SieveRunTest(RunTestCase):
    def run_scenario(self, name: str) -> tuple:
        """The calls and the report of a whole run, held to the golden of the scenario."""
        arena = FakeArena(**SCENARIOS[name])
        report = self.execute(self.new_run(), arena)
        for players, *_ in arena.calls:  # the level without its network, and the sets over it
            self.assertEqual(players[0], "8:classicNet=0")
            self.assertEqual([spec for spec in players[1:] if not spec.startswith("8:classicNet=0,weighted=1,")], [])
        expected = (GOLDEN_DIR / f"sieve_{name}.txt").read_text(encoding="utf-8")
        self.assertEqual(golden_text(arena.calls, report).splitlines(), expected.splitlines())
        return arena.calls, report

    def test_the_winner_is_near_the_best_set_and_the_judged_seeds_are_played_by_it_alone(self):
        calls, report = self.run_scenario("better-set")
        spec = re.search(r"The winner as an arena player: `(.*)`", report).group(1)
        self.assertLess(abs(math.log((weights_of(spec)[1] + 1) / BEST_ACCEPTANCE)), 0.3)
        self.assertIn("**The winner is better than level 8.**", report)
        self.assertEqual({players for players, _, first, _ in calls if first >= min(GOLDEN_JUDGED_FIRST.values())}, {(sieve.BASE_PLAYER, spec)})

    def test_no_gain_leaves_level_8(self):
        _, report = self.run_scenario("no-gain")
        self.assertIn("**Level 8 stays**: the winner of the ranking did not pass the rule.", report)

    def test_every_set_below_against_random_seats_leaves_level_8_with_no_later_seed(self):
        calls, report = self.run_scenario("below-random")
        self.assertIn("every finalist is significantly below level 8 against three random seats", report)
        self.assertLess(max(first for _, _, first, _ in calls), stage(self.task, "D")["first"])

    def test_a_run_stopped_halfway_ends_with_the_journal_and_the_report_of_a_whole_one(self):
        def journal(folder: Path) -> list:
            lines = (folder / arena_run.JOURNAL_FILE).read_bytes().splitlines()
            return [(record["key"], record["portion"], record["cells"]) for record in map(json.loads, lines)]

        whole, whole_folder = FakeArena(), self.new_run()
        self.execute(whole_folder, whole)
        stopped, folder = FakeArena(stop_after=len(whole.calls) // 2), self.new_run()
        with self.assertRaises(arena_run.Stopped):
            self.execute(folder, stopped)
        with (folder / arena_run.JOURNAL_FILE).open("ab") as file:
            file.write(b'{"key": "half a li')
        resumed = FakeArena()
        self.execute(folder, resumed)

        self.assertEqual(stopped.calls + resumed.calls, whole.calls)
        self.assertEqual(journal(folder), journal(whole_folder))
        self.assertEqual((folder / arena_run.REPORT_FILE).read_bytes(), (whole_folder / arena_run.REPORT_FILE).read_bytes())

    def test_weights_that_do_not_play_as_the_level_fail_the_run_at_once(self):
        arena = FakeArena(value=lambda *call: (0.25, 0.1, 0.0, 0.0))
        with self.assertRaisesRegex(arena_run.RunFailed, "do not play as level 8"):
            self.execute(self.new_run(), arena)
        self.assertEqual(len(arena.calls), 1)

    def test_a_verdict_on_a_metric_the_arena_does_not_give_fails_before_a_set_is_played(self):
        self.task["verdict"]["metric"] = "point"
        arena = FakeArena()
        with self.assertRaisesRegex(arena_run.RunFailed, "verdict.metric"):
            self.execute(self.new_run(), arena)
        self.assertEqual(len(arena.calls), 1)


class CheckTest(RunTestCase):
    def test_a_task_the_kind_cannot_play_is_refused_in_words(self):
        def sets(name, value):
            return lambda task: stage(task, name).update(sets=value)

        def drop(name, key, **put):
            def change(task):
                del stage(task, name)[key]
                stage(task, name).update(put)

            return change

        def put(name, **values):
            return lambda task: stage(task, name).update(values)

        def verdict(**rule):
            return lambda task: task.update(verdict={"metric": "points", **rule})

        cases = [("sets must be exactly one of", sets("A2", {"from": ["A1"], "sample": 3})),
                 ("sets must be exactly one of", sets("A2", {})),
                 ("sets must be exactly one of", sets("B1", {"childrenOf": "A2"})),
                 ("the first stage must sample", sets("A1", {"from": ["A2"]})),
                 ("there is no earlier stage 'B1'", sets("A2", {"from": ["B1"]})),
                 ("there is no earlier stage 'A9'", sets("B1", {"childrenOf": "A9", "count": 4})),
                 ("'A2' may keep fewer", put("A2", keep=1)),
                 ("'A2' may keep fewer", drop("A2", "keep", notBelow=True)),
                 ("exactly one of 'keep' and 'notBelow'", put("A1", notBelow=True)),
                 ("exactly one of 'keep' and 'notBelow'", drop("A1", "keep")),
                 ("the last stage must keep exactly 1", put("D", keep=2)),
                 ("the last stage must keep exactly 1", drop("D", "keep", notBelow=True)),
                 ("'A1' and 'A2' share seeds", put("A2", first=100009999)),
                 ("there is no judged range 'D'", verdict(above=["decision", "D"])),
                 ("would always pass", verdict()),
                 ("base: must be one of", lambda task: task.update(base="7")),
                 ("notBelow: must be true", put("A1", notBelow=False))]
        for words, change in cases:
            task = shipped_task()
            change(task)
            with self.subTest(words), self.assertRaises(arena_tasks.InvalidTask) as refused:
                arena_tasks.load_task(self.write_task(task), TASK)
            self.assertTrue(any(words in problem for problem in refused.exception.problems), refused.exception.problems)


class PlanTest(adapter_test.ArenaTestCase):
    def test_every_portion_of_the_shipped_plan_fits_the_arena_and_a_windows_command_line(self):
        adapter, task = self.adapter(), shipped_task()
        for held in adapter.kinds()[task["kind"]].ranges(task):
            for players in range(2, sieve.SETS_A_CALL + 2):
                for cells in (adapter.portion_cells, PORTION_CELLS, 10 * sieve.MAX_CELLS):
                    parts = sieve.portions(held.first, held.seeds, players, cells)
                    # One after the other, and the whole range.
                    self.assertEqual([first for first, _ in parts], [held.first, *(first + seeds for first, seeds in parts[:-1])])
                    self.assertEqual(sum(seeds for _, seeds in parts), held.seeds)
                    self.assertTrue(all(seeds >= 2 and seeds * players <= sieve.MAX_CELLS for _, seeds in parts), (held.name, players, cells))
        longest = sieve.spec_of((sieve.WEIGHT_MAX,) * len(sieve.WEIGHT_NAMES))
        call = arena_api.Call((sieve.BASE, *[longest] * sieve.SETS_A_CALL), 2**32 - 1, sieve.MAX_CELLS, "random", 128, {"rules": "classic"}, REPOSITORY)
        program = REPOSITORY / "build" / "windows-clang-release" / "bin" / "BagiMahjongArena.exe"
        self.assertLess(len(subprocess.list2cmdline([str(program), *adapter.command(call)])), WINDOWS_COMMAND_LINE)

    def test_a_rest_of_one_seed_joins_the_portion_before_it(self):
        self.assertEqual(sieve.portions(10, 11, 2, 10), [(10, 5), (15, 6)])
        at_the_limit = sieve.portions(0, 2 * (sieve.MAX_CELLS // 2 - 1) + 1, 2, 10 * sieve.MAX_CELLS)
        self.assertLessEqual(2 * at_the_limit[-1][1], sieve.MAX_CELLS)

    def test_the_stages_of_the_shipped_task_share_no_seed_and_only_the_judged_ranges_are_judged(self):
        task = shipped_task()
        ranges = sorted(self.adapter().kinds()[task["kind"]].ranges(task), key=lambda held: held.first)
        for held, following in zip(ranges, ranges[1:]):
            self.assertLessEqual(held.first + held.seeds, following.first, following.name)
        self.assertEqual([held.name for held in ranges if held.judged], [held["name"] for held in task["judged"]])
        self.assertEqual(min(held.first for held in ranges if held.judged), JUDGED_FIRST)

    def test_a_run_copies_the_files_the_other_seats_of_a_sieve_name(self):
        task = {"rules": "classic", "stages": [{"others": "normal@profiles/calm.xml"}, {}], "judged": [{"others": "net:nets/one.net"}]}
        self.assertEqual([path.as_posix() for path in self.adapter().files(task)], ["profiles/calm.xml", "nets/one.net"])


class TablesTest(unittest.TestCase):
    def test_the_live_table_gives_the_rows_of_the_report(self):
        def entry(points: float, wins: float) -> arena_api.Entry:
            return arena_api.Entry({}, {"points": arena_api.Cell(points, 1.0, 100), "wins": arena_api.Cell(wins, 0.5, 100)})

        held = arena_api.Range("A1", 0, 100, False, "normal")
        sets = [(weight,) * len(sieve.WEIGHT_NAMES) for weight in (4, 8, 12)]
        entries = [entry(-2.0, 0.25), entry(3.0, -0.75), entry(0.5, 1.5)]
        reported = [[cell.strip() for cell in line.replace(", significant", "").strip("|").split("|")]
                    for line in sieve.stage_section(held, sets, entries) if re.match(r"\| \d", line)]
        live = [[str(place), points, wins, weights] for place, points, wins, _, weights in sieve.ranking(held, sets, entries).rows]
        self.assertEqual(live, reported)
        self.assertEqual([row[-1] for row in live], [sieve.weights_text(sets[index]) for index in (1, 2, 0)])


class WeightsTest(unittest.TestCase):
    def test_the_weights_are_those_of_the_tuner(self):
        self.assertEqual(sieve.WEIGHT_NAMES, tuple(weight.name for weight in tune.WEIGHTS))
        self.assertEqual({weight.maximum for weight in tune.WEIGHTS}, {sieve.WEIGHT_MAX})
        self.assertEqual(sieve.spec_of(sieve.CENTRE), tune.weights_spec(sieve.CENTRE, sieve.BASE_PLAYER))

    def test_the_weights_of_level_8_are_those_of_the_game(self):
        header = (REPOSITORY / "src" / "Mahjong" / "Game" / "ComputerLevel.h").read_text(encoding="utf-8")

        def body(profile: str) -> str:
            return re.search(rf"LevelProfile {profile} = \[\] \{{(.*?)\}}\(\);", header, re.DOTALL).group(1)

        self.assertIn("LevelProfile profile = kLevel7Profile;", body("kLevel8Profile"))
        self.assertNotRegex(body("kLevel8Profile"), r"profile\.w[A-Z]")
        found = {name: int(value) for name, value in re.findall(r"profile\.(w[A-Z]\w*) = (\d+);", body("kLevel7Profile"))}
        self.assertEqual(found, dict(zip(sieve.WEIGHT_NAMES, sieve.LEVEL_WEIGHTS)))


if __name__ == "__main__":
    unittest.main()
