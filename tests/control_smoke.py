#!/usr/bin/env python3
"""Smoke test of the control API of Mahjong: starts BagiMahjong with --control and plays over WebSocket.

    python3 tests/control_smoke.py --exe build/macos-debug/bin/BagiMahjong

The game is started twice, once on the real clock and once with --manual-clock (game time moves only on `step`), headless (no window).
On the real clock every request waits for a frame, and a frame is slow in Debug (the SDL software renderer), so that run plays only a short
scenario of a running game: the push of a state change after an action, a `step` as a wait for frames, clicks on screens whose show ended by
wall time (on the way to the pages of the rules and out of them) and a screenshot of the table.
On the manual clock, where a request without a `step` draws no frame, the run plays the methods of the control API, one whole hand chosen at
random among `list_actions` and a match of eight hands between four computers driven by `next_hand` alone; `set_state` (a robbing window, the last hand, a log prefix, bad requests); then the scene: the UI tree (the HUD, the seat choice closed by a reset,
the score table of a finished hand and the standings of a finished match, shown and hidden by the game), the pages of the rules, a screenshot
of the table and the screenshots of two seeds. Then the games are started again on the same save folder (a real restart: the previous game
quits first) to see the match saved by one come back in the next with `Continue`, a finished match not offered, and a broken save ignored.
The save folder of the run is new, so a game that shows `Setup` offers the tutorial over it (tests/tutorial_smoke.py plays it): a restart
that clicks there skips the offer first.
The helpers are the engine's (tools/control/tests/smoke.py).
Exit code: 0 passed, 1 failed, 77 skipped (the executable does not exist; ctest reads 77 as "skipped").
"""

import json
import os
import random
import shutil
import sys
import tempfile
import time
from pathlib import Path
from typing import Any

ENGINE_DIR = Path(os.environ.get("BAGI_ENGINE_DIR") or Path(__file__).resolve().parents[1] / "engine")
sys.path.insert(0, str(ENGINE_DIR / "tools" / "control" / "tests"))

from smoke import (  # noqa: E402
    SmokeFailure,
    approx,
    check,
    check_state_push,
    expect_error,
    find_ui_element,
    receive_response,
    run_smoke,
    take_screenshot,
)
from bagi_control_client import BagiControlClient  # noqa: E402

SEED = 1
SHORT_MATCH_HANDS = 8
SEAT_COUNT = 4
STARTING_SCORE = 2000
STEP_LIMIT_PER_HAND = 2000  # a hand has far fewer decisions of one person
HAND_LIMIT_PER_MATCH = 100  # 8 counted hands; a drawn hand is dealt again
TABLE_COLORS = 500  # a table of 150 tiles with antialiased marks and text shows thousands; flat felt, or felt and plain boxes, far fewer
SCENE_CANVASES = {"Hints", "HintsButton", "Actions", "ActionsCompact", "Hud", "SeatPlates", "CenterPanel", "HudMenu", "Handoff", "HandOver", "HandOverAction", "MatchOver", "Home", "Setup", "Rules", "RulesAction"}
COMING_AND_GOING_SCREENS = ("Home", "Setup", "Handoff", "HandOver", "HandOverAction", "MatchOver", "Rules", "RulesAction")
HAND_OVER_SCREENS = {"HandOver", "HandOverAction"}  # the score table and its Next hand button are shown together
RULES_SCREENS = {"Rules", "RulesAction"}  # the pages of the rules and their bar are shown together
SETTLE_FRAMES = 2  # frames after a change of the game before the canvases show it
# A screen that opens takes no click while it shows (kMotionShowSeconds, 0.18 s, `src/Mahjong/Table/UiPalette.h`): `let_motion_finish` moves the game clock past it
MOTION_FRAME_SECONDS = 0.25  # one frame of the longest time the engine allows (Time::kMaxFrameTime), exact in binary, past the show
MOTION_WAIT_SECONDS = 0.3  # the real clock: game time is wall time, `step` waits for frames only and ignores `dt`
IDLE_CHECK_SECONDS = 0.3  # how long the manual clock is watched not moving
# The score table of a hand the table saw being won waits kWinHoldSeconds (`src/Mahjong/Table/UiPalette.h`) of game time at the normal speed: this is past it
WIN_HOLD_WAIT_SECONDS = 2.0
DEFAULT_STEP_SECONDS = 1.0 / 60.0
EASY_LEVEL = 1    # the levels are 1..8 (ComputerLevel.h), in even steps; the weakest is 1
DEFAULT_LEVEL = 3  # and a match nobody chose a level for is at level 3
STATE_KEYS = {"phase", "seat", "seatWind", "roundWind", "east", "level", "levels", "hand", "turn", "seats", "discards", "wall", "handsPlayed", "handsTotal", "version", "rules"}
TURN_KEYS = {"phase", "current", "pendingTile", "yourTurn"}
SEAT_KEYS = {"kind", "wind", "score", "concealedCount", "melds", "concealedKongs", "bonus", "discardCount", "calling"}
RESULT_KEYS = {"kind", "winner", "winningTile", "source", "from", "loose", "lastLiveTile", "seats", "scores", "deltas"}
RESULT_SEAT_KEYS = {"concealed", "melds", "bonus", "breakdown"}
BREAKDOWN_KEYS = {"won", "lines", "points", "doubles", "raw", "score", "limitHand"}
# The playable tiles in the order of their ids: dots, bamboo, characters, winds, dragons
ALL_TILES = [f"{rank}{suit}" for suit in "psm" for rank in range(1, 10)] + ["Ew", "Sw", "Ww", "Nw", "Rd", "Wd", "Gd"]


class RealClock:
    """Set by the real-clock scenario while it plays: a call to ask the game would cost a frame, so the helpers are told."""

    running = False


def get_state(client: BagiControlClient) -> dict[str, Any]:
    return client.call("get_state")["state"]


def without_version(state: dict[str, Any]) -> dict[str, Any]:
    return {key: value for key, value in state.items() if key != "version"}


def check_keys(found: dict[str, Any], expected: set[str], what: str) -> None:
    check(expected <= set(found), f"{what} lacks the keys {sorted(expected - set(found))}: {sorted(found)}")


def check_state_shape(state: dict[str, Any]) -> None:
    """The state has the keys of the spec, four seats of their own keys, and a hand that is a list of tile names."""
    check_keys(state, STATE_KEYS, "the state")
    check(state["phase"] in ("playing", "hand_over", "match_over"), f"unknown phase {state['phase']}")
    check_keys(state["turn"], TURN_KEYS, "the turn")
    check(len(state["seats"]) == SEAT_COUNT, f"{len(state['seats'])} seats")
    for seat in state["seats"]:
        check_keys(seat, SEAT_KEYS, "a seat")
    check(all(tile in ALL_TILES for tile in state["hand"]), f"unknown tiles in the hand {state['hand']}")
    check(state["hand"] == sorted(state["hand"], key=tile_order), f"the hand is not sorted: {state['hand']}")
    if state["phase"] == "playing":
        check("result" not in state, "a result while the hand is played")
    else:
        result = state["result"]
        check_keys(result, RESULT_KEYS, "the result")
        check(len(result["seats"]) == SEAT_COUNT, "the result has not four hands")
        for seat in result["seats"]:
            check_keys(seat, RESULT_SEAT_KEYS, "a hand of the result")
            check_keys(seat["breakdown"], BREAKDOWN_KEYS, "a breakdown")


