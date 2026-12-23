#!/usr/bin/env python3
"""Smoke test of the Mahjong room server: starts BagiMahjongServer and plays hands against it from this process, over real sockets.

    python3 tests/rooms_smoke.py --exe build/macos-debug/bin/BagiMahjongServer

Scenarios, on the engine's `RoomServer` (computers that move at once, a short reconnect grace; the room is `mahjong` with
`GAME_OPTIONS`):
  * a host and a guest with two computers play a hand to its end (`hand_over`), send `next_hand` and see the next hand dealt; the
    room is made with `hintsAllowed` and every seat's view says so;
  * the guest drops mid-hand, a computer plays its seat once the grace has passed, the guest returns with its token and gets
    `joined`, `lobby`, `view`, and plays on to the end of a hand;
  * four people, nobody empty, play a hand to its end; the room is made without the option and every view says `hintsAllowed` false;
    it plays a preset that is not the classic, and every `lobby` says its code;
  * a short match under `riichi`: a host and a guest with two computers play a hand to its end, send `next_hand` and see the next one
    dealt;
  * a host asks a short turn limit and never acts, beside a guest who plays: the computer moves for the host, who stays a member,
    until the next hand is dealt; every view with actions carries `timeLeftMs` and every `lobby` the limit as `turnLimitMs`;
  * rating (a ticket secret and a temporary SQLite database; skipped with a line in a build without SQLite): a signed-in host starts a
    room and leaves it; `get_record` with a fresh ticket shows one rated match and a rating under the start, and the next room's
    `lobby` shows it.
Every text every client receives goes through the judge below. The judge is the rule of tests/MahjongRoomsJudge.h, ported: change both
together (tests/CLAUDE.md). It has a self-check on hand-made texts, because a judge that cannot fail proves nothing.

The helpers (the server process, the player on a socket) are the engine's tools/rooms/smoke.py, loaded by path (BAGI_ENGINE_DIR, else
../engine): tools/control/tests/smoke.py has the same module name. Standard library only, Python 3.10+.
Exit code: 0 passed, 1 failed, 77 skipped (the executable does not exist; ctest reads 77 as "skipped").
"""

import argparse
import copy
import importlib.util
import json
import os
import sys
import tempfile
import time
from pathlib import Path
from typing import Any, Callable

EXIT_PASSED = 0
EXIT_FAILED = 1
EXIT_SKIPPED = 77

ENGINE_DIR = Path(os.environ.get("BAGI_ENGINE_DIR") or Path(__file__).resolve().parents[1] / "engine")
ENGINE_SMOKE = ENGINE_DIR / "tools" / "rooms" / "smoke.py"

GAME = "mahjong"
GAME_OPTIONS = {"hands": 8, "level": 1}
CLASSIC_RULES = "classic"
VARIANT_RULES = "no-calling"
VARIANT_RULES_CODE = 5  # its code on the wire (Online/OnlineWire.h)
RIICHI_RULES = "riichi"
RIICHI_RULES_CODE = 6
RIICHI_OPTIONS = {"hands": 4, "level": 1, "rules": RIICHI_RULES, "rulesCode": RIICHI_RULES_CODE}
SEAT_COUNT = 4
RECORD_FORMAT = 2  # of the record of a rating (Online/RatingRecord.h)
RETIRED_RECORD_FORMAT = 1  # what a server keeps until the account's next rated match: no matchHalves
TICKET_PREFIX = "bt1."
# The accounts of the rated scenario, which the judge looks for in every text
TEST_ACCOUNTS = ("00112233445566778899aabbccddeeff", "a1b2c3d4e5f60718293a4b5c6d7e8f90")
START_RATING = 1500
GUEST_SEAT = 1
GUEST_DROP_DISCARDS = 4  # the guest drops on its turn once this many tiles are discarded
MIN_HOST_TURN_LIMIT_MS = 100  # the server's floor of the turn limit scenario, far below its default
ROOM_TURN_LIMIT_MS = 300  # what its host asks for the room
HAND_LIMIT_SECONDS = 90.0  # a hand of four seats at Debug speed, polled every few milliseconds
# The whole script must end under the ctest TIMEOUT of BagiMahjongRoomSmoke (CMakeLists.txt, 600 s): a run that is slow but moving then
# fails with the name of the wait it was in, not killed without a message
SCRIPT_DEADLINE_SECONDS = 540.0
STALE_ACTION = "stale_action"  # two people of one claim window both answer; the second one is late, which is the designed answer

# The names of the phases of a view (the control API's, MahjongStateJson)
PHASE_PLAYING = "playing"
PHASE_HAND_OVER = "hand_over"
PHASE_MATCH_OVER = "match_over"
RESULT_DRAWN = "drawn"


def load_engine_smoke() -> Any:
    spec = importlib.util.spec_from_file_location("bagi_engine_rooms_smoke", ENGINE_SMOKE)
    assert spec is not None and spec.loader is not None
    module = importlib.util.module_from_spec(spec)
    sys.modules[spec.name] = module
    spec.loader.exec_module(module)
    return module


# ---------------------------------------------------------------------------------------------------------------------------------
# The judge (tests/MahjongRoomsJudge.h): the schema of what a client may receive. Tiles have no ids, so it checks the keys: only the
# known ones at the top, in the state, in every seat entry, meld and result; the one list of concealed tiles in a playing hand is
# `view.hand`, it is the seat's own and as long as the own `concealedCount` says; the other seats' melds are open; `result` (all four
# hands) only when the phase is not `playing`; the other messages carry no tile list.
# ---------------------------------------------------------------------------------------------------------------------------------

Offences = list[str]


def is_int(value: Any) -> bool:
    return isinstance(value, int) and not isinstance(value, bool)


def is_string(value: Any) -> bool:
    return isinstance(value, str)


def is_bool(value: Any) -> bool:
    return isinstance(value, bool)


def offend(offences: Offences, where: str, what: str) -> None:
    offences.append(f"{where}: {what}")


def check_keys(value: Any, where: str, required: set[str], optional: set[str], offences: Offences) -> bool:
    """The object has every key of `required` and no key beyond `required` and `optional`."""
    if not isinstance(value, dict):
        offend(offences, where, "is not an object")
        return False
    good = True
    for key in value:
        if key not in required and key not in optional:
            offend(offences, where, f"has the key '{key}' that the schema does not know")
            good = False
    for key in sorted(required):
        if key not in value:
            offend(offences, where, f"lacks the key '{key}'")
            good = False
    return good


