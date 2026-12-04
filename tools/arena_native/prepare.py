#!/usr/bin/env python3
"""Prepares `BagiMahjongArenaNative` for one run of the bot arena and checks it against `BagiMahjongArena` (docs/arena-native.md): builds
both with the rule formulas of the run's rules files and profile players as C++, plays a short check with each and compares the reports.

    python3 tools/arena_native/prepare.py [--preset=P] [--check-seeds=N] [--jobs=N] <the arena options of the run>

    python3 tools/arena_native/prepare.py --rules=hong-kong --focus=7,8 --others=normal

`--preset` is a release preset of this system by default. `--jobs` is the threads of the build and of the check: half of the hardware
threads by default, all of them with 0. The arena options are `--rules`, `--compare-rules`, `--matrix`, `--focus`, `--others`,
`--table-stats`, `--plan-study`, `--plan-failures` and `--classes-at`, written as the arena takes them; `--first`, `--seeds`, `--json`,
`--time` and `--trace` are accepted and left out of the check, so the whole line of the run can be pasted. The check plays `--check-seeds`
seeds from 4000, never the run's.

Exit code: 0 the program is ready, 1 the run is refused (the build or an arena failed, the reports differ, a formula has no function),
2 a refused command line. Standard library only.
"""

import os
import re
import subprocess
import sys
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Dict, List, Optional, Sequence, Tuple

REPOSITORY = Path(__file__).resolve().parents[2]

ARENA = "BagiMahjongArena"
NATIVE_ARENA = "BagiMahjongArenaNative"

# Seeds that were explored before: a judged range must not be played before its judged run.
CHECK_FIRST_SEED = 4000
DEFAULT_CHECK_SEEDS = 2000
# The arena's own limit of --jobs.
MAX_JOBS = 256
RELEASE_PRESETS = {"win32": "windows-clang-release", "darwin": "macos-release"}

OWN_VALUES = ("--preset", "--check-seeds", "--jobs")
CHECKED_VALUES = ("--rules", "--compare-rules", "--matrix", "--focus", "--others", "--classes-at")
CHECKED_FLAGS = ("--table-stats", "--plan-study", "--plan-failures")
LEFT_OUT_VALUES = ("--first", "--seeds", "--trace")
LEFT_OUT_FLAGS = ("--json", "--time")
LOG_MODE = ("--logs", "--check", "--differences")
# Modes whose report the arena writes as text only.
TEXT_ONLY = ("--table-stats", "--plan-study", "--plan-failures")

RULES_FILE_SUFFIX = ".xml"
PROFILE_MARKER = "@"
NET_PREFIX = "net:"
LIST_SEPARATOR = ","
# What separates the items of a CMake list.
CMAKE_SEPARATOR = ";"

# The line tools/arena/main.cpp writes to stderr: change both together.
FORMULAS_LINE = re.compile(r"formulas: compiled, (\d+) bound, (\d+) missed")
INTERPRETED_LINE = "formulas: interpreted (--interpreted)"

SHOWN_AROUND_DIFFERENCE = 80
SHOWN_ERROR_LINES = 20

EXIT_READY = 0
EXIT_REFUSED = 1
EXIT_BAD_COMMAND_LINE = 2


class Refused(Exception):
    """The program must not be used for the run."""


class BadCommandLine(Exception):
    pass


@dataclass
class Request:
    preset: str
    check_seeds: int
    jobs: int
    # The run's options that the check passes on, as typed, and their values by name.
    checked: List[str]
    values: Dict[str, str]


Build = Callable[[Request, List[str], List[str]], None]
# The command prefixes of the interpreted and of the native arena, for a preset.
Programs = Callable[[str], Tuple[List[str], List[str]]]


def whole_number(name: str, text: str, low: int, high: Optional[int] = None) -> int:
    if text.isascii() and text.isdigit():
        number = int(text)
        if number >= low and (high is None or number <= high):
            return number
    bounds = "%d or more" % low if high is None else "%d..%d" % (low, high)
    raise BadCommandLine("%s needs a whole number, %s: \"%s\"" % (name, bounds, text))