def tile_order(tile: str) -> int:
    """The position of a tile in the order of the tile ids (suits, winds, dragons), the order of `hand`."""
    return ALL_TILES.index(tile) if tile in ALL_TILES else len(ALL_TILES)


def play_one_hand(client: BagiControlClient, rng: random.Random) -> dict[str, Any]:
    """Chooses at random among `list_actions` for the person seat until the hand is over; returns the state then."""
    for _ in range(STEP_LIMIT_PER_HAND):
        state = get_state(client)
        if state["phase"] != "playing":
            return state
        actions = client.call("list_actions")["actions"]
        check(len(actions) > 0, f"the person has to act but has no action: {state['turn']}")
        check(state["turn"]["yourTurn"] is True, "actions are listed but it is not the turn of the seat")
        outcome = client.call("perform_action", rng.choice(actions))
        check(outcome["outcome"]["phase"] in ("playing", "hand_over", "match_over"), f"unknown phase in {outcome}")
    raise SmokeFailure(f"the hand did not end in {STEP_LIMIT_PER_HAND} actions")


def check_hand_over(client: BagiControlClient, state: dict[str, Any]) -> None:
    """A finished hand shows all four hands; `next_hand` is the only action and settles it."""
    check_state_shape(state)
    result = state["result"]
    check(state["phase"] == "hand_over", f"expected hand_over, got {state['phase']}")
    check(result["kind"] in ("win", "drawn"), f"unknown result {result['kind']}")
    check(sum(result["deltas"]) == 0, f"the payments do not add up to zero: {result['deltas']}")
    check(all(score % 10 == 0 for score in result["scores"]), f"a score is not a multiple of 10: {result['scores']}")
    check(all(len(seat["concealed"]) > 0 or seat["melds"] for seat in result["seats"]), "a hand of the result is empty")
    check(client.call("list_actions")["actions"] == [{"type": "next_hand"}], "next_hand is not the only action when the hand is over")
    expect_error("illegal_action", lambda: client.call("perform_action", {"type": "pass"}), "a pass when the hand is over")

    version = client.call("get_state")["version"]
    outcome = client.call("perform_action", {"type": "next_hand"})
    settlement = outcome["outcome"]["settlement"]
    check(settlement["deltas"] == result["deltas"] and settlement["scores"] == result["scores"], "next_hand settled another hand than the result shows")
    check(outcome["version"] > version, "the version did not grow after next_hand")
    expect_error("illegal_action", lambda: client.call("perform_action", {"type": "next_hand"}), "next_hand while a hand is played")


def play_whole_hand(client: BagiControlClient) -> None:
    """One whole hand of a person against computers, chosen at random among the listed actions (a seeded generator: the same hand every run)."""
    client.call("reset", {"seed": SEED, "seats": "PCCC", "hands": SHORT_MATCH_HANDS})
    over = play_one_hand(client, random.Random(SEED))
    check_hand_over(client, over)


def play_mahjong(client: BagiControlClient) -> None:
    """The methods, one whole hand, whole matches, `set_state` and the garbage handling: many requests and no look at the screen,
    for the manual clock, where a request without a `step` draws no frame."""
    pong = client.call("ping")
    check(pong.get("pong") is True and isinstance(pong.get("protocol"), int), f"ping answered {pong}")

    games = client.call("list_games")
    check(games.get("active") is not None, "no game is active")
    check(any(game["name"] == "Mahjong" and game["controllable"] for game in games["games"]), f"Mahjong is not a controllable game in {games}")

    # The same seed, seats and hands have to give the same table (the game may have been started with a computer East: reset first)
    options = {"seed": SEED, "seats": "PCCC", "hands": SHORT_MATCH_HANDS}
    client.call("reset", options)
    first = without_version(get_state(client))
    client.call("reset", options)
    snapshot = client.call("get_state")
    check(without_version(snapshot["state"]) == first, "the same seed gave two different tables")
    state = snapshot["state"]
    check_state_shape(state)
    check(state["phase"] == "playing", f"a fresh match is {state['phase']}")
    check(state["handsTotal"] == SHORT_MATCH_HANDS and state["handsPlayed"] == 0, f"unexpected match counts {state}")
    check(state["seat"] == 0 and [seat["kind"] for seat in state["seats"]] == ["person", "computer", "computer", "computer"], "the seats are not PCCC")
    check(all(seat["score"] == STARTING_SCORE for seat in state["seats"]), "the scores do not start at 2000")
    check(len(state["hand"]) in (13, 14), f"the person holds {len(state['hand'])} tiles")
    check(state["seats"][0]["concealedCount"] == len(state["hand"]), "concealedCount disagrees with the hand")
    version = snapshot["version"]

    actions = client.call("list_actions")["actions"]
    check(len(actions) > 0, "the person has no legal action at the start")
    outcome = client.call("perform_action", actions[0])
    check(outcome["version"] > version, "the state version did not grow after an action")
    check(client.call("get_state")["version"] == outcome["version"], "get_state disagrees with perform_action about the version")

    # An action that is not legal changes nothing; a malformed one is another error
    state = get_state(client)
    version = client.call("get_state")["version"]
    check(state["phase"] == "playing", f"the match is {state['phase']} after one action")
    foreign = next(tile for tile in ALL_TILES if tile not in state["hand"])
    expect_error("illegal_action", lambda: client.call("perform_action", {"type": "discard", "tile": foreign}), "a discard of a tile the seat does not hold")
    expect_error("illegal_action", lambda: client.call("perform_action", {"type": "next_hand"}), "next_hand while a hand is played")
    for bad in ({}, {"type": "no_such_action"}, {"type": "discard"}, {"type": "discard", "tile": "zz"}, {"type": "discard", "tile": 5}):
        expect_error("invalid_params", lambda bad=bad: client.call("perform_action", bad), f"the malformed action {bad}")
    expect_error("invalid_params", lambda: client.call("reset", {"seats": "PCC"}), "a table of three seats")
    check(client.call("get_state")["version"] == version, "a refused action changed the state")

    expect_error("unknown_method", lambda: client.call("no_such_method"), "an unknown method")

    # What is not a request is answered, and the connection stays usable
    client.send_text("this is not json")
    reply = receive_response(client)
    check(reply.get("ok") is False and reply["error"]["code"] == "parse_error", f"garbage was answered with {reply}")
    check(reply.get("id") is None, "a request that cannot be parsed has no id to answer with")
    check(client.call("ping").get("pong") is True, "the connection broke after garbage")

    play_whole_hand(client)

    # A whole match of computers: next_hand is the only call, the points stay 4 x 2000
    client.call("reset", {"seed": SEED, "seats": "CCCC", "hands": SHORT_MATCH_HANDS})
    for _ in range(HAND_LIMIT_PER_MATCH):
        state = get_state(client)
        check_state_shape(state)
        check(state["seat"] is None and state["hand"] == [], "a table without a person shows a hand")
        check(sum(seat["score"] for seat in state["seats"]) == SEAT_COUNT * STARTING_SCORE, "the points of the table do not add up")
        if state["phase"] == "match_over":
            break
        check(state["phase"] == "hand_over", f"a table of computers is {state['phase']} after a reset or a next_hand")
        client.call("perform_action", {"type": "next_hand"})
    else:
        raise SmokeFailure(f"the match did not end in {HAND_LIMIT_PER_MATCH} hands")
    check(state["handsPlayed"] == SHORT_MATCH_HANDS, f"{state['handsPlayed']} hands played at the end of the match")
    check(client.call("list_actions")["actions"] == [], "a finished match lists actions")
    expect_error("illegal_action", lambda: client.call("perform_action", {"type": "next_hand"}), "next_hand after the last hand")

    check_level(client)
    check_seat_levels(client)
    check_rules(client)
    check_set_state(client)