def member(obj: Any, key: str) -> Any:
    return obj.get(key) if isinstance(obj, dict) else None


def is_list_of(value: Any, is_item: Callable[[Any], bool]) -> bool:
    return isinstance(value, list) and all(is_item(item) for item in value)


def check_list(obj: Any, key: str, is_item: Callable[[Any], bool], what: str, where: str, offences: Offences) -> None:
    items = member(obj, key)
    if items is not None and not is_list_of(items, is_item):
        offend(offences, f"{where}.{key}", f"is not a list of {what}")


def check_number(obj: Any, key: str, where: str, offences: Offences) -> None:
    number = member(obj, key)
    if number is not None and not is_int(number):
        offend(offences, f"{where}.{key}", "is not an integer")


def check_meld(meld: Any, where: str, must_be_open: bool, offences: Offences) -> None:
    if not check_keys(meld, where, {"kind", "tiles", "concealed", "from", "fromDiscard", "claimed"}, set(), offences):
        return
    check_list(meld, "tiles", is_string, "tiles", where, offences)
    concealed = member(meld, "concealed")
    if not is_bool(concealed):
        offend(offences, f"{where}.concealed", "is not a boolean")
    elif must_be_open and concealed:
        offend(offences, where, "is a concealed meld of another seat")


def check_melds(owner: Any, where: str, must_be_open: bool, offences: Offences) -> None:
    melds = member(owner, "melds")
    if not isinstance(melds, list):
        offend(offences, f"{where}.melds", "is not a list")
        return
    for index, meld in enumerate(melds):
        check_meld(meld, f"{where}.melds[{index}]", must_be_open, offences)


def check_seat_flags(obj: Any, key: str, where: str, offences: Offences) -> None:
    """A member of a rule that is one boolean per seat."""
    if isinstance(obj, dict) and key in obj and (not is_list_of(obj[key], is_bool) or len(obj[key]) != SEAT_COUNT):
        offend(offences, f"{where}.{key}", "is not four booleans")


def check_shown_kongs(entry: dict[str, Any], where: str, offences: Offences) -> None:
    """The concealed kongs a seat shows where the rules lay them open: concealed kongs alone, as many as it counts."""
    if "shownKongs" not in entry:
        return
    at = f"{where}.shownKongs"
    kongs = entry["shownKongs"]
    if not isinstance(kongs, list):
        offend(offences, at, "is not a list")
        return
    for index, kong in enumerate(kongs):
        check_meld(kong, f"{at}[{index}]", False, offences)
        if member(kong, "kind") != "kong" or member(kong, "concealed") is not True:
            offend(offences, f"{at}[{index}]", "is no concealed kong")
    if member(entry, "concealedKongs") != len(kongs):
        offend(offences, at, "does not have the size that concealedKongs says")


def check_seat_entry(entry: Any, index: int, viewer: int, offences: Offences) -> None:
    where = f"view.seats[{index}]"
    if not check_keys(entry, where, {"wind", "score", "concealedCount", "melds", "concealedKongs", "bonus", "discardCount", "calling"}, {"shownKongs"}, offences):
        return
    check_shown_kongs(entry, where, offences)
    check_melds(entry, where, index != viewer, offences)
    check_list(entry, "bonus", is_string, "tiles", where, offences)
    for key in ("score", "concealedCount", "concealedKongs", "discardCount"):
        check_number(entry, key, where, offences)


def check_result(result: Any, offences: Offences) -> None:
    where = "view.result"
    required = {"kind", "winner", "winningTile", "source", "from", "loose", "lastLiveTile", "seats", "scores", "deltas"}
    optional = {"alsoWon", "draw", "nagashi", "stakesLeft", "uraIndicators", "voidedStake", "waiting"}
    if not check_keys(result, where, required, optional, offences):
        return
    check_list(result, "alsoWon", is_int, "seats", where, offences)
    check_list(result, "uraIndicators", is_string, "tiles", where, offences)
    check_seat_flags(result, "nagashi", where, offences)
    check_seat_flags(result, "waiting", where, offences)
    check_number(result, "stakesLeft", where, offences)
    check_number(result, "voidedStake", where, offences)
    if "draw" in result and not is_string(result["draw"]):
        offend(offences, f"{where}.draw", "is not a string")
    seats = result["seats"]
    if not isinstance(seats, list) or len(seats) != SEAT_COUNT:
        offend(offences, f"{where}.seats", "is not a list of four")
        return
    for index, entry in enumerate(seats):
        at = f"{where}.seats[{index}]"
        if not check_keys(entry, at, {"concealed", "melds", "bonus", "breakdown"}, set(), offences):
            continue
        check_list(entry, "concealed", is_string, "tiles", at, offences)
        check_list(entry, "bonus", is_string, "tiles", at, offences)
        check_melds(entry, at, False, offences)
        check_keys(entry["breakdown"], f"{at}.breakdown", {"won", "lines", "points", "doubles", "raw", "score", "limitHand"}, set(), offences)


