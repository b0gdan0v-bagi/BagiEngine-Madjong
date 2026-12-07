"""The adapter of the engine's arena runner for `BagiMahjongArena` (`engine/tools/arena/CLAUDE.md`, "The adapter").

A run copies only the Python of this folder, so nothing here imports the game's other tools or derives a path from `__file__`.
The folder has no `__init__.py`: the engine has a module `arena_project`, which has to win over it.
"""

import json
import sys
from pathlib import Path

import arena_api
import sieve

PROGRAMS = {"win32": "build/windows-clang-release/bin/BagiMahjongArena.exe", "darwin": "build/macos-release/bin/BagiMahjongArena"}

DOCUMENT_FORMAT = "bagi-arena-report"
DOCUMENT_VERSION = 1
CLASSIC_RULES = "classic"  # the arena's default, which its document does not name
RULES_FILE_EXTENSION = ".xml"  # of a `rules` value that is a preset file, not a shipped preset's name
PROFILE_MARKER = "@"  # of a player `<level>@<path>.xml`; the path runs to the end of the spec
NET_PREFIX = "net:"  # of a player that is a network file
NET_SEARCH_PREFIX = "netsearch:"  # of a player that searches with a network (docs/bot-arena.md)
NET_SEARCH_COLONS = 6  # before the path of such a player, which runs to the end of the spec
# The runner's metric and the member of the arena's document; higher is better for both.
METRICS = (("points", "pointsPerHand"), ("wins", "winPercent"))


def file_of_player(spec: str):
    """The file the arena reads for the player `spec`, or None."""
    if spec.startswith(NET_PREFIX):
        return spec[len(NET_PREFIX):]
    if spec.startswith(NET_SEARCH_PREFIX):
        parts = spec.split(":", NET_SEARCH_COLONS)
        # A spec cut short names no file: the program refuses it in its own words.
        return (parts[NET_SEARCH_COLONS] or None) if len(parts) > NET_SEARCH_COLONS else None
    _, marker, path = spec.partition(PROFILE_MARKER)
    return path if marker else None


def player_specs(task: dict):
    """Every player a task names."""
    yield from task.get("players", [])
    for key in ("ranges", "stages", "judged"):  # the other seats; a stage of the sieve may leave them to the kind's default
        yield from (held["others"] for held in task.get(key, []) if "others" in held)


def _member(holder, key: str, where: str):
    if not isinstance(holder, dict) or key not in holder:
        raise arena_api.ArenaError(f"the arena's report: {where}{key} is missing")
    return holder[key]


def _expect(holder, key: str, wanted, where: str = "") -> None:
    found = _member(holder, key, where)
    if found != wanted:
        raise arena_api.ArenaError(f"the arena's report does not answer the call: {where}{key} is {json.dumps(found)}, not {json.dumps(wanted)}")


def _check_rules(document: dict, wanted: str) -> None:
    if wanted.endswith(RULES_FILE_EXTENSION):
        return  # a preset file may hold the classic, which the document leaves unnamed, or rules of its own name
    if wanted == CLASSIC_RULES:
        if "rules" in document:
            raise arena_api.ArenaError(f"the arena's report does not answer the call: rules is {json.dumps(document['rules'])}, not the classic")
        return
    _expect(_member(document, "rules", ""), "name", wanted, "rules.")


def _cells(holder, where: str, seeds: int) -> dict:
    found = {}
    for metric, member in METRICS:
        interval = _member(holder, member, where)
        at = f"{where}{member}."
        found[metric] = arena_api.Cell(_member(interval, "mean", at), _member(interval, "half", at), seeds)
    return found


class Arena(arena_api.Arena):
    portion_cells = 10000  # seconds of a desktop: what a pause waits for and a stop throws away

    def program(self) -> Path:
        if sys.platform not in PROGRAMS:
            raise arena_api.ArenaError(f"BagiMahjongArena is looked for in a release build of Windows or macOS only, not on {sys.platform}")
        return Path(PROGRAMS[sys.platform])

    def files(self, task: dict) -> list:
        # The shipped presets and the levels are inside the program; only what a task names by path is read from the disk.
        named = [task["rules"]] if task["rules"].endswith(RULES_FILE_EXTENSION) else []
        named += filter(None, map(file_of_player, player_specs(task)))
        return [Path(path) for path in dict.fromkeys(named)]

    def command(self, call: arena_api.Call) -> list:
        if call.others is None:
            raise arena_api.ArenaError("a portion of BagiMahjongArena needs `others`: the program's own default is random seats")
        return [f"--focus={','.join(call.participants)}", f"--others={call.others}", f"--first={call.first}", f"--seeds={call.seeds}",
                f"--jobs={call.threads}", f"--rules={call.fields['rules']}", "--json"]

    def read(self, call: arena_api.Call, output: str) -> arena_api.Cells:
        try:
            document = json.loads(output)
        except ValueError as error:
            raise arena_api.ArenaError(f"the arena's report is not JSON: {error}") from error
        _expect(document, "format", DOCUMENT_FORMAT)
        _expect(document, "version", DOCUMENT_VERSION)
        _expect(document, "first", call.first)
        _expect(document, "seeds", call.seeds)
        _expect(document, "others", call.others)
        _check_rules(document, call.fields["rules"])
        focus = _member(document, "focus", "")
        # The arena joins a participant that is only a knob part to the player before it, so the count is checked too.
        if not isinstance(focus, list) or len(focus) != len(call.participants):
            held = len(focus) if isinstance(focus, list) else "no list"
            raise arena_api.ArenaError(f"the arena's report does not answer the call: focus has {held} entries for {len(call.participants)} participants")
        entries = []
        for index, (participant, held) in enumerate(zip(call.participants, focus)):
            where = f"focus[{index}]."
            _expect(held, "name", participant, where)
            own = _cells(held, where, call.seeds)
            paired = _cells(_member(held, "paired", where), f"{where}paired.", call.seeds) if index else None
            entries.append(arena_api.Entry(own, paired))
        return arena_api.Cells(entries)

    def kinds(self) -> dict:
        return {"sieve": sieve.Sieve()}

    def task_fields(self) -> dict:
        rules = {"type": "string", "minLength": 1, "description": "a shipped preset's name, or the path of a preset file ending in .xml"}
        return {"properties": {"rules": rules}, "required": ["rules"]}

    def range_fields(self) -> dict:
        others = {"type": "string", "minLength": 1, "description": "the player on the three other seats"}
        return {"properties": {"others": others}, "required": ["others"]}