HANDOFF_COVER = {"Handoff"}

# `set_state` positions. A tile list is one notation text.
ROBBING_DEAL = {
    "hands": [
        "5p 7p 8p 9p 4s 5s 6s 7s 8s 9s Ww Ww Nw",
        "5p 5p 1m 2m 3m 4m 5m 6m Sw Sw Wd Wd Gd",
        "1p 2p 3p 2m 3m 4m 6s 6s 6s Rd Wd Sw Ww",
        "3p 4p 1s 2s 3s 7m 8m 9m Ew Ew Ew Rd Rd",
    ],
    "live": "1s 9s Nw Gd 5p",
    "east": 0,
}
# Seat 1 pungs the 5p of seat 0, draws the fourth one and upgrades; seat 3 waits on it.
ROBBING_ACTIONS = [
    {"type": "discard", "tile": "5p", "declareCalling": False},
    {"type": "claim", "claim": "pung"},
    {"type": "discard", "tile": "Gd", "declareCalling": False},
    {"type": "discard", "tile": "9s", "declareCalling": False},
    {"type": "discard", "tile": "Nw", "declareCalling": True},
    {"type": "discard", "tile": "Gd", "declareCalling": False},
    {"type": "upgrade_kong", "tile": "5p"},
]
# Seat 0 holds four pungs of honours and wins on its second draw
LIMIT_DEAL = {
    "hands": [
        "Ew Ew Ew Sw Sw Sw Ww Ww Ww Rd Rd Rd Nw",
        "2p 5p 8p 2s 5s 8s 2m 5m 8m 3s 6s 9p 4m",
        "3p 6p 9p 3s 6s 9s 3m 6m 9m 4p 7s 5m 1m",
        "4p 7p 1s 4s 7s 1m 7m 9m 3m 6m 8s 5p 2m",
    ],
    "live": "Gd Wd 1p 9s Nw",
    "east": 0,
}
LIMIT_ACTIONS = [
    {"type": "discard", "tile": "Gd", "declareCalling": True},
    {"type": "discard", "tile": "Wd", "declareCalling": False},
    {"type": "discard", "tile": "1p", "declareCalling": False},
    {"type": "discard", "tile": "9s", "declareCalling": False},
    {"type": "win"},
]
# The log of a short match from ROBBING_DEAL by four people (the control API gives no log): the start with its state, the hand, three actions
LOG_LINES = [
    '{"build":"","event":"start","gameVersion":"","levels":[5,5,5,5],"platform":"unknown","seats":"PPPP","seed":1,"settings":{"flowers":false,"handsPerMatch":8,"limit":500,"replayDrawnHand":true,"startingScore":2000},"state":{"deal":{"east":0,"hands":[["5p","7p","8p","9p","4s","5s","6s","7s","8s","9s","Ww","Ww","Nw"],["5p","5p","1m","2m","3m","4m","5m","6m","Sw","Sw","Wd","Wd","Gd"],["1p","2p","3p","2m","3m","4m","6s","6s","6s","Rd","Wd","Sw","Ww"],["3p","4p","1s","2s","3s","7m","8m","9m","Ew","Ew","Ew","Rd","Rd"]],"live":["1s","9s","Nw","Gd","5p"],"loose":[]},"handsPlayed":0,"scores":[2000,2000,2000,2000]},"version":7}',
    '{"deal":[{"bonus":[],"concealed":["5p","7p","8p","9p","1s","4s","5s","6s","7s","8s","9s","Ww","Ww","Nw"]},{"bonus":[],"concealed":["5p","5p","1m","2m","3m","4m","5m","6m","Sw","Sw","Wd","Wd","Gd"]},{"bonus":[],"concealed":["1p","2p","3p","6s","6s","6s","2m","3m","4m","Sw","Ww","Rd","Wd"]},{"bonus":[],"concealed":["3p","4p","1s","2s","3s","7m","8m","9m","Ew","Ew","Ew","Rd","Rd"]}],"east":0,"event":"hand","number":0,"roundWind":"East","winds":["East","South","West","North"]}',
    '{"action":{"declareCalling":false,"tile":"5p","type":"discard"},"by":"person","event":"action","seat":0}',
    '{"action":{"claim":"pung","type":"claim"},"by":"person","event":"action","seat":1}',
    '{"action":{"declareCalling":false,"tile":"Gd","type":"discard"},"by":"person","event":"action","seat":1}',
]
LOG_TEXT = "\n".join(LOG_LINES) + "\n"
LOG_EVENTS_AT_CLAIM = 4  # the start, the hand, the discard of 5p and the pung: seat 1 has to discard