def check_state(state: Any, seat: int, offences: Offences) -> None:
    where = "view"
    required = {"phase", "seat", "seatWind", "roundWind", "east", "hand", "turn", "seats", "discards", "wall", "handsPlayed", "handsTotal", "version", "ready", "format", "hintsAllowed", "rules"}
    if not check_keys(state, where, required, {"result", "doraIndicators", "furiten", "honba", "tableStakes"}, offences):
        return
    phase = state["phase"]
    playing = phase == PHASE_PLAYING
    if not (playing or phase in (PHASE_HAND_OVER, PHASE_MATCH_OVER)):
        offend(offences, "view.phase", "is not playing, hand_over or match_over")
    if playing and "result" in state:
        offend(offences, "view.result", "is sent while the hand is played (it shows all four hands)")
    if not is_int(state["seat"]) or state["seat"] != seat:
        offend(offences, "view.seat", "is not the seat of the client")
    for key in ("wall", "east", "handsPlayed", "handsTotal", "version", "format"):
        check_number(state, key, where, offences)
    for key in ("honba", "tableStakes"):
        check_number(state, key, where, offences)
    check_list(state, "doraIndicators", is_string, "tiles", where, offences)
    # the viewer's own, of a hand that is played
    if "furiten" in state:
        if not is_bool(state["furiten"]):
            offend(offences, "view.furiten", "is not a boolean")
        if not playing:
            offend(offences, "view.furiten", "is sent after the hand")
    check_list(state, "hand", is_string, "tiles", where, offences)
    check_keys(state["turn"], "view.turn", {"phase", "current", "pendingTile", "yourTurn"}, set(), offences)
    ready = state["ready"]
    if not is_list_of(ready, is_bool) or len(ready) != SEAT_COUNT:
        offend(offences, "view.ready", "is not four booleans")
    if not is_bool(state["hintsAllowed"]):
        offend(offences, "view.hintsAllowed", "is not a boolean")
    # the preset's name and hash, never the values of the rules
    rules = state["rules"]
    if check_keys(rules, "view.rules", {"hash", "name"}, set(), offences):
        for key in ("hash", "name"):
            if not is_string(rules[key]):
                offend(offences, f"view.rules.{key}", "is not a string")
    discards = state["discards"]
    if not isinstance(discards, list):
        offend(offences, "view.discards", "is not a list")
    else:
        for discard in discards:
            check_keys(discard, "view.discards[]", {"tile", "seat"}, set(), offences)

    seats = state["seats"]
    if not isinstance(seats, list) or len(seats) != SEAT_COUNT:
        offend(offences, "view.seats", "is not a list of four")
        return
    for index in range(SEAT_COUNT):
        check_seat_entry(seats[index], index, seat, offences)
    # the one concealed list of the playing hand is the seat's own, and it is as long as the seat's own count says
    own = member(seats[seat], "concealedCount") if 0 <= seat < SEAT_COUNT else None
    hand = state["hand"]
    if not is_int(own) or not isinstance(hand, list) or len(hand) != own:
        offend(offences, "view.hand", "does not have the size that the own concealedCount says")
    if "result" in state:
        check_result(state["result"], offences)


def check_time_left(root: dict[str, Any], offences: Offences) -> None:
    """What the receiving seat has left of its turn: only a seat that has to act has a clock."""
    if "timeLeftMs" not in root:
        return
    left = root["timeLeftMs"]
    if not is_int(left) or left < 0:
        offend(offences, "message.timeLeftMs", "is not a non-negative integer")
    if not isinstance(root["actions"], list) or not root["actions"]:
        offend(offences, "message.timeLeftMs", "is sent to a seat with nothing to do")


def check_view(root: dict[str, Any], seat: int, offences: Offences) -> None:
    if not check_keys(root, "message", {"v", "type", "room", "seat", "version", "finished", "view", "actions"}, {"timeLeftMs"}, offences):
        return
    check_time_left(root, offences)
    if not is_int(root["seat"]) or root["seat"] != seat:
        offend(offences, "message.seat", "is not the seat of the client")
    actions = root["actions"]
    if not isinstance(actions, list):
        offend(offences, "message.actions", "is not a list")
    else:
        for action in actions:
            check_keys(action, "message.actions[]", {"type"}, {"tile", "declareCalling", "claim", "first", "red"}, offences)
            if isinstance(action, dict) and "red" in action and not is_bool(action["red"]):
                offend(offences, "message.actions[].red", "is not a boolean")
    view = root["view"]
    if isinstance(view, dict) and not view:
        return  # the game has not started
    check_state(view, seat, offences)


def check_account_flag(owner: dict[str, Any], where: str, offences: Offences) -> None:
    """`account`, which a message writes only when it is true."""
    if "account" in owner and owner["account"] is not True:
        offend(offences, f"{where}.account", "is not true")


def check_lobby_seat(seat: Any, offences: Offences) -> None:
    where = "lobby.seats[]"
    if not check_keys(seat, where, {"seat", "kind"}, {"name", "connected", "account", "number"}, offences):
        return
    check_account_flag(seat, where, offences)
    check_number(seat, "number", where, offences)
    if seat["kind"] != "human" and ("account" in seat or "number" in seat):
        offend(offences, where, "is no human and has an account or a number")


def check_record_data(data: Any, offences: Offences) -> None:
    where = "record.data"
    if not check_keys(data, where, {"format", "last", "matches", "rating"}, {"matchHalves"}, offences):
        return
    if not is_int(data["format"]) or data["format"] not in (RECORD_FORMAT, RETIRED_RECORD_FORMAT):
        offend(offences, "record.data.format", "is not the format of the record")
    if ("matchHalves" in data) != (data["format"] == RECORD_FORMAT):
        offend(offences, "record.data.matchHalves", "is there or missing against the format")
    check_number(data, "matchHalves", where, offences)
    check_number(data, "matches", where, offences)
    check_number(data, "rating", where, offences)
    last = data["last"]
    if not check_keys(last, "record.data.last", {"change", "scores"}, set(), offences):
        return
    check_number(last, "change", "record.data.last", offences)
    scores = last["scores"]
    if not is_list_of(scores, is_int) or len(scores) != SEAT_COUNT:
        offend(offences, "record.data.last.scores", "is not four integers")


def check_record(root: dict[str, Any], offences: Offences) -> None:
    if not check_keys(root, "record", {"v", "type", "game"}, {"number", "data"}, offences):
        return
    check_number(root, "number", "record", offences)
    if ("number" in root) != ("data" in root):
        offend(offences, "record", "has one of 'number' and 'data' without the other")
    elif "data" in root:
        check_record_data(root["data"], offences)
        if member(root["data"], "rating") != root["number"]:
            offend(offences, "record.number", "is not the rating of the data")


def check_no_secret(text: str, offences: Offences) -> None:
    if any(secret in text for secret in (*TEST_ACCOUNTS, TICKET_PREFIX)):
        offend(offences, "message", "names a test account or holds a ticket")


def check_lobby(root: dict[str, Any], offences: Offences) -> None:
    if not check_keys(root, "lobby", {"v", "type", "room", "game", "phase", "host", "seats"}, {"options", "turnLimitMs"}, offences):
        return
    # The room's turn limit, which a room without one leaves out
    if "turnLimitMs" in root and (not is_int(root["turnLimitMs"]) or root["turnLimitMs"] <= 0):
        offend(offences, "lobby.turnLimitMs", "is not a positive integer")
    # The public options of the room: only the keys the game names public, each a boolean or an integer
    if "options" in root and check_keys(root["options"], "lobby.options", set(), {"hands", "level", "hintsAllowed", "rulesCode"}, offences):
        for key, value in root["options"].items():
            if not isinstance(value, (bool, int)):
                offend(offences, f"lobby.options.{key}", "is not a boolean or an integer")
    if not isinstance(root["seats"], list):
        offend(offences, "lobby.seats", "is not a list")
        return
    for seat in root["seats"]:
        check_lobby_seat(seat, offences)