def parse_command_line(argv: Sequence[str], platform: str = sys.platform, threads: Optional[int] = None) -> Request:
    threads = threads or os.cpu_count() or 1
    own: Dict[str, str] = {}
    checked: List[str] = []
    values: Dict[str, str] = {}
    seen = set()
    for argument in argv:
        name, equals, value = argument.partition("=")
        if name in LOG_MODE:
            raise BadCommandLine("%s belongs to the log mode, which plays no seeds: there is nothing to prepare" % name)
        takes_value = name in OWN_VALUES or name in CHECKED_VALUES or name in LEFT_OUT_VALUES
        if not takes_value and name not in CHECKED_FLAGS and name not in LEFT_OUT_FLAGS:
            raise BadCommandLine("unknown option \"%s\"" % argument)
        if name in seen:
            raise BadCommandLine("%s is given twice" % name)
        seen.add(name)
        if takes_value and not equals:
            raise BadCommandLine("%s needs a value: %s=..." % (name, name))
        if not takes_value and equals:
            raise BadCommandLine("%s takes no value" % name)
        if name in OWN_VALUES:
            own[name] = value
        elif name in CHECKED_VALUES or name in CHECKED_FLAGS:
            checked.append(argument)
            values[name] = value

    if own.get("--preset") == "":
        raise BadCommandLine("--preset needs a value: --preset=...")
    preset = own.get("--preset") or RELEASE_PRESETS.get(platform)
    if preset is None:
        raise BadCommandLine("this system has no default release preset: give --preset=NAME")
    check_seeds = whole_number("--check-seeds", own["--check-seeds"], 1) if "--check-seeds" in own else DEFAULT_CHECK_SEEDS
    if "--jobs" in own:
        jobs = whole_number("--jobs", own["--jobs"], 0, MAX_JOBS) or min(threads, MAX_JOBS)
    else:
        jobs = min(max(threads // 2, 1), MAX_JOBS)
    return Request(preset, check_seeds, jobs, checked, values)


def absolute_path(path: str, folder: str) -> str:
    result = os.path.normpath(os.path.join(folder, path)).replace(os.sep, "/")
    if CMAKE_SEPARATOR in result:
        raise BadCommandLine("a path with \"%s\" cannot reach the generator through a CMake list: \"%s\"" % (CMAKE_SEPARATOR, result))
    return result


def generator_inputs(values: Dict[str, str], folder: str) -> Tuple[List[str], List[str]]:
    """The preset files and the players of a profile file that the options name, with absolute paths, each once."""
    named_rules: List[str] = []
    for name in ("--rules", "--compare-rules"):
        if name in values:
            named_rules.append(values[name])
    if "--matrix" in values:
        named_rules.extend(values["--matrix"].split(LIST_SEPARATOR))
    rules = [absolute_path(value, folder) for value in named_rules if value.endswith(RULES_FILE_SUFFIX)]

    named_players: List[str] = []
    if "--focus" in values:
        named_players.extend(values["--focus"].split(LIST_SEPARATOR))
    if "--others" in values:
        named_players.append(values["--others"])
    players: List[str] = []
    for spec in named_players:
        level, marker, path = spec.partition(PROFILE_MARKER)
        # A network's path may hold the marker; a network holds no formula
        if marker and not spec.startswith(NET_PREFIX):
            players.append(level + marker + absolute_path(path, folder))
    return list(dict.fromkeys(rules)), list(dict.fromkeys(players))


def build_commands(request: Request, rules: List[str], players: List[str]) -> List[List[str]]:
    # Both lists always, empty too: nothing of an earlier run may stay in the cache
    configure = [
        "cmake", "--preset", request.preset,
        "-DMAHJONG_ARENA_NATIVE_RULES=" + CMAKE_SEPARATOR.join(rules),
        "-DMAHJONG_ARENA_NATIVE_PLAYERS=" + CMAKE_SEPARATOR.join(players),
    ]
    build = ["cmake", "--build", "--preset", request.preset, "--target", ARENA, NATIVE_ARENA, "--parallel", str(request.jobs)]
    return [configure, build]


def show_output(data: bytes) -> None:
    # ASCII, so that no console encoding can fail on it
    sys.stderr.write(data.decode("utf-8", errors="replace").encode("ascii", errors="replace").decode("ascii"))


def build_programs(request: Request, rules: List[str], players: List[str]) -> None:
    for command in build_commands(request, rules, players):
        try:
            result = subprocess.run(command, cwd=REPOSITORY, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        except OSError as error:
            raise Refused("cannot start %s: %s" % (command[0], error))
        if result.returncode != 0:
            show_output(result.stdout)
            raise Refused("the build failed (exit %d): %s" % (result.returncode, " ".join(command)))


def program_paths(preset: str) -> Tuple[List[str], List[str]]:
    suffix = ".exe" if sys.platform == "win32" else ""
    folder = REPOSITORY / "build" / preset / "bin"
    return [str(folder / (ARENA + suffix))], [str(folder / (NATIVE_ARENA + suffix))]


def check_options(request: Request) -> List[str]:
    options = request.checked + ["--first=%d" % CHECK_FIRST_SEED, "--seeds=%d" % request.check_seeds, "--jobs=%d" % request.jobs]
    if not any(name in request.values for name in TEXT_ONLY):
        options.append("--json")
    return options


def first_difference(interpreted: bytes, native: bytes) -> str:
    """The first line the two reports differ in, each cut around the first differing byte (a JSON report is one long line)."""
    left, right = interpreted.splitlines(keepends=True), native.splitlines(keepends=True)
    number = next((index for index, pair in enumerate(zip(left, right)) if pair[0] != pair[1]), min(len(left), len(right)))
    one = left[number] if number < len(left) else b""
    other = right[number] if number < len(right) else b""
    column = next((index for index, pair in enumerate(zip(one, other)) if pair[0] != pair[1]), min(len(one), len(other)))
    start = max(column - SHOWN_AROUND_DIFFERENCE, 0)

    def shown(line: bytes) -> str:
        return ascii(line[start:column + SHOWN_AROUND_DIFFERENCE].decode("utf-8", errors="replace")) if line else "no line"

    return "the reports differ in line %d, byte %d:\n    %s: %s\n    %s: %s" % (number + 1, column + 1, ARENA, shown(one), NATIVE_ARENA, shown(other))


def run_arena(command: List[str], folder: str) -> "subprocess.CompletedProcess[bytes]":
    try:
        return subprocess.run(command, cwd=folder, stdout=subprocess.PIPE, stderr=subprocess.PIPE)
    except OSError as error:
        raise Refused("cannot start %s: %s" % (command[0], error))


def check_programs(request: Request, programs: Tuple[List[str], List[str]], folder: str) -> int:
    """Plays the check with both programs; the count of bound formulas, or `Refused` with every condition that failed."""
    options = check_options(request)
    results = [run_arena(prefix + options, folder) for prefix in programs]
    reasons: List[str] = []
    for name, result in zip((ARENA, NATIVE_ARENA), results):
        error_lines = result.stderr.decode("utf-8", errors="replace").splitlines()
        if result.returncode != 0:
            shown = "".join("\n    " + line for line in error_lines[:SHOWN_ERROR_LINES])
            reasons.append("%s exited with %d%s" % (name, result.returncode, shown))
        elif not result.stdout:
            reasons.append("%s wrote no report" % name)
    interpreted, native = results
    if not reasons and interpreted.stdout != native.stdout:
        reasons.append(first_difference(interpreted.stdout, native.stdout))

    bound = 0
    lines = native.stderr.decode("utf-8", errors="replace").splitlines()
    found = next((match for match in map(FORMULAS_LINE.fullmatch, lines) if match), None)
    if found is not None:
        bound, missed = int(found.group(1)), int(found.group(2))
        if missed != 0:
            reasons.append("%d formulas had no function in %s" % (missed, NATIVE_ARENA))
        if bound == 0:
            reasons.append("%s bound no formula" % NATIVE_ARENA)
    elif INTERPRETED_LINE in lines:
        reasons.append("%s ran in the interpreter" % NATIVE_ARENA)
    else:
        reasons.append("%s wrote no \"formulas:\" line" % NATIVE_ARENA)
    if reasons:
        raise Refused("the check failed:" + "".join("\n  " + reason for reason in reasons))
    return bound


def prepare(request: Request, folder: str, build: Build, programs: Programs) -> None:
    rules, players = generator_inputs(request.values, folder)
    interpreted, native = programs(request.preset)
    print("preparing %s: preset %s, %d jobs" % (NATIVE_ARENA, request.preset, request.jobs), flush=True)
    started = time.monotonic()
    build(request, rules, players)
    built = time.monotonic()
    print("checking: %d seeds from %d, both programs" % (request.check_seeds, CHECK_FIRST_SEED), flush=True)
    bound = check_programs(request, (interpreted, native), folder)
    checked = time.monotonic()
    print("ready: %s" % " ".join(native))
    print("formulas: %d bound, 0 missed" % bound)
    print("checked: %d seeds from %d, the same bytes" % (request.check_seeds, CHECK_FIRST_SEED))
    print("build: %.1f s" % (built - started))
    print("check: %.1f s" % (checked - built))


def main(argv: Optional[Sequence[str]] = None, build: Build = build_programs, programs: Programs = program_paths) -> int:
    argv = sys.argv[1:] if argv is None else list(argv)
    if "--help" in argv:
        print(__doc__)
        return EXIT_READY
    try:
        prepare(parse_command_line(argv), os.getcwd(), build, programs)
    except BadCommandLine as error:
        print("error: %s (--help shows the usage)" % error, file=sys.stderr)
        return EXIT_BAD_COMMAND_LINE
    except Refused as error:
        print("the run is refused: %s" % error, file=sys.stderr)
        return EXIT_REFUSED
    return EXIT_READY


if __name__ == "__main__":
    sys.exit(main())