def check_set_state(client: BagiControlClient) -> None:
    """`set_state` begins a match from a position: a fixed deal (a robbing window reached by the actions of the table, the last hand of a
    match played to its end), or a prefix of a match log. A bad request changes nothing. No frame is stepped here (the manual clock's
    first scenario part counts them): the screens are `check_set_state_screens`."""
    people = {"seats": "PPPP", "settings": {"handsPerMatch": SHORT_MATCH_HANDS}}

    client.call("set_state", {**people, "deal": ROBBING_DEAL})
    state = get_state(client)
    check_state_shape(state)
    check(state["phase"] == "playing" and state["seat"] == 0 and state["handsPlayed"] == 0, f"a set deal is not the first hand of seat 0: {state['phase']}")
    check(state["hand"].count("5p") == 1 and state["handsTotal"] == SHORT_MATCH_HANDS, f"the set deal is not the one asked for: {state['hand']}")
    for action in ROBBING_ACTIONS:
        check(action in client.call("list_actions")["actions"], f"{action} is not listed on the way to the robbing window")
        client.call("perform_action", action)
    state = get_state(client)
    check(state["turn"]["phase"] == "rob_kong" and state["turn"]["pendingTile"] == "5p" and state["seat"] == 3, f"no robbing window for seat 3: {state['turn']}")
    check({"type": "claim", "claim": "mahjong"} in client.call("list_actions")["actions"], "mahjong is not offered in the robbing window")
    client.call("perform_action", {"type": "claim", "claim": "mahjong"})
    result = get_state(client)["result"]
    check(result["winner"] == 3 and result["source"] == "robbed_kong", f"the robbed kong was settled as {result['source']}")

    # The last hand of the match: the hand ends the match
    client.call("set_state", {**people, "deal": LIMIT_DEAL, "handsPlayed": SHORT_MATCH_HANDS - 1, "scores": [100, 200, 300, 400]})
    state = get_state(client)
    check(state["handsPlayed"] == SHORT_MATCH_HANDS - 1 and [seat["score"] for seat in state["seats"]] == [100, 200, 300, 400], "the set counts and scores are not in the state")
    for action in LIMIT_ACTIONS:
        client.call("perform_action", action)
    check(get_state(client)["phase"] == "hand_over", "the winning hand did not end")
    client.call("perform_action", {"type": "next_hand"})
    state = get_state(client)
    check(state["phase"] == "match_over" and state["handsPlayed"] == SHORT_MATCH_HANDS, f"the last hand left the match {state['phase']}")

    # A prefix of a log, cut inside a hand; the match goes on from there
    client.call("set_state", {"log": LOG_TEXT, "until": LOG_EVENTS_AT_CLAIM, "seats": "PPPP"})
    state = get_state(client)
    check(state["phase"] == "playing" and state["seat"] == 1 and state["turn"]["phase"] == "discard", f"the log cut at the pung left {state['phase']} {state['turn']}")
    check(state["seats"][1]["melds"][0]["kind"] == "pung", "the pung of seat 1 is not on the table")
    client.call("perform_action", {"type": "discard", "tile": "Gd", "declareCalling": False})
    check(get_state(client)["seat"] == 2, "the match did not go on after a log prefix")
    client.call("set_state", {"log": LOG_TEXT, "seats": "PPPP"})
    check(get_state(client)["seat"] == 2, "a whole log does not leave the table where the log ends")

    # Bad requests: invalid_params and the state, version included, as it was
    version = client.call("get_state")["version"]
    short_hand = {**ROBBING_DEAL, "hands": [ROBBING_DEAL["hands"][0][:-3]] + ROBBING_DEAL["hands"][1:]}
    fifth_copy = {**ROBBING_DEAL, "live": "5p 5p 5p"}
    bad_requests = [
        {},
        {"deal": ROBBING_DEAL, "log": LOG_TEXT},
        {"deal": short_hand},
        {"deal": fifth_copy},
        {"deal": {**ROBBING_DEAL, "east": 4}},
        {"deal": ROBBING_DEAL, "handsPlayed": -1},
        {"deal": ROBBING_DEAL, "handsPlayed": SHORT_MATCH_HANDS},
        {"deal": ROBBING_DEAL, "scores": [1, 2, 3]},
        {"deal": ROBBING_DEAL, "level": 3, "levels": [1, 2, 3, 4]},
        {"deal": ROBBING_DEAL, "settings": {"handsPerMatch": 10}},
        {"log": LOG_TEXT, "until": 0},
        {"log": LOG_TEXT, "until": len(LOG_LINES) + 1},
        {"log": LOG_TEXT, "scores": [1, 2, 3, 4]},
        {"log": "not a log"},
        {"log": LOG_TEXT.replace('"tile":"5p"', '"tile":"1m"')},
    ]
    for bad in bad_requests:
        expect_error("invalid_params", lambda bad=bad: client.call("set_state", bad), f"set_state {str(bad)[:80]}")
    check(client.call("get_state")["version"] == version, "a refused set_state changed the state")


def check_set_state_screens(client: BagiControlClient) -> None:
    """After `set_state` the seat choice is closed and the table is shown; the end of a set match shows the standings."""
    people = {"seats": "PPPP", "settings": {"handsPerMatch": SHORT_MATCH_HANDS}}
    client.call("set_state", {**people, "deal": ROBBING_DEAL})
    shown, tree = screens_shown(client)
    check(shown <= HANDOFF_COVER, f"a set position shows {sorted(shown)}")  # four people share the screen: the cover of the hot seat may be up
    check_hud(tree, get_state(client))
    client.call("set_state", {"log": LOG_TEXT, "until": LOG_EVENTS_AT_CLAIM, "seats": "PPPP"})
    shown, _ = screens_shown(client)
    check(shown <= HANDOFF_COVER, f"a set log prefix shows {sorted(shown)}")
    client.call("set_state", {**people, "deal": LIMIT_DEAL, "handsPlayed": SHORT_MATCH_HANDS - 1})
    for action in LIMIT_ACTIONS:
        client.call("perform_action", action)
    client.call("perform_action", {"type": "next_hand"})
    shown, _ = screens_shown(client)
    check("MatchOver" in shown and "Setup" not in shown, f"the end of a set match shows {sorted(shown)}")


def check_level(client: BagiControlClient) -> None:
    """The level of the computers (1..8, the default is 3) is a reset option, stays across resets, is in the state, and a bad one changes nothing."""
    check(get_state(client)["level"] == DEFAULT_LEVEL, "the level of a match nobody chose a level for is not the default (3)")
    client.call("reset", {"seed": SEED, "seats": "CCCC", "hands": SHORT_MATCH_HANDS, "level": EASY_LEVEL})
    for _ in range(HAND_LIMIT_PER_MATCH):
        state = get_state(client)
        check(state["level"] == EASY_LEVEL, f"the state says level {state['level']} after a reset with {EASY_LEVEL}")
        check(state["levels"] == [EASY_LEVEL] * SEAT_COUNT, f"the state says levels {state['levels']} after a reset with level {EASY_LEVEL}")
        check(sum(seat["score"] for seat in state["seats"]) == SEAT_COUNT * STARTING_SCORE, "the points of the table do not add up at level 1")
        if state["phase"] == "match_over":
            break
        client.call("perform_action", {"type": "next_hand"})
    else:
        raise SmokeFailure(f"the match at level 1 did not end in {HAND_LIMIT_PER_MATCH} hands")
    check(state["handsPlayed"] == SHORT_MATCH_HANDS, f"{state['handsPlayed']} hands played at the end of the match at level 1")

    # A bad level is invalid_params and changes nothing; a reset without the option keeps the level
    version = client.call("get_state")["version"]
    for bad in ("easy", "normal", "hard", "5", "", 0, 9, 10, 2.5, None):
        expect_error("invalid_params", lambda bad=bad: client.call("reset", {"level": bad}), f"the level {bad!r}")
    check(client.call("get_state")["version"] == version, "a refused reset changed the state")
    client.call("reset", {"seed": SEED, "seats": "CCCC", "hands": SHORT_MATCH_HANDS})
    check(get_state(client)["level"] == EASY_LEVEL, "a reset without a level did not keep the level")
    client.call("reset", {"seed": SEED, "seats": "CCCC", "hands": SHORT_MATCH_HANDS, "level": DEFAULT_LEVEL})
    check(get_state(client)["level"] == DEFAULT_LEVEL, "the level did not go back to the default level")