def judge_room_message(text: str, seat: int) -> Offences:
    """What is wrong with one text that a client received; empty when nothing. `seat` is the seat the client holds (-1 before it has one)."""
    offences: Offences = []
    check_no_secret(text, offences)
    try:
        root = json.loads(text)
    except ValueError:
        return [*offences, "message: is not a JSON object"]
    if not isinstance(root, dict):
        return [*offences, "message: is not a JSON object"]
    name = root.get("type")
    if not isinstance(name, str):
        return [*offences, "message: has no type"]
    if name == "view":
        check_view(root, seat, offences)
    elif name == "lobby":
        check_lobby(root, offences)
    elif name == "joined":
        check_keys(root, "joined", {"v", "type", "room", "player", "token", "seat", "host"}, {"account"}, offences)
        check_account_flag(root, "joined", offences)
    elif name == "record":
        check_record(root, offences)
    elif name == "account_deleted":
        check_keys(root, "account_deleted", {"v", "type"}, set(), offences)
    elif name == "error":
        check_keys(root, "error", {"v", "type", "code", "message"}, {"ref"}, offences)
    elif name == "left":
        check_keys(root, "left", {"v", "type", "reason"}, set(), offences)
    elif name == "pong":
        check_keys(root, "pong", {"v", "type"}, set(), offences)
    else:
        offences.append(f"message: has the type '{name}' that the protocol does not send")
    return offences


# ---------------------------------------------------------------------------------------------------------------------------------
# The self-check of the judge: hand-made texts, honest and not
# ---------------------------------------------------------------------------------------------------------------------------------

def sample_breakdown() -> dict[str, Any]:
    return {"won": False, "lines": [], "points": 20, "doubles": 0, "raw": 20, "score": 20, "limitHand": None}


def sample_result() -> dict[str, Any]:
    seats = [{"concealed": ["1p", "2p"], "melds": [], "bonus": [], "breakdown": sample_breakdown()} for _ in range(SEAT_COUNT)]
    return {"kind": RESULT_DRAWN, "winner": None, "winningTile": None, "source": None, "from": None, "loose": False, "lastLiveTile": False,
            "seats": seats, "scores": [2000] * SEAT_COUNT, "deltas": [0] * SEAT_COUNT}


def sample_view(seat: int, phase: str = PHASE_PLAYING) -> dict[str, Any]:
    winds = ["East", "South", "West", "North"]
    hand = ["1p", "1p", "2p", "3p", "4p"]
    seats = [{"wind": winds[index], "score": 2000, "concealedCount": len(hand) if index == seat else 13, "melds": [], "concealedKongs": 0, "bonus": [],
              "discardCount": 0, "calling": False} for index in range(SEAT_COUNT)]
    state: dict[str, Any] = {
        "phase": phase, "seat": seat, "seatWind": winds[seat], "roundWind": "East", "east": 0, "hand": hand,
        "turn": {"phase": "discard", "current": 0, "pendingTile": None, "yourTurn": seat == 0}, "seats": seats, "discards": [{"tile": "9s", "seat": 3}],
        "wall": 67, "handsPlayed": 0, "handsTotal": 8, "version": 1, "ready": [False] * SEAT_COUNT, "format": 2, "hintsAllowed": False,
        "rules": {"hash": "0123456789abcdef", "name": CLASSIC_RULES},
    }
    if phase != PHASE_PLAYING:
        state["result"] = sample_result()
    return {"v": 1, "type": "view", "room": "ABCDE", "seat": seat, "version": 1, "finished": False, "view": state,
            "actions": [{"type": "discard", "tile": "1p", "declareCalling": False}]}


def judged(message: Any, seat: int) -> Offences:
    return judge_room_message(message if isinstance(message, str) else json.dumps(message), seat)


def says(offences: Offences, fragment: str) -> bool:
    return any(fragment in offence for offence in offences)


def mutated(message: dict[str, Any], change: Callable[[dict[str, Any]], None]) -> dict[str, Any]:
    copied = copy.deepcopy(message)
    change(copied)
    return copied


def self_check_judge(smoke: Any) -> None:
    check = smoke.check
    honest = sample_view(0)
    check(not judged(honest, 0), f"the judge refuses an honest view: {judged(honest, 0)}")
    over = sample_view(0, PHASE_HAND_OVER)
    check(not judged(over, 0), f"the judge refuses an honest view of a finished hand: {judged(over, 0)}")
    check(not judged(mutated(honest, lambda m: m.update(view={})), 0), "the judge refuses the view before the start")

    def cannot_miss(what: str, message: Any, seat: int, fragment: str) -> None:
        found = judged(message, seat)
        check(says(found, fragment), f"the judge missed {what}: {found}")

    cannot_miss("a `hands` key", mutated(honest, lambda m: m["view"].update(hands=[])), 0, "'hands'")
    cannot_miss("another seat's concealed list", mutated(honest, lambda m: m["view"]["seats"][1].update(concealed=["1p", "2p"])), 0, "'concealed'")
    cannot_miss("a wall of tiles", mutated(honest, lambda m: m["view"].update(wall=["1p"])), 0, "view.wall")
    cannot_miss("a hand at the top of the message", mutated(honest, lambda m: m.update(hand=["1p"])), 0, "'hand'")
    cannot_miss("a hand shorter than its count", mutated(honest, lambda m: m["view"]["hand"].pop(0)), 0, "view.hand")
    cannot_miss("a concealed meld of another seat", mutated(honest, lambda m: m["view"]["seats"][2].update(
        melds=[{"kind": "kong", "tiles": ["1p"] * 4, "concealed": True, "from": None, "fromDiscard": False, "claimed": None}])), 0, "concealed meld of another seat")
    cannot_miss("a view without the format number", mutated(honest, lambda m: m["view"].pop("format")), 0, "'format'")
    cannot_miss("a format number that is a string", mutated(honest, lambda m: m["view"].update(format="1")), 0, "view.format")
    cannot_miss("a view without the hints setting", mutated(honest, lambda m: m["view"].pop("hintsAllowed")), 0, "'hintsAllowed'")
    cannot_miss("a hints setting that is a string", mutated(honest, lambda m: m["view"].update(hintsAllowed="true")), 0, "view.hintsAllowed")
    cannot_miss("a view without the rules", mutated(honest, lambda m: m["view"].pop("rules")), 0, "'rules'")
    cannot_miss("rules without their hash", mutated(honest, lambda m: m["view"]["rules"].pop("hash")), 0, "'hash'")
    cannot_miss("a rules name that is a number", mutated(honest, lambda m: m["view"]["rules"].update(name=1)), 0, "view.rules.name")
    cannot_miss("the values of the rules", mutated(honest, lambda m: m["view"]["rules"].update(limit=500)), 0, "'limit'")
    kong = {"kind": "kong", "tiles": ["1p"] * 4, "concealed": True, "from": None, "fromDiscard": False, "claimed": None}

    def riichi(message: dict[str, Any]) -> None:
        message["view"].update(doraIndicators=["7p"], furiten=False, honba=1, tableStakes=2)
        for entry in message["view"]["seats"]:
            entry["shownKongs"] = []
        message["view"]["seats"][1].update(concealedKongs=1, shownKongs=[dict(kong)])
        message["actions"] = [{"type": "claim", "claim": "pung", "red": True}]

    ruled = mutated(honest, riichi)
    check(not judged(ruled, 0), f"the judge refuses an honest view under more rules: {judged(ruled, 0)}")
    cannot_miss("a furiten that is text", mutated(ruled, lambda m: m["view"].update(furiten="no")), 0, "view.furiten")
    cannot_miss("an indicator that is no tile text", mutated(ruled, lambda m: m["view"].update(doraIndicators=[1])), 0, "view.doraIndicators")
    cannot_miss("a honba that is text", mutated(ruled, lambda m: m["view"].update(honba="1")), 0, "view.honba")
    cannot_miss("stakes that are text", mutated(ruled, lambda m: m["view"].update(tableStakes="2")), 0, "view.tableStakes")
    cannot_miss("a red that is text", mutated(ruled, lambda m: m["actions"][0].update(red="yes")), 0, "message.actions[].red")
    cannot_miss("an open meld among the shown kongs", mutated(ruled, lambda m: m["view"]["seats"][1]["shownKongs"][0].update(concealed=False)), 0, "no concealed kong")
    cannot_miss("more shown kongs than counted", mutated(ruled, lambda m: m["view"]["seats"][1].update(concealedKongs=0)), 0, "shownKongs")
    ruled_over = mutated(over, lambda m: m["view"]["result"].update(alsoWon=[2], draw="exhaustive", nagashi=[False] * SEAT_COUNT, stakesLeft=1,
                                                                    uraIndicators=["3m"], voidedStake=1, waiting=[True] * SEAT_COUNT))
    check(not judged(ruled_over, 0), f"the judge refuses an honest result under more rules: {judged(ruled_over, 0)}")
    cannot_miss("a furiten after the hand", mutated(over, lambda m: m["view"].update(furiten=True)), 0, "view.furiten")
    cannot_miss("a further winner that is text", mutated(ruled_over, lambda m: m["view"]["result"].update(alsoWon=["2"])), 0, "view.result.alsoWon")
    cannot_miss("waiting seats of three", mutated(ruled_over, lambda m: m["view"]["result"].update(waiting=[True] * 3)), 0, "view.result.waiting")
    cannot_miss("a voided seat that is text", mutated(ruled_over, lambda m: m["view"]["result"].update(voidedStake="1")), 0, "view.result.voidedStake")
    timed = mutated(honest, lambda m: m.update(timeLeftMs=0))
    check(not judged(timed, 0), f"the judge refuses an honest view with the time left: {judged(timed, 0)}")
    cannot_miss("a turn time for a seat with nothing to do", mutated(timed, lambda m: m.update(actions=[])), 0, "nothing to do")
    cannot_miss("a turn time that is text", mutated(timed, lambda m: m.update(timeLeftMs="100")), 0, "message.timeLeftMs")
    cannot_miss("a turn time below zero", mutated(timed, lambda m: m.update(timeLeftMs=-1)), 0, "message.timeLeftMs")
    lobby = {"v": 1, "type": "lobby", "room": "A", "game": GAME, "phase": "lobby", "host": 0, "seats": [], "turnLimitMs": 30000}
    check(not judged(lobby, 0), f"the judge refuses an honest lobby of a limited room: {judged(lobby, 0)}")
    cannot_miss("a turn limit of 0", mutated(lobby, lambda m: m.update(turnLimitMs=0)), 0, "lobby.turnLimitMs")
    cannot_miss("a view of another seat", honest, 1, "seat of the client")
    cannot_miss("a result while the hand is played", mutated(honest, lambda m: m["view"].update(result=sample_result())), 0, "view.result")
    cannot_miss("a result that is not four hands", mutated(over, lambda m: m["view"]["result"].update(seats=[])), 0, "view.result.seats")
    cannot_miss("an extra key in the result", mutated(over, lambda m: m["view"]["result"].update(extra=1)), 0, "'extra'")
    cannot_miss("a hand list that is not tiles in the result", mutated(over, lambda m: m["view"]["result"]["seats"][1].update(concealed=5)), 0, "concealed")
    cannot_miss("a tile list in a joined", '{"v":1,"type":"joined","room":"A","player":1,"token":"x","seat":0,"host":true,"hand":["1p"]}', 0, "'hand'")
    cannot_miss("an option the game does not make public", '{"v":1,"type":"lobby","room":"A","game":"mahjong","phase":"lobby","host":0,"seats":[],"options":{"seed":1}}', 0, "'seed'")
    cannot_miss("a public option that is text", '{"v":1,"type":"lobby","room":"A","game":"mahjong","phase":"lobby","host":0,"seats":[],"options":{"hands":"8"}}', 0, "lobby.options.hands")
    cannot_miss("a tile list in a lobby", '{"v":1,"type":"lobby","room":"A","game":"mahjong","phase":"playing","host":0,"seats":[],"hands":[]}', 0, "'hands'")
    cannot_miss("a tile list in an error", '{"v":1,"type":"error","code":"x","message":"y","hand":["1p"]}', 0, "'hand'")
    cannot_miss("a tile list in a pong", '{"v":1,"type":"pong","hand":["1p"]}', 0, "'hand'")
    cannot_miss("a text that is not JSON", "not json", 0, "not a JSON object")
    cannot_miss("a type the protocol does not send", '{"v":1,"type":"cheat"}', 0, "'cheat'")
    check(not judged('{"v":1,"type":"pong"}', 0), "the judge refuses an honest pong")

    signed = {"v": 1, "type": "joined", "room": "A", "player": 1, "token": "x", "seat": 0, "host": True, "account": True}
    check(not judged(signed, 0), f"the judge refuses an honest joined with an account: {judged(signed, 0)}")
    cannot_miss("an account flag that is false", mutated(signed, lambda m: m.update(account=False)), 0, "joined.account")
    cannot_miss("an account id in a joined", mutated(signed, lambda m: m.update(account=TEST_ACCOUNTS[0])), 0, "test account")
    rated = mutated(lobby, lambda m: m.update(seats=[{"seat": 0, "kind": "human", "name": "Ann", "connected": True, "account": True, "number": 1524}]))
    check(not judged(rated, 0), f"the judge refuses an honest lobby of a rated seat: {judged(rated, 0)}")
    cannot_miss("a number that is text", mutated(rated, lambda m: m["seats"][0].update(number="1524")), 0, "lobby.seats[].number")
    cannot_miss("a computer with a number", mutated(rated, lambda m: m["seats"][0].update(kind="computer")), 0, "no human")
    record = {"v": 1, "type": "record", "game": GAME, "number": 1508, "data": {"format": RECORD_FORMAT, "last": {"change": 8, "scores": [2000] * SEAT_COUNT}, "matchHalves": 1, "matches": 1, "rating": 1508}}
    check(not judged(record, 0), f"the judge refuses an honest record: {judged(record, 0)}")
    check(not judged('{"v":1,"type":"record","game":"mahjong"}', -1), "the judge refuses an honest record of nothing")
    cannot_miss("another key in a record", mutated(record, lambda m: m["data"].update(history=[])), 0, "'history'")
    cannot_miss("a name in the last match", mutated(record, lambda m: m["data"]["last"].update(names=[])), 0, "'names'")
    retired = mutated(record, lambda m: (m["data"].update(format=RETIRED_RECORD_FORMAT), m["data"].pop("matchHalves")))
    check(not judged(retired, 0), f"the judge refuses an honest record of the retired format: {judged(retired, 0)}")
    cannot_miss("a record of another format", mutated(record, lambda m: m["data"].update(format=3)), 0, "record.data.format")
    cannot_miss("a record of the new format without its halves", mutated(record, lambda m: m["data"].pop("matchHalves")), 0, "record.data.matchHalves")
    cannot_miss("a retired record with halves", mutated(record, lambda m: m["data"].update(format=RETIRED_RECORD_FORMAT)), 0, "record.data.matchHalves")
    cannot_miss("a number that is not the rating", mutated(record, lambda m: m.update(number=1500)), 0, "record.number")
    cannot_miss("a number without data", mutated(record, lambda m: m.pop("data")), 0, "without the other")
    cannot_miss("scores of three", mutated(record, lambda m: m["data"]["last"].update(scores=[1, 2, 3])), 0, "record.data.last.scores")
    check(not judged('{"v":1,"type":"account_deleted"}', -1), "the judge refuses an honest account_deleted")
    cannot_miss("an id in account_deleted", '{"v":1,"type":"account_deleted","account":"x"}', -1, "'account'")
    cannot_miss("a ticket in an error", '{"v":1,"type":"error","code":"bad_ticket","message":"bt1.abc.def"}', -1, "holds a ticket")
    cannot_miss("a ticket in a text that is no object", '["bt1.abc.def"]', -1, "holds a ticket")
    cannot_miss("a ticket in an object without a type", '{"v":1,"message":"bt1.abc.def"}', -1, "holds a ticket")