def check_rules(client: BagiControlClient) -> None:
    """`reset` takes a rule preset by name: the state names it, it stays across resets, and an unknown name changes nothing."""
    client.call("reset", {"seed": SEED, "seats": "PCCC", "hands": SHORT_MATCH_HANDS, "rules": "no-calling"})
    rules = get_state(client)["rules"]
    check(rules["name"] == "no-calling", f"the state says the rules {rules} after a reset with no-calling")
    version = client.call("get_state")["version"]
    expect_error("invalid_params", lambda: client.call("reset", {"rules": "my-house"}), "an unknown rule preset")
    check(client.call("get_state")["version"] == version, "a refused reset changed the state")
    client.call("reset", {"seed": SEED, "seats": "PCCC", "hands": SHORT_MATCH_HANDS})
    check(get_state(client)["rules"] == rules, "a reset without rules did not keep the preset")
    client.call("reset", {"seed": SEED, "seats": "PCCC", "hands": SHORT_MATCH_HANDS, "rules": "classic"})
    check(get_state(client)["rules"]["name"] == "classic", "the rules did not go back to the classic")


def check_seat_levels(client: BagiControlClient) -> None:
    """A level per seat: `levels` is a reset option and in the state (`level` stays, the lowest computer seat's), the match of seats
    at different levels is played to its end, and a bad `levels`, or both keys, is invalid_params and changes nothing."""
    levels = [2, 6, 8, 1]
    client.call("reset", {"seed": SEED, "seats": "CCCC", "hands": SHORT_MATCH_HANDS, "levels": levels})
    for _ in range(HAND_LIMIT_PER_MATCH):
        state = get_state(client)
        check(state["levels"] == levels, f"the state says levels {state['levels']} after a reset with {levels}")
        check(state["level"] == levels[0], f"the state says level {state['level']}, not that of the lowest computer seat {levels[0]}")
        check(sum(seat["score"] for seat in state["seats"]) == SEAT_COUNT * STARTING_SCORE, "the points of the table do not add up at mixed levels")
        if state["phase"] == "match_over":
            break
        client.call("perform_action", {"type": "next_hand"})
    else:
        raise SmokeFailure(f"the match at levels {levels} did not end in {HAND_LIMIT_PER_MATCH} hands")
    check(state["handsPlayed"] == SHORT_MATCH_HANDS, f"{state['handsPlayed']} hands played at the end of the match at mixed levels")

    # Bad `levels` change nothing; a reset without the option keeps them, also with the seats of a person (its level is kept)
    version = client.call("get_state")["version"]
    for bad in ([1, 2, 3], [1, 2, 3, 4, 5], [0, 5, 5, 5], [5, 5, 5, 9], [10, 5, 5, 5], ["5", 5, 5, 5], [2.5, 5, 5, 5], 5, "5555", None):
        expect_error("invalid_params", lambda bad=bad: client.call("reset", {"levels": bad}), f"levels {bad!r}")
    expect_error("invalid_params", lambda: client.call("reset", {"level": 3, "levels": levels}), "level and levels together")
    check(client.call("get_state")["version"] == version, "a refused reset changed the state")
    client.call("reset", {"seed": SEED, "seats": "PCCC", "hands": SHORT_MATCH_HANDS})
    state = get_state(client)
    check(state["levels"] == levels, f"a reset without levels did not keep them: {state['levels']}")
    check(state["level"] == levels[1], f"level {state['level']} with seat 0 a person, not that of seat 1 {levels[1]}")

    # `level` sets all four
    client.call("reset", {"seed": SEED, "seats": "CCCC", "hands": SHORT_MATCH_HANDS, "level": DEFAULT_LEVEL})
    state = get_state(client)
    check(state["levels"] == [DEFAULT_LEVEL] * SEAT_COUNT and state["level"] == DEFAULT_LEVEL, "level did not set all four levels")


def check_state_is_pushed(client: BagiControlClient) -> None:
    """The push that follows an action: the same version and the same state that get_state gives."""
    client.call("reset", {"seed": SEED + 1, "seats": "PCCC", "hands": SHORT_MATCH_HANDS})
    outcome = client.call("perform_action", client.call("list_actions")["actions"][0])
    check_state_push(client, outcome)


def let_motion_finish(client: BagiControlClient) -> None:
    """Gives a screen that has just opened the time to finish its show: one long frame on the manual clock, a wait and a frame on the real one.
    A frame of a screen is slow in Debug (the SDL software renderer) and on the real clock every request takes one: none is spent on what the show does not need."""
    if RealClock.running:
        time.sleep(MOTION_WAIT_SECONDS)
        client.call("step", {"frames": 1})
    else:
        client.call("step", {"frames": 1, "dt": MOTION_FRAME_SECONDS})


def let_win_hold_pass(client: BagiControlClient, over: dict[str, Any]) -> None:
    """On the manual clock, after a hand that ended in a win while the table watched: a frame in which the table sees it, then the game
    time its score table waits."""
    if over["result"]["kind"] != "win":
        return
    client.call("step", {"frames": 1})
    client.call("step", {"frames": round(WIN_HOLD_WAIT_SECONDS / MOTION_FRAME_SECONDS), "dt": MOTION_FRAME_SECONDS})


def screens_shown(client: BagiControlClient) -> tuple[set[str], dict[str, Any]]:
    """Which of the screens that come and go (the modal ones and the Next hand button of the score table) are shown, after a few frames in which the scene reads the game; and the whole UI tree."""
    client.call("step", {"frames": SETTLE_FRAMES})
    let_motion_finish(client)
    tree = client.call("ui_tree")
    check(tree["scene"] == "MahjongScene", f"the active scene is {tree['scene']}")
    canvases = {canvas["node"]: canvas for canvas in tree["canvases"]}
    check(SCENE_CANVASES <= set(canvases), f"the scene lacks the canvases {sorted(SCENE_CANVASES - set(canvases))}: {sorted(canvases)}")
    return {node for node in COMING_AND_GOING_SCREENS if canvases[node]["visible"]}, tree