# ---------------------------------------------------------------------------------------------------------------------------------
# The scenarios
# ---------------------------------------------------------------------------------------------------------------------------------

def make_player_class(smoke: Any) -> type:
    class MahjongHuman(smoke.Human):
        """A player on its own socket: judges every text it receives, plays the first listed action, and remembers the end of a hand."""

        def __init__(self, port: int):
            super().__init__(port)
            self.texts = 0
            self.offences: Offences = []
            self.saw_hand_over = False
            self.result_kind = ""

        def _take(self, text: str) -> None:
            # Judged with the seat from `joined`, before the view can say another one
            self.texts += 1
            self.offences += judge_room_message(text, self.seat)
            super()._take(text)
            message = self.messages[-1]
            state = message.get("view") if message.get("type") == "view" else None
            if state and state.get("phase") == PHASE_HAND_OVER:
                self.saw_hand_over = True
                self.result_kind = state["result"]["kind"]

        def state(self) -> dict[str, Any]:
            return self.view["view"] if self.view else {}

        def phase(self) -> str:
            return self.state().get("phase", "")

    return MahjongHuman


class Deadline:
    """The end of the whole script, taken at the start of `main()`; every wait is cut to what is left of it."""

    end = float("inf")

    @classmethod
    def start(cls, seconds: float) -> None:
        cls.end = time.monotonic() + seconds

    @classmethod
    def wait_limit(cls) -> float:
        """The limit of one wait of a hand: `HAND_LIMIT_SECONDS`, or less when the script's deadline comes sooner. 0 when it has passed,
        so the wait fails at once with its own name."""
        return max(0.0, min(HAND_LIMIT_SECONDS, cls.end - time.monotonic()))


def open_table(smoke: Any, player: type, port: int, people: int, options: dict[str, Any] = GAME_OPTIONS, turn_limit_ms: int | None = None) -> list[Any]:
    """The host creates the room (with @p options, and asking for @p turn_limit_ms when given) and `people - 1` guests join by its code;
    the host has not started it."""
    host = player(port)
    asked = {} if turn_limit_ms is None else {"turnLimitMs": turn_limit_ms}
    host.send({"type": "create_room", "game": GAME, "name": "Host", "options": options, **asked})
    host.wait_for("joined")
    host.wait_for("lobby")
    table = [host]
    for index in range(1, people):
        guest = player(port)
        guest.send({"type": "join_room", "code": host.room, "name": f"Guest{index}"})
        guest.wait_for("joined")
        guest.wait_for("lobby")
        table.append(guest)
    return table


def play(smoke: Any, humans: list[Any], done: Callable[[], bool], what: str) -> None:
    def step() -> None:
        for human in humans:
            human.poll()
            human.act_if_its_turn()

    smoke.run_until(done, step, what, Deadline.wait_limit())


def check_clean(smoke: Any, humans: list[Any]) -> None:
    """No error but a late answer in a claim window, and not one offence of the judge on any text of any client."""
    for human in humans:
        errors = [message for message in human.messages if message.get("type") == "error" and message.get("code") != STALE_ACTION]
        if errors:
            raise smoke.SmokeFailure(f"the server answered an error: {errors[0]}")
        smoke.check(human.texts > 0, f"seat {human.seat} received nothing to judge")
        smoke.check(not human.offences, f"seat {human.seat}: the judge found {human.offences[:5]}")


def check_hints_setting(smoke: Any, humans: list[Any], allowed: bool) -> None:
    """Every seat's last view carries the host's choice, whatever the seat."""
    for human in humans:
        smoke.check(human.state().get("hintsAllowed") is allowed, f"seat {human.seat}: hintsAllowed is {human.state().get('hintsAllowed')}, the host chose {allowed}")


def check_rules(smoke: Any, humans: list[Any], name: str) -> None:
    """Every seat's last view names the preset the room was made with, with one hash for all of them."""
    for human in humans:
        rules = human.state().get("rules", {})
        smoke.check(rules.get("name") == name, f"seat {human.seat}: the rules are {rules.get('name')}, the room was made with {name}")
        smoke.check(rules == humans[0].state()["rules"], f"seat {human.seat}: the rules {rules} differ from another seat's")


def check_lobby_rules(smoke: Any, humans: list[Any], code: int) -> None:
    """Every person was told the code of the room's preset in the lobby."""
    for human in humans:
        said = [message.get("options", {}).get("rulesCode") for message in human.messages if message.get("type") == "lobby"]
        smoke.check(bool(said) and all(value == code for value in said), f"seat {human.seat}: the lobbies say the rules codes {said}, the room's is {code}")


def close_all(humans: list[Any]) -> None:
    for human in humans:
        human.close()


def scenario_hand_and_next(smoke: Any, player: type, port: int) -> None:
    humans = open_table(smoke, player, port, 2, {**GAME_OPTIONS, "hintsAllowed": True})
    humans[0].send({"type": "start"})
    play(smoke, humans, lambda: all(human.saw_hand_over for human in humans), "the hand did not end")
    result_kinds = {human.result_kind for human in humans}
    smoke.check(len(result_kinds) == 1, f"the two people read different results: {result_kinds}")
    # A drawn hand is replayed and does not count; any other counts
    counted = 0 if result_kinds.pop() == RESULT_DRAWN else 1

    def dealt(human: Any) -> bool:
        state = human.state()
        return state.get("phase") == PHASE_PLAYING and state.get("handsPlayed") == counted and human.view["version"] > 0 and human.saw_hand_over

    play(smoke, humans, lambda: all(dealt(human) for human in humans), "the next hand was not dealt after the next_hand of both people")
    for human in humans:
        smoke.check(human.state()["ready"] == [False] * SEAT_COUNT, f"seat {human.seat}: the ready flags were not cleared by the deal")
        smoke.check("result" not in human.state(), f"seat {human.seat}: the new hand still shows a result")
    check_hints_setting(smoke, humans, True)
    check_rules(smoke, humans, CLASSIC_RULES)
    check_clean(smoke, humans)
    close_all(humans)


def scenario_reconnect(smoke: Any, player: type, port: int) -> None:
    host, guest = open_table(smoke, player, port, 2)
    smoke.check(guest.seat == GUEST_SEAT, f"the guest sits at seat {guest.seat}")
    host.send({"type": "start"})

    def guest_may_drop() -> bool:
        return len(guest.state().get("discards", [])) >= GUEST_DROP_DISCARDS and guest.has_actions()

    def step() -> None:
        host.poll()
        host.act_if_its_turn()
        guest.poll()
        if not guest_may_drop():
            guest.act_if_its_turn()

    smoke.run_until(guest_may_drop, step, "the guest never got a turn after the first discards", Deadline.wait_limit())

    # The guest has actions and drops without using them: nothing can move on before a computer takes the seat
    dropped_discards = len(host.state().get("discards", []))
    guest.close()
    dropped_at = len(host.messages)
    smoke.run_until(lambda: any(smoke.shows_away_human(message) for message in host.messages[dropped_at:]), host.poll,
                    "the host was never told that the guest is away", Deadline.wait_limit())
    time.sleep(smoke.RECONNECT_GRACE_MS / 1000.0)
    smoke.run_until(lambda: len(host.state().get("discards", [])) > dropped_discards or host.saw_hand_over,
                    lambda: (host.poll(), host.act_if_its_turn()), "no computer took the seat after the grace", Deadline.wait_limit())

    back = player(port)
    back.send({"type": "join_room", "code": guest.room, "token": guest.token})
    back.wait_for("view")
    kinds = [message["type"] for message in back.messages[:3]]
    smoke.check(kinds == ["joined", "lobby", "view"], f"the returning human got {[m['type'] for m in back.messages]}")
    smoke.check(back.seat == GUEST_SEAT, f"the human came back to seat {back.seat}")
    play(smoke, [host, back], lambda: host.saw_hand_over and back.saw_hand_over, "the returned human did not play on to the end of the hand")
    check_clean(smoke, [host, guest, back])
    close_all([host, guest, back])


def scenario_four_people(smoke: Any, player: type, port: int) -> None:
    humans = open_table(smoke, player, port, SEAT_COUNT, {**GAME_OPTIONS, "rules": VARIANT_RULES, "rulesCode": VARIANT_RULES_CODE})
    humans[0].send({"type": "start"})
    play(smoke, humans, lambda: all(human.saw_hand_over for human in humans), "the hand of four people did not end")
    check_hints_setting(smoke, humans, False)
    check_rules(smoke, humans, VARIANT_RULES)
    check_lobby_rules(smoke, humans, VARIANT_RULES_CODE)
    for human in humans:
        result = human.state()["result"] if human.phase() == PHASE_HAND_OVER else None
        if result is not None:
            smoke.check(len(result["seats"]) == SEAT_COUNT, f"seat {human.seat}: the end of the hand shows {len(result['seats'])} hands")
    check_clean(smoke, humans)
    close_all(humans)