def check_hud(tree: dict[str, Any], state: dict[str, Any]) -> None:
    """The centre panel says the round and the number of the hand in it and, by screen position (the seat at the bottom is the person's), the wind letter and the score of each seat of the state; the plates say the names."""
    hands_per_round = max(1, state["handsTotal"] // 4)
    hand_in_round = min(state["handsPlayed"], state["handsTotal"] - 1) % hands_per_round + 1
    round_label = find_ui_element(tree, "PanelRound")
    check(round_label is not None and round_label["text"] == f"{state['roundWind']} {hand_in_round}", f"the round label is {round_label}")
    wall_label = find_ui_element(tree, "PanelWall")
    check(wall_label is not None and wall_label["text"] == f"Wall {state['wall']}", f"the wall label is {wall_label}")
    bottom = state["seat"] if state["seat"] is not None else 0
    for position in range(SEAT_COUNT):
        seat = (bottom + position) % SEAT_COUNT
        name = find_ui_element(tree, f"PlateName{position}")
        cell = find_ui_element(tree, f"PanelSeat{position}")
        check(name is not None and f"Seat {seat + 1}" in name["text"], f"the name label of the plate at position {position} is {name}")
        check(cell is not None and cell["text"] == f"{state['seats'][seat]['wind'][0]} {state['seats'][seat]['score']}", f"the panel cell at position {position} (seat {seat}) is {cell}")


def check_bindings(client: BagiControlClient) -> None:
    """The bindings of the game's own config run in the scene, with both machines of the HUD's elements started."""
    sets = client.call("bindings_state")["sets"]
    check(len(sets) == 1 and sets[0]["document"] == "MahjongBindings" and sets[0]["loaded"], f"the scene runs the bindings {sets}")
    started = {machine["id"]: machine["started"] for machine in sets[0]["machines"]}
    check(started == {"moveLine": True, "standings": True}, f"the machines of the bindings are {sets[0]['machines']}")


def check_screens_follow_the_game(client: BagiControlClient, rng: random.Random) -> None:
    """The seat choice is closed by a reset, the score table is shown exactly while a hand is over, the standings while the match is."""
    check_set_state_screens(client)
    client.call("reset", {"seed": SEED, "seats": "PCCC", "hands": SHORT_MATCH_HANDS})
    shown, tree = screens_shown(client)
    check("Setup" not in shown, "the seat choice is still open after a reset")
    check(shown == set(), f"a table in play shows {sorted(shown)}")
    check_hud(tree, get_state(client))
    check_bindings(client)

    # A hand played by the person: the score table appears with the end of the hand and goes with next_hand
    over = play_one_hand(client, rng)
    check(over["phase"] == "hand_over", f"the hand ended in {over['phase']}")
    let_win_hold_pass(client, over)
    shown, tree = screens_shown(client)
    check(shown == HAND_OVER_SCREENS, f"a finished hand shows {sorted(shown)}")
    headline = find_ui_element(tree, "Headline")
    check(headline is not None and headline["text"] != "", "the score table has no headline")
    won = over["result"]["kind"] == "win"
    check(headline["text"].startswith("Seat") if won else headline["text"] == "Drawn hand", f"the headline '{headline['text']}' does not say '{over['result']['kind']}'")
    button = find_ui_element(tree, "NextHand")
    check(button is not None and button["visible"] and button["action"] == "MahjongNextHand", f"the table has no Next hand button: {button}")
    menu = next(canvas for canvas in tree["canvases"] if canvas["node"] == "HudMenu")
    check(not menu["visible"], "the New game button of the HUD is still shown over the score table")
    client.call("perform_action", {"type": "next_hand"})
    shown, _ = screens_shown(client)
    check(shown == set(), f"next_hand left {sorted(shown)} on the screen")

    # The same through the screen: four computers, the click on Next hand
    client.call("reset", {"seed": SEED, "seats": "CCCC", "hands": SHORT_MATCH_HANDS})
    shown, _ = screens_shown(client)
    check(shown == HAND_OVER_SCREENS, f"a hand of computers, over at once, shows {sorted(shown)}")
    over = get_state(client)
    played = over["handsPlayed"]
    drawn = over["result"]["kind"] == "drawn"  # a drawn hand is replayed and does not count: handsPlayed stays
    clicked = client.call("ui_click", {"name": "NextHand"})
    check(clicked["consumed"] and clicked["action"] == "MahjongNextHand", f"the click on Next hand was not taken: {clicked}")
    shown, _ = screens_shown(client)
    check(shown == set(), f"a click on Next hand left {sorted(shown)} on the screen")
    check(get_state(client)["handsPlayed"] >= played + (0 if drawn else 1), "the click on Next hand did not settle the hand")

    # The end of the match: the standings, then New game opens the seat choice, and Start begins another match
    client.call("reset", {"seed": SEED, "seats": "CCCC", "hands": SHORT_MATCH_HANDS})
    phase = get_state(client)["phase"]
    for _ in range(HAND_LIMIT_PER_MATCH):
        if phase == "match_over":
            break
        phase = client.call("perform_action", {"type": "next_hand"})["outcome"]["phase"]
    shown, tree = screens_shown(client)
    check(shown == {"MatchOver"}, f"a finished match shows {sorted(shown)}")
    place = find_ui_element(tree, "StandingPlace0")
    name = find_ui_element(tree, "StandingName0")
    check(place is not None and place["text"] == "1" and name is not None and name["text"].startswith("Seat"), f"the first row of the standings is {place} {name}")
    client.call("ui_click", {"name": "NewGame", "canvas": "MatchOver"})
    shown, _ = screens_shown(client)
    check(shown == {"Home", "MatchOver"}, f"New game on the standings shows {sorted(shown)}")  # Home lies over the standings
    client.call("ui_click", {"name": "HomeSetup"})
    shown, _ = screens_shown(client)
    check(shown == {"Setup", "MatchOver"}, f"Set up match on Home shows {sorted(shown)}")  # the seat choice replaces Home over the standings
    client.call("ui_click", {"name": "Start"})
    shown, _ = screens_shown(client)
    check(shown == set(), f"Start left {sorted(shown)} on the screen")
    check(get_state(client)["handsPlayed"] == 0, "Start did not begin a new match")


def element_text(tree: dict[str, Any], node: str, name: str) -> str:
    """The text of the element `name` of the canvas on the node `node` (the names Title and Pager are in other canvases too)."""
    canvas = next((canvas for canvas in tree["canvases"] if canvas["node"] == node), None)
    check(canvas is not None, f"the canvas {node} is not in the tree")
    found = find_ui_element({"canvases": [canvas]}, name)
    check(found is not None, f"{node} has no element {name}")
    return found["text"]


def open_rules_screen(client: BagiControlClient) -> dict[str, Any]:
    """From a table in play, the Options page and its Rules button to the pages of the rules; returns the UI tree with them shown."""
    clicked = client.call("ui_click", {"name": "Options", "canvas": "HudMenu"})
    check(clicked["consumed"] and clicked["action"] == "MahjongOptions", f"the click on Options was not taken: {clicked}")
    client.call("step", {"frames": SETTLE_FRAMES})  # the page is shown by the next frames
    let_motion_finish(client)  # and takes the click once it has risen
    clicked = client.call("ui_click", {"name": "OptionsRules", "canvas": "Options"})
    check(clicked["consumed"] and clicked["action"] == "MahjongRules", f"the click on Rules was not taken: {clicked}")
    shown, tree = screens_shown(client)
    check(shown == RULES_SCREENS, f"the Rules button shows {sorted(shown)}")
    return tree


def check_rules_screen(client: BagiControlClient) -> None:
    """The Options button of the HUD opens the page, its Rules button the pages of the rules, Next turns them, Close closes them; the
    match does not move meanwhile."""
    client.call("reset", {"seed": SEED, "seats": "PCCC", "hands": SHORT_MATCH_HANDS})
    shown, tree = screens_shown(client)
    check(shown == set(), f"a table in play shows {sorted(shown)}")
    version = get_state(client)["version"]
    button = find_ui_element(tree, "Options")
    check(button is not None and button["action"] == "MahjongOptions", f"the HUD has no Options button: {button}")

    tree = open_rules_screen(client)
    menu = next(canvas for canvas in tree["canvases"] if canvas["node"] == "HudMenu")
    check(not menu["visible"], "the buttons of the HUD are still shown over the pages of the rules")
    title = element_text(tree, "Rules", "Title")
    pager = element_text(tree, "Rules", "PagerChip")
    check(title != "" and pager != "", f"the first page has title '{title}' and pager '{pager}'")
    check(pager.startswith("Page 1 of"), f"the pager of the first page is '{pager}'")

    clicked = client.call("ui_click", {"name": "RulesNext"})
    check(clicked["consumed"] and clicked["action"] == "MahjongRulesNext", f"the click on Next was not taken: {clicked}")
    shown, tree = screens_shown(client)
    check(shown == RULES_SCREENS, f"Next left {sorted(shown)} on the screen")
    check(element_text(tree, "Rules", "Title") not in ("", title), "the title did not change with the next page")
    check(element_text(tree, "Rules", "PagerChip").startswith("Page 2 of"), "the pager did not move to the second page")
    check(get_state(client)["version"] == version, "the match moved while the pages of the rules were open")

    clicked = client.call("ui_click", {"name": "RulesClose"})
    check(clicked["consumed"] and clicked["action"] == "MahjongRulesClose", f"the click on Close was not taken: {clicked}")
    shown, tree = screens_shown(client)
    check(shown == set(), f"Close left {sorted(shown)} on the screen")
    menu = next(canvas for canvas in tree["canvases"] if canvas["node"] == "HudMenu")
    check(menu["visible"], "the buttons of the HUD are not back after Close")
    check(get_state(client)["version"] == version, "the match moved while the pages of the rules were open and closed")

    # An action of the control API is a controller that plays: it closes the pages
    open_rules_screen(client)
    client.call("perform_action", client.call("list_actions")["actions"][0])
    shown, _ = screens_shown(client)
    check(shown == set(), f"a control action left {sorted(shown)} on the screen")


def check_click_after_show(client: BagiControlClient) -> None:
    """Two screens in turn take a click once their show has finished: the Options page, then the pages of the rules."""
    client.call("reset", {"seed": SEED, "seats": "PCCC", "hands": SHORT_MATCH_HANDS})
    shown, _ = screens_shown(client)
    check(shown == set(), f"a table in play shows {sorted(shown)}")
    open_rules_screen(client)
    clicked = client.call("ui_click", {"name": "RulesClose"})
    check(clicked["consumed"] and clicked["action"] == "MahjongRulesClose", f"the click on Close was not taken: {clicked}")
    shown, _ = screens_shown(client)
    check(shown == set(), f"Close left {sorted(shown)} on the screen")


def table_colors(client: BagiControlClient, seed: int) -> Any:
    client.call("reset", {"seed": seed, "seats": "PCCC", "hands": SHORT_MATCH_HANDS})
    client.call("step", {"frames": SETTLE_FRAMES})
    return take_screenshot(client)


def check_table_screenshot(client: BagiControlClient) -> None:
    """A screenshot of a fresh table has felt, tiles and text in it, not a flat colour."""
    image = table_colors(client, SEED)
    check(image.width > 0 and image.height > 0, "the screenshot is empty")
    check(len(image.colors()) >= TABLE_COLORS, f"the screenshot has {len(image.colors())} colours, it does not look like a table")


def check_screenshots_of_two_seeds(client: BagiControlClient) -> None:
    """The same seed looks the same twice and another seed looks different (the screenshot follows the game)."""
    first = table_colors(client, SEED)
    again = table_colors(client, SEED)
    check(again.rows == first.rows, "the same seed looked different in two screenshots")
    other = table_colors(client, SEED + 1)
    check(other.rows != first.rows, "another seed looked the same: the screenshot does not follow the game")


def run_real_clock_scenario(client: BagiControlClient, headless: bool) -> None:
    status = client.call("status")
    check(status["frame"] >= 1, f"status reports frame {status['frame']}")
    check(status["manualClock"] is False, "the manual clock is on without --manual-clock")
    RealClock.running = True
    try:
        play_real_clock_scenario(client, headless)
    finally:
        RealClock.running = False


def play_real_clock_scenario(client: BagiControlClient, headless: bool) -> None:
    """Short on purpose: every request here costs a frame, and the whole script has one ctest `TIMEOUT` (`CMakeLists.txt`)."""
    check_state_is_pushed(client)

    # On the real clock a step is a wait for frames that run anyway
    before = client.call("status")["frame"]
    after = client.call("step", {"frames": 3})["frame"]
    check(after >= before + 3, f"step 3 moved the frame from {before} to {after}")

    check_click_after_show(client)
    if headless:
        check_table_screenshot(client)


def run_manual_clock_scenario(client: BagiControlClient, headless: bool) -> None:
    status = client.call("status")
    check(status["manualClock"] is True, f"--manual-clock did not turn the manual clock on: {status}")
    check(status["frame"] == 0 and status["totalTime"] == 0, f"a frame ran before the first step: {status}")

    # Nothing moves on its own, and the requests are still answered
    time.sleep(IDLE_CHECK_SECONDS)
    check(client.call("status")["frame"] == 0, "the manual clock ticked without a step")

    play_mahjong(client)
    check(client.call("status")["frame"] == 0, "a frame ran without a step")

    stepped = client.call("step", {"frames": 3, "dt": 0.1})
    check(stepped["frame"] == 3, f"step 3 gave frame {stepped['frame']}")
    check(approx(stepped["totalTime"], 0.3), f"step 3 of 0.1 s gave the time {stepped['totalTime']}")
    stepped = client.call("step")
    check(approx(stepped["deltaTime"], DEFAULT_STEP_SECONDS), f"a step without dt lasted {stepped['deltaTime']} s")

    # A step holds back what follows it, so a pipelined status sees the frames
    client.send_text(json.dumps({"id": 900, "method": "step", "params": {"frames": 5}}))
    client.send_text(json.dumps({"id": 901, "method": "status"}))
    step_reply = receive_response(client)
    status_reply = receive_response(client)
    check(step_reply["id"] == 900 and step_reply["result"]["frame"] == 9, f"the pipelined step answered {step_reply}")
    check(status_reply["id"] == 901 and status_reply["result"]["frame"] == 9, f"the status behind the step answered {status_reply}")

    # The push of a state change comes at the end of the next frame, before the answer of the step that ran it
    client.call("reset", {"seed": SEED + 1, "seats": "PCCC", "hands": SHORT_MATCH_HANDS})
    outcome = client.call("perform_action", client.call("list_actions")["actions"][0])
    client.events.clear()
    client.call("step")
    check_state_push(client, outcome)
    check(not client.events or all(event["data"].get("version") != outcome["version"] for event in client.events), "the same change was pushed twice")

    check_screens_follow_the_game(client, random.Random(SEED + 2))
    check_rules_screen(client)
    if headless:
        check_table_screenshot(client)
        check_screenshots_of_two_seeds(client)


SAVE_DIR_VARIABLE = "BAGI_MAHJONG_SAVE_DIR"  # where the game keeps the saved match and the choices of Setup (src/Mahjong/Save/MatchSaveStore.h)
LOG_DIR_VARIABLE = "BAGI_MAHJONG_LOG_DIR"  # where the game writes its match logs (src/Mahjong/MatchLogWriter.h)
SAVED_ACTIONS = 3  # accepted actions of the person before the first game quits
SAVE_FILE_NAME = "match.save"  # the slot of the match (src/Mahjong/Save/MatchSave.h, `kMatchSlot`) in the folder of the saves
RESTART_STEP_FRAMES = 3  # frames after a change before the game has written its save and its canvases show the change
OFFER_FRAMES = 4  # a fresh game has begun the offer of the tutorial and drawn it: the upload's choice is read first, then it starts
RESTART_STATE: dict[str, Any] = {}  # what one game of a scenario leaves for the next one (the games are separate processes)


def match_save_path() -> Path:
    return Path(os.environ[SAVE_DIR_VARIABLE]) / SAVE_FILE_NAME


def skip_offer(client: BagiControlClient) -> bool:
    """Leaves the offer of the tutorial if the game shows one over the seat choice, where it takes every other click; whether it did."""
    client.call("step", {"frames": OFFER_FRAMES})
    if client.call("tutorial_state").get("tutorial") != "offer":
        return False
    client.call("tutorial_skip")
    client.call("step", {"frames": SETTLE_FRAMES})
    return True


def setup_screen(client: BagiControlClient) -> tuple[bool, bool]:
    """Whether Home is shown and whether its Continue button is, after a few frames in which the scene reads the game."""
    client.call("step", {"frames": SETTLE_FRAMES})
    tree = client.call("ui_tree")
    canvas = next(canvas for canvas in tree["canvases"] if canvas["node"] == "Home")
    proceed = find_ui_element({"canvases": [canvas]}, "HomeContinue")
    check(proceed is not None, "Home has no Continue button in the file")
    return canvas["visible"], proceed["visible"]


def run_save_leaves_a_match(client: BagiControlClient, headless: bool) -> None:
    """The first game of the restart: a match played by the person for a few actions, a few frames so that the save is written, then the game quits."""
    client.call("reset", {"seed": SEED, "seats": "PCCC", "hands": SHORT_MATCH_HANDS})
    for _ in range(SAVED_ACTIONS):
        actions = client.call("list_actions")["actions"]
        check(len(actions) > 0, "the person has no action to take")
        client.call("perform_action", actions[0])
    client.call("step", {"frames": RESTART_STEP_FRAMES})
    state = get_state(client)
    check(state["phase"] == "playing", f"the hand ended after {SAVED_ACTIONS} actions: {state['phase']}")
    RESTART_STATE["state"] = without_version(state)
    check(match_save_path().is_file(), f"no {SAVE_FILE_NAME} in {match_save_path().parent} after a few frames")


def run_save_continues_the_match(client: BagiControlClient, headless: bool) -> None:
    """The second game finds the match: the seat choice offers Continue, the click brings back the table of the first game; then a match played to its end is not offered again."""
    check(skip_offer(client), "a start with an unanswered tutorial did not offer it")
    open_panel, can_continue = setup_screen(client)
    check(open_panel and can_continue, f"after a restart the seat choice is {'open' if open_panel else 'closed'} and Continue is {'shown' if can_continue else 'hidden'}")
    check(without_version(get_state(client)) == RESTART_STATE["state"], "the table behind the seat choice is not the saved one")

    clicked = client.call("ui_click", {"name": "HomeContinue"})
    check(clicked["consumed"] and clicked["action"] == "MahjongContinue", f"the click on Continue was not taken: {clicked}")
    open_panel, _ = setup_screen(client)  # the tree keeps the last layout of a hidden canvas, so its Continue button says nothing now
    check(not open_panel, "Continue left the seat choice on the screen")
    check(without_version(get_state(client)) == RESTART_STATE["state"], "the table after Continue is not the saved one")
    check(len(client.call("list_actions")["actions"]) > 0, "the person has nothing to do on the resumed table")

    # A match played to its end is deleted from the slot, so the next start has nothing to offer
    client.call("reset", {"seed": SEED, "seats": "CCCC", "hands": SHORT_MATCH_HANDS})
    for _ in range(HAND_LIMIT_PER_MATCH):
        if get_state(client)["phase"] == "match_over":
            break
        client.call("perform_action", {"type": "next_hand"})
    else:
        raise SmokeFailure(f"the match did not end in {HAND_LIMIT_PER_MATCH} hands")
    client.call("step", {"frames": RESTART_STEP_FRAMES})
    check(not match_save_path().exists(), "a finished match is still in the save folder")


def run_save_offers_nothing_after_a_finished_match(client: BagiControlClient, headless: bool) -> None:
    """A start after a finished match has nothing to continue; then a broken save is left for the next start."""
    open_panel, can_continue = setup_screen(client)
    check(open_panel and not can_continue, f"after a finished match the seat choice is {'open' if open_panel else 'closed'} and Continue is {'shown' if can_continue else 'hidden'}")
    check_state_shape(get_state(client))  # a random match is dealt behind the panel (with computers only it has played its first hand)
    match_save_path().write_bytes(b"this is not a save of Mahjong")


def run_save_ignores_a_broken_save(client: BagiControlClient, headless: bool) -> None:
    """Garbage in the slot is no reason to fail: no Continue, a table behind the panel, and the game plays."""
    check(not skip_offer(client), "a declined tutorial is offered again")
    open_panel, can_continue = setup_screen(client)
    check(open_panel and not can_continue, f"with a broken save the seat choice is {'open' if open_panel else 'closed'} and Continue is {'shown' if can_continue else 'hidden'}")
    check(match_save_path().is_file(), "the broken save was removed")
    state = get_state(client)
    check_state_shape(state)
    clicked = client.call("ui_click", {"name": "HomePlay"})
    check(clicked["consumed"] and clicked["action"] == "MahjongPlay", f"the click on Play was not taken: {clicked}")
    open_panel, _ = setup_screen(client)
    check(not open_panel, "Play left Home on the screen")
    check(get_state(client)["handsPlayed"] == 0, "Play did not begin a match")
    check_state_shape(get_state(client))  # the seats are those of the last match, computers only: its first hand has been played
    client.call("step", {"frames": RESTART_STEP_FRAMES})
    check(match_save_path().read_bytes() != b"this is not a save of Mahjong", "the new match did not replace the broken save")


SCENARIOS = [
    ("real clock", [], run_real_clock_scenario),
    ("manual clock", ["--manual-clock"], run_manual_clock_scenario),
    ("save: a match is left", ["--manual-clock"], run_save_leaves_a_match),
    ("save: Continue brings it back", ["--manual-clock"], run_save_continues_the_match),
    ("save: a finished match is not offered", ["--manual-clock"], run_save_offers_nothing_after_a_finished_match),
    ("save: a broken save is ignored", ["--manual-clock"], run_save_ignores_a_broken_save),
]


def main() -> int:
    # The games started below save and log their matches as they play: both go to folders of this run, never to the owner's `saves/` and `logs/`
    save_dir = tempfile.mkdtemp(prefix="bagi-mahjong-smoke-saves-")
    log_dir = tempfile.mkdtemp(prefix="bagi-mahjong-smoke-logs-")
    os.environ[SAVE_DIR_VARIABLE] = save_dir
    os.environ[LOG_DIR_VARIABLE] = log_dir
    try:
        return run_smoke(__doc__, SCENARIOS)
    finally:
        shutil.rmtree(save_dir, ignore_errors=True)
        shutil.rmtree(log_dir, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