def scenario_turn_limit(smoke: Any, player: type, port: int) -> None:
    host, guest = open_table(smoke, player, port, 2, turn_limit_ms=ROOM_TURN_LIMIT_MS)
    started = time.monotonic()
    host.send({"type": "start"})

    # The host never acts: its turns and its next_hand are made for it, one move each time its time is over
    def step() -> None:
        host.poll()
        guest.poll()
        guest.act_if_its_turn()

    def dealt_again(human: Any) -> bool:
        return human.saw_hand_over and human.phase() == PHASE_PLAYING

    smoke.run_until(lambda: dealt_again(host) and dealt_again(guest), step, "the silent host held the table", Deadline.wait_limit())
    elapsed = time.monotonic() - started
    smoke.check(elapsed >= ROOM_TURN_LIMIT_MS / 1000.0, f"the hand moved on after {elapsed:.2f} s, before the host's time was over")
    for human in (host, guest):
        views = [message for message in human.messages if message.get("type") == "view" and message["actions"]]
        smoke.check(bool(views), f"seat {human.seat} never had to act")
        left = [message.get("timeLeftMs") for message in views]
        smoke.check(all(is_int(value) and 0 <= value <= ROOM_TURN_LIMIT_MS for value in left), f"seat {human.seat} had to act and was told {left} of {ROOM_TURN_LIMIT_MS} ms")
        lobbies = [message for message in human.messages if message.get("type") == "lobby"]
        smoke.check(bool(lobbies) and all(message.get("turnLimitMs") == ROOM_TURN_LIMIT_MS for message in lobbies), f"seat {human.seat}: the lobbies do not carry the limit: {lobbies}")
        member = lobbies[-1]["seats"][host.seat]
        smoke.check(member.get("kind") == "human" and member.get("connected") is True, f"the silent host lost the seat: {lobbies[-1]}")
    check_clean(smoke, [host, guest])
    close_all([host, guest])


def rate_a_leaver(smoke: Any, player: type, port: int, account: str) -> None:
    """A signed-in host starts a room and leaves it: the record read afterwards holds the match, and their next room shows its number."""
    host = player(port)
    host.send({"type": "create_room", "game": GAME, "name": "Host", "options": GAME_OPTIONS, "ticket": smoke.make_ticket(account)})
    smoke.check(host.wait_for("joined").get("account") is True, "the `joined` of a host with a ticket does not say `account`")
    host.wait_for("lobby")
    host.send({"type": "start"})
    host.wait_for("view")
    host.send({"type": "leave"})
    host.wait_for("left")
    # The storage runs its requests in order, so this read comes after the write of the match that the leave settled
    record = smoke.exchange(host, {"type": "get_record", "game": GAME, "ticket": smoke.make_ticket(account)})
    smoke.check(record.get("type") == "record" and record.get("data", {}).get("matches") == 1, f"the record after a left match is {record}")
    rating = record.get("number")
    smoke.check(is_int(rating) and rating < START_RATING, f"who left a match has the rating {rating}")

    host.send({"type": "create_room", "game": GAME, "name": "Host", "options": GAME_OPTIONS, "ticket": smoke.make_ticket(account)})
    host.wait_for("joined")
    # The number is read from the storage after the member is in, so a later lobby may bring it
    smoke.run_until(lambda: smoke.human_numbers(host) == [rating], host.poll, "no lobby of the next room shows the rating")
    check_clean(smoke, [host])
    host.close()


def scenario_rating(smoke: Any, player: type, exe: Path) -> bool:
    """False when the server's build has no SQLite, so there is nothing to run."""
    with tempfile.TemporaryDirectory(ignore_cleanup_errors=True) as folder:
        environment = {smoke.TICKET_SECRET_VARIABLE: smoke.SMOKE_TICKET_SECRET, smoke.DATABASE_VARIABLE: f"sqlite:{Path(folder) / 'ratings.db'}"}
        try:
            with smoke.RoomServer(exe, [], environment) as server:
                rate_a_leaver(smoke, player, server.port, TEST_ACCOUNTS[0])
        except smoke.ServerExitedEarly as refused:
            if smoke.NO_SQLITE_REFUSAL in refused.output:
                return False
            raise
    return True


def scenario_riichi(smoke: Any, player: type, port: int) -> None:
    humans = open_table(smoke, player, port, 2, RIICHI_OPTIONS)
    humans[0].send({"type": "start"})
    play(smoke, humans, lambda: all(human.saw_hand_over for human in humans), "the riichi hand did not end")
    # A repeated dealer's hand does not count, so `handsPlayed` does not tell the next deal
    play(smoke, humans, lambda: all(human.phase() == PHASE_PLAYING for human in humans), "the next riichi hand was not dealt")
    check_rules(smoke, humans, RIICHI_RULES)
    check_lobby_rules(smoke, humans, RIICHI_RULES_CODE)
    check_clean(smoke, humans)
    close_all(humans)


def main() -> int:
    parser = argparse.ArgumentParser(description="Smoke test of BagiMahjongServer")
    parser.add_argument("--exe", required=True, help="the built BagiMahjongServer")
    args = parser.parse_args()
    exe = Path(args.exe).resolve()
    if not exe.exists():
        print(f"SKIPPED: {exe} does not exist (build the target BagiMahjongServer first)")
        return EXIT_SKIPPED
    if not ENGINE_SMOKE.exists():
        print(f"FAILED: {ENGINE_SMOKE} does not exist (BAGI_ENGINE_DIR={ENGINE_DIR})")
        return EXIT_FAILED

    Deadline.start(SCRIPT_DEADLINE_SECONDS)
    smoke = load_engine_smoke()
    player = make_player_class(smoke)
    scenarios: list[tuple[str, Callable[[Any, type, int], None], list[str]]] = [
        ("hand and next hand", scenario_hand_and_next, []),
        ("reconnect", scenario_reconnect, []),
        ("four people", scenario_four_people, []),
        ("riichi", scenario_riichi, []),
        ("turn limit", scenario_turn_limit, ["--min-host-turn-limit-ms", str(MIN_HOST_TURN_LIMIT_MS)]),
    ]
    try:
        self_check_judge(smoke)
        print("PASSED: the judge catches what it is meant to")
        for name, scenario, server_args in scenarios:
            started = time.monotonic()
            with smoke.RoomServer(exe, server_args) as server:
                scenario(smoke, player, server.port)
            print(f"PASSED: {name} ({time.monotonic() - started:.1f} s)")
        started = time.monotonic()
        if scenario_rating(smoke, player, exe):
            print(f"PASSED: rating ({time.monotonic() - started:.1f} s)")
        else:
            print("SKIPPED: rating (this build of the server has no SQLite)")
    except (smoke.SmokeFailure, smoke.ConnectionClosed, smoke.HandshakeError, TimeoutError) as failure:
        print(f"FAILED: {failure}")
        return EXIT_FAILED
    return EXIT_PASSED


if __name__ == "__main__":
    sys.exit(main())
