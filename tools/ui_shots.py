#!/usr/bin/env python3
"""Screenshots of the Mahjong UI for a review: twenty-three scenes in the window size of the run, into a folder outside the repository.

    python3 tools/ui_shots.py --exe build/macos-debug/bin/BagiMahjong --label before
    python3 tools/ui_shots.py --exe build/macos-debug/bin/BagiMahjong --label before --window 720x1280
    python3 tools/ui_shots.py --exe build/macos-debug/bin/BagiMahjong --label navy --theme navy
    python3 tools/ui_shots.py --exe build/macos-debug/bin/BagiMahjong --label after --window 360x640 --density 2

Starts one BagiMahjong (--headless --control --manual-clock) and, for each scene, sets up the state through the control API, steps a few
frames and writes `<NN>-<scene>-<W>x<H>.png` (the native output of the headless window) and a copy scaled down by `maxSize 640` (its longer
side is 640: 640x360 for the default window, 360x640 for the 720x1280 one; a smaller output is never enlarged) into `<out>/<label>/`. The scenes: 01-fresh-table,
02-claim-window, 03-score-table, 04-standings, 05-setup (New game, then Set up match of Home), 06-handoff, 07-options, 08-rules (the rules page: Options, then its Rules button),
09-online (the online panel: New game, Set up match, then the Online button of Setup; the panel opens without a server, it only shows its menu page),
10-setup-rules (New game with the Hong Kong rules chosen in the dropdown of Setup, its list closed again), 11-online-host (the form of a room to host:
09-online, then the Host button of the panel's menu), 12-stats (the screen Statistics: Options, then its Statistics button) and the particle bursts, each in its middle: 13-burst-win (a person wins a limit hand, the score
table still held back), 14-burst-dragon (a person claims a kong of the red dragon), 15-burst-kong (the person declares a concealed kong),
16-burst-confetti (a person wins the last hand of a match, over the standings), 17-burst-salute (13-burst-win a moment later, over the score table), 18-home (New game: the home screen over the table)
and the preset riichi: 19-riichi-table (after the deal), 20-riichi-score (the score table of a declared hand a person has won on a discard), 21-riichi-draw (the screen after a drawn
hand with a seat that waits), 22-riichi-claim (a claim window that takes the red five or not) and 23-riichi-marks (mid hand: two dora indicators, another seat's concealed kong, a riichi
stick, honba and bets, the viewer in furiten).
A scene that needs a particular state (a claim window, a won hand, the cover, a drawn hand) tries the seeds `--seed .. --seed + 29` and prints the seed it
used; the bursts, `riichi-score`, `riichi-claim` and `riichi-marks` are set by `set_state` and played on the manual clock.

    python3 tools/ui_shots.py --exe build/macos-debug/bin/BagiMahjong --label after --scenes fresh-table,setup

`--scenes a,b` (names without the NN- prefix) takes only those scenes and writes **only the small copy**: the set of the todo loop
(`.claude/rules/qa-project.md`) compares small pictures, and the file name `<NN>-<scene>-<W>x<H>.png` with the small size is the pairing key
of `engine/tools/shots/shots.py diff`. An unknown name exits 1 with the list. Without `--scenes` all twenty-three scenes are written, both copies.

The game keeps its saves in a temporary folder of the run (`BAGI_MAHJONG_SAVE_DIR`, removed at the end), so no scene reads or changes the
saves of the machine. The folder starts with a copy of `tests/golden/stats/stats.save`: the numbers the scene `stats` shows.

`--theme <id>` (default: the theme the game starts with) first chooses that theme the way a person does: `Options` of `HudMenu`, the segment `Theme<Id>` of the page (the id with a capital first
letter), `Back`; the game keeps the choice across the resets of the scenes, and the note of each picture names the theme the game reports in `get_state`. A theme that has no segment fails
with a message that names it.

`--language <id>` (`en`, `ru`) chooses the language the same way, by the segment `Language<Id>` of the page, and fails unless the segment is the selected one then; the file names do not
carry it: a label of its own.

The size is the window of the headless game (1920 x 1080 from the engine's `SDLWindowConfig.xml`), and no control call changes it. With
`--window WxH` that is not the default the tool writes a **temporary** `config/SDLWindowConfig.xml` of the game (next to `SceneConfig.xml`;
the game's file overrides the engine's) and removes it when it ends, also on Ctrl-C or a signal; it refuses to start when such a file is
already there (a developer's own file is never overwritten) and the file is never committed. The scene picks its portrait view for an output
at least as high as wide.

`--density D` (default 1) starts the game with D output pixels per window unit, as a Retina display or a phone has: `--window` stays in window
units, the output (and with it the native copy, up to the largest `maxSize`) is D times larger on each side, and the run fails when the game
reports another density. The file names carry the picture size only, so the small copies of two densities have the same names and pair in
`shots.py diff`: give each density a label of its own.

`--safe-area T,R,B,L` (window units, the order of `safeArea` in `set_window`) gives the headless window the insets of a phone: one
`set_window` with the size and density of the run, before the theme and the scenes. The names do not carry them either: a label of its own.

    python3 tools/ui_shots.py --exe build/macos-debug/bin/BagiMahjong --label cutout --window 915x412 --density 2.625 --safe-area 28,52,32,30

The pictures are never committed: `--out` may not lie inside a git work tree, and the default is
`~/.claude/plans/mahjong-ui-skin-shots`. The engine's helpers are found through BAGI_ENGINE_DIR (default: `engine` of this repository).
Exit code: 0 done, 1 failed, 77 skipped (the executable does not exist).
"""

import argparse
import base64
import math
import os
import shutil
import signal
import subprocess
import sys
import tempfile
from contextlib import contextmanager
from pathlib import Path
from typing import Any, Callable, Iterator, Optional

ENGINE_DIR = Path(os.environ.get("BAGI_ENGINE_DIR") or Path(__file__).resolve().parents[1] / "engine")
sys.path.insert(0, str(ENGINE_DIR / "tools" / "control"))
sys.path.insert(0, str(ENGINE_DIR / "tools" / "control" / "tests"))

from bagi_control_client import BagiControlClient, ConnectionClosed, ControlError  # noqa: E402
from app_process import AppLaunchError, AppProcess, build_app_command, free_port  # noqa: E402
from png_reader import PngError, read_png  # noqa: E402

EXIT_DONE = 0
EXIT_FAILED = 1
EXIT_SKIPPED = 77
EXIT_TERMINATED = 143  # 128 + SIGTERM

DEFAULT_OUT = Path("~/.claude/plans/mahjong-ui-skin-shots")
DEFAULT_WINDOW = (1920, 1080)  # the headless window of the engine's SDLWindowConfig.xml (engine/src/Modules/SDL/CLAUDE.md, "Headless and screenshots")
NATIVE_MAX_SIZE = 4096  # the largest maxSize: a picture is never enlarged, so this gives the native size
SMALL_MAX_SIZE = 640
GAME_CONFIG_DIR = Path(__file__).resolve().parents[1] / "config"  # next to the game's SceneConfig.xml
WINDOW_CONFIG_NAME = "SDLWindowConfig.xml"
WINDOW_CONFIG = (
    '<?xml version="1.0"?>\n<root><window width="{width}" height="{height}" '
    'windowFlags="SDL_WINDOW_RESIZABLE|SDL_WINDOW_VULKAN|SDL_WINDOW_MAXIMIZED|SDL_WINDOW_HIGH_PIXEL_DENSITY"/></root>\n'
)
SEED_TRIES = 30
SETTLE_FRAMES = 2  # frames after a change of the game before the canvases show it
# A screen that opens or leaves moves for kMotionShowSeconds (0.18 s, `Table/UiPalette.h`) on the game clock; the manual clock moves only by `step`, so a picture taken at once would be a
# half-faded card and a click would be eaten (a card that is showing takes no input). Two frames of 0.125 s finish it.
MOTION_FRAMES = 2
MOTION_FRAME_SECONDS = 0.125
HANDS = 8
STEP_LIMIT = 2000  # actions of one hand of a person
HAND_LIMIT = 100  # hands of one match of 8 (a drawn hand is dealt again)
TABLE_SCENE = "MahjongScene"
SAVE_DIR_VARIABLE = "BAGI_MAHJONG_SAVE_DIR"  # src/Mahjong/Save/MatchSaveStore.h
STATS_SLOT_FILE = Path(__file__).resolve().parents[1] / "tests" / "golden" / "stats" / "stats.save"
# The bursts, on game time: frames of `BURST_FRAME_SECONDS`. The table sees a position, and its flights and earlier bursts run out, in `SEEN_FRAMES`;
# a set whose tiles fly bursts when they land, in the `LANDING_FRAMES`th frame after the claim; the other counts take a burst to about its middle
BURST_FRAME_SECONDS = 0.125
SEEN_FRAMES = 16
LANDING_FRAMES = 4
KONG_FRAMES = 2
DRAGON_FRAMES = 3
WIN_FRAMES = 4  # the burst is born in the first of them, and the score table is still held back after the last
CONFETTI_FRAMES = 5
SALUTE_FRAMES = 16  # past the hold of the score table and into the salute over it

# Deals of `set_state` for the bursts. East draws the first live tile
WINNING_DEAL = {  # East holds four pungs of honours less one tile, declares and draws it on its second turn (`WINNING_DISCARDS` lead there)
    "hands": [
        "Ew Ew Ew Sw Sw Sw Ww Ww Ww Rd Rd Rd Nw",
        "2p 5p 8p 2s 5s 8s 2m 5m 8m 3s 6s 9p 4m",
        "3p 6p 9p 3s 6s 9s 3m 6m 9m 4p 7s 5m 1m",
        "4p 7p 1s 4s 7s 1m 7m 9m 3m 6m 8s 5p 2m",
    ],
    "live": "Gd Wd 1p 9s Nw",
    "east": 0,
}
WINNING_DISCARDS = [("Gd", True), ("Wd", False), ("1p", False), ("9s", False)]
DRAGON_DEAL = {  # East draws a red dragon, South holds the other three
    "hands": [
        "1p 4p 7p 1s 4s 7s 1m 4m 7m Sw Ww Nw Gd",
        "Rd Rd Rd 2p 5p 8p 2s 5s 8s 2m 5m 8m Ew",
        "3p 6p 9p 3s 6s 9s 3m 6m 9m Sw Ww Nw Wd",
        "2p 5p 8p 3s 6s 9s 3m 6m 9m Sw Ww Nw Gd",
    ],
    "live": "Rd 1p",
    "east": 0,
}
KONG_DEAL = {  # East holds three of a tile and draws the fourth
    "hands": [
        "5p 5p 5p 1s 2s 3s 4m 5m 6m 7s 8s Ww Nw",
        "2p 4p 8p 2s 5s 8s 2m 5m 8m 3s 6s 9p 4m",
        "3p 6p 9p 3s 6s 9s 3m 6m 9m 4p 7s 7p 1m",
        "4p 7p 1s 4s 7s 1m 7m 9m 3m 6m 8s 1p 2m",
    ],
    "live": "5p Gd Wd 1p",
    "east": 0,
}
# East draws a red dragon, declares as it discards it (a double riichi, being its first turn) and wins on the 5s South draws and discards
RIICHI_DEAL = {
    "hands": [
        "2m 3m 4m 5p 6p 7p 3s 4s 6s 7s 8s 9m 9m",
        "1p 4p 7p 1s 4s 7s 1m 4m 7m Ew Sw Ww Gd",
        "2p 5p 8p 2s 5s 8s 2m 5m 8m Ew Sw Ww Nw",
        "3p 6p 9p 3s 6s 9s 3m 6m 9m Sw Ww Nw Wd",
    ],
    "live": "Rd 5s 1p",
    "east": 0,
    "dora": "Ew",  # the indicators are named, so no seed gives East a dora
    "ura": "Ew",
}
# East, on the left of the viewer, draws a 5p and declares as it discards it; the viewer may claim it with its red five or without
RIICHI_CLAIM_DEAL = {
    "hands": [
        "0p 5p 5p 3p 4p 6p 7p 1s 2s 3s Ww Ww Nw",
        "1p 4p 7p 1s 4s 7s 1m 4m 7m Ew Sw Ww Gd",
        "2p 8p 9p 2s 5s 8s 2m 5m 8m Rd Rd Wd Nw",
        "1m 2m 3m 4m 5m 6m 7s 8s 9s Ew Ew Sw Sw",
    ],
    "live": "5p",
    "east": 3,
    "dora": "9m",
}
# East, on the left of the viewer, makes a concealed kong and declares; the viewer draws a tile it waits on and discards it
# (`RIICHI_MARKS_DISCARDS`), so it is in furiten when its next draw comes
RIICHI_MARKS_DEAL = {
    "hands": [
        "2m 3m 4m 6m 7m 8m 4p 0p 2s 3s 4s 8s 8s",
        "1p 4p 7p 1s 4s 7s 2m 5m 9m Ew Sw Ww Gd",
        "2p 5p 8p 1s 5s 8s 2m 5m 9m Sw Ww Nw Wd",
        "1m 1m 1m 1m 2s 3s 4s 5s 6s 7s 9p 9p 9p",
    ],
    "live": "Rd 3p Wd Gd Rd 9s",
    "loose": "Nw",
    "east": 3,
    "dora": "7p 9m",
}
RIICHI_MARKS_DISCARDS = [("Rd", True), ("3p", False), ("Wd", False), ("Gd", False), ("Rd", False)]
RIICHI = "riichi"  # config/rules/MahjongRulesRiichi.xml


class ShotFailure(Exception):
    pass


def check(condition: bool, message: str) -> None:
    if not condition:
        raise ShotFailure(message)


def get_state(client: BagiControlClient) -> dict[str, Any]:
    return client.call("get_state")["state"]


def settle(client: BagiControlClient, motion: bool = False) -> dict[str, Any]:
    """Steps the frames in which the scene reads the game, and returns the UI tree; with `motion` it also lets the show of a screen finish."""
    client.call("step", {"frames": SETTLE_FRAMES})
    if motion:
        client.call("step", {"frames": MOTION_FRAMES, "dt": MOTION_FRAME_SECONDS})
    tree = client.call("ui_tree")
    check(tree["scene"] == TABLE_SCENE, f"the active scene is {tree['scene']}")
    return tree


def canvas_visible(tree: dict[str, Any], node: str) -> bool:
    return any(canvas["node"] == node and canvas["visible"] for canvas in tree["canvases"])


def close_online_panel(client: BagiControlClient) -> None:
    """The online panel is no part of a match: one an earlier scene opened stays over the new one and takes its clicks."""
    if canvas_visible(client.call("ui_tree"), "Online"):
        client.call("ui_click", {"name": "OnlineClose", "canvas": "Online"})
        settle(client, motion=True)


def reset(client: BagiControlClient, seed: int, seats: str, rules: Optional[str] = None) -> None:
    """A new match; the game keeps `rules` for the matches after it, so a scene that names them comes after those that do not."""
    params: dict[str, Any] = {"seed": seed, "seats": seats, "hands": HANDS}
    if rules is not None:
        params["rules"] = rules
    client.call("reset", params)
    close_online_panel(client)


def pass_frames(client: BagiControlClient, frames: int) -> None:
    client.call("step", {"frames": frames, "dt": BURST_FRAME_SECONDS})


def set_position(client: BagiControlClient, seed: int, seats: str, deal: dict[str, Any], hands_played: int = 0, rules: Optional[str] = None,
                 on_table: Optional[dict[str, int]] = None) -> None:
    """A match from `deal`, with the frames in which the table sees it: only what happens after them bursts. `on_table` is the `honba` and
    `tableStakes` of the position."""
    settings: dict[str, Any] = {"handsPerMatch": HANDS}
    if rules is not None:
        settings["rules"] = rules
    client.call("set_state", {"seed": seed, "seats": seats, "settings": settings, "deal": deal, "handsPlayed": hands_played, **(on_table or {})})
    close_online_panel(client)
    pass_frames(client, SEEN_FRAMES)


def reach_the_win(client: BagiControlClient, seed: int, hands_played: int = 0) -> None:
    """East is about to win `WINNING_DEAL`. Four people, so that the control API can play the discards on the way; the winner is the viewer."""
    set_position(client, seed, "PPPP", WINNING_DEAL, hands_played)
    for tile, declare in WINNING_DISCARDS:
        client.call("perform_action", {"type": "discard", "tile": tile, "declareCalling": declare})
    pass_frames(client, SEEN_FRAMES)


def burst_win(client: BagiControlClient, seed: int) -> str:
    reach_the_win(client, seed)
    client.call("perform_action", {"type": "win"})
    pass_frames(client, WIN_FRAMES)
    check(get_state(client)["phase"] == "hand_over", "the winning hand did not end")
    check(not canvas_visible(client.call("ui_tree"), "HandOver"), "the score table is up in the middle of the burst of the win")
    return f"seed {seed}"


def burst_salute(client: BagiControlClient, seed: int) -> str:
    reach_the_win(client, seed)
    client.call("perform_action", {"type": "win"})
    pass_frames(client, SALUTE_FRAMES)
    check(canvas_visible(client.call("ui_tree"), "HandOver"), "the score table is not shown under the salute")
    return f"seed {seed}"


def burst_dragon(client: BagiControlClient, seed: int) -> str:
    """Four people, so that the control API can make East discard the dragon; the one who claims it is then the viewer."""
    set_position(client, seed, "PPPP", DRAGON_DEAL)
    client.call("perform_action", {"type": "discard", "tile": "Rd", "declareCalling": False})
    pass_frames(client, SEEN_FRAMES)
    client.call("perform_action", {"type": "claim", "claim": "kong"})
    pass_frames(client, LANDING_FRAMES + DRAGON_FRAMES)
    check(get_state(client)["seats"][1]["melds"][0]["kind"] == "kong", "the kong of the dragon is not on the table")
    return f"seed {seed}"


def burst_kong(client: BagiControlClient, seed: int) -> str:
    set_position(client, seed, "PCCC", KONG_DEAL)
    client.call("perform_action", {"type": "concealed_kong", "tile": "5p"})
    pass_frames(client, LANDING_FRAMES + KONG_FRAMES)
    check(get_state(client)["seats"][0]["melds"][0]["kind"] == "kong", "the concealed kong is not on the table")
    return f"seed {seed}"


def burst_confetti(client: BagiControlClient, seed: int) -> str:
    reach_the_win(client, seed, hands_played=HANDS - 1)
    client.call("perform_action", {"type": "win"})
    pass_frames(client, SEEN_FRAMES)
    client.call("perform_action", {"type": "next_hand"})
    pass_frames(client, CONFETTI_FRAMES)
    state = get_state(client)
    check(state["phase"] == "match_over", f"the last hand left the match {state['phase']}")
    check(canvas_visible(client.call("ui_tree"), "MatchOver"), "the standings are not shown under the confetti")
    return f"seed {seed}"


def seeds(first: int) -> range:
    return range(first, first + SEED_TRIES)


# Each scene sets the game up and returns a note for the log (the seed used, if it had to be searched for)

def fresh_table(client: BagiControlClient, seed: int) -> str:
    reset(client, seed, "PCCC")
    tree = settle(client)
    check(not canvas_visible(tree, "Setup"), "the seat choice is open on a fresh table")
    return f"seed {seed}"


def offers_a_claim(client: BagiControlClient) -> bool:
    return get_state(client)["turn"]["yourTurn"] and any(action["type"] == "claim" for action in client.call("list_actions")["actions"])


def claim_window(client: BagiControlClient, first_seed: int) -> str:
    """The person discards (the first listed discard) until a window opens in which the person may claim."""
    for seed in seeds(first_seed):
        reset(client, seed, "PCCC")
        for _ in range(STEP_LIMIT):
            if get_state(client)["phase"] != "playing" or offers_a_claim(client):
                break
            discards = [action for action in client.call("list_actions")["actions"] if action["type"] == "discard"]
            if not discards:  # a window where the person can only pass: take the first action
                actions = client.call("list_actions")["actions"]
                check(len(actions) > 0, "the person has to act but has no action")
                client.call("perform_action", actions[0])
            else:
                client.call("perform_action", discards[0])
        if get_state(client)["phase"] == "playing" and offers_a_claim(client):
            settle(client)
            return f"seed {seed}"
    raise ShotFailure(f"no claim window for the person in {SEED_TRIES} seeds from {first_seed}")


def score_table(client: BagiControlClient, first_seed: int) -> str:
    """Four computers play a hand and it is won (the drawn hand has no lines)."""
    for seed in seeds(first_seed):
        reset(client, seed, "CCCC")
        state = get_state(client)
        if state["phase"] == "hand_over" and state["result"]["kind"] == "win":
            tree = settle(client, motion=True)
            check(canvas_visible(tree, "HandOver"), "the score table is not shown after a won hand")
            lines = state["result"]["seats"][state["result"]["winner"]]["breakdown"]["lines"]
            return f"seed {seed}, {len(lines)} lines"
    raise ShotFailure(f"no won hand in {SEED_TRIES} seeds from {first_seed}")


def standings(client: BagiControlClient, seed: int) -> str:
    reset(client, seed, "CCCC")
    for _ in range(HAND_LIMIT):
        if get_state(client)["phase"] == "match_over":
            break
        client.call("perform_action", {"type": "next_hand"})
    check(get_state(client)["phase"] == "match_over", f"the match did not end in {HAND_LIMIT} hands")
    tree = settle(client, motion=True)
    check(canvas_visible(tree, "MatchOver"), "the standings are not shown at the end of the match")
    return f"seed {seed}"


def home_screen(client: BagiControlClient, seed: int) -> str:
    """The home screen: New game over the table."""
    reset(client, seed, "PCCC")
    settle(client)
    client.call("ui_click", {"name": "NewGame", "canvas": "HudMenu"})
    tree = settle(client, motion=True)
    check(canvas_visible(tree, "Home"), "New game did not open the home screen")
    check(not canvas_visible(tree, "Setup"), "the seat choice is open over the home screen")
    return f"seed {seed}"


def setup_screen(client: BagiControlClient, seed: int) -> str:
    """The seat choice: New game, then Set up match of Home."""
    home_screen(client, seed)
    client.call("ui_click", {"name": "HomeSetup", "canvas": "Home"})
    tree = settle(client, motion=True)
    check(canvas_visible(tree, "Setup"), "Set up match did not open the seat choice")
    return f"seed {seed}"


def setup_rules(client: BagiControlClient, seed: int) -> str:
    """Setup with another preset than the classic: New game, the dropdown of the rules, its option of the Hong Kong rules."""
    setup_screen(client, seed)
    client.call("ui_click", {"name": "SetupRules", "canvas": "Setup"})
    settle(client)
    client.call("ui_click", {"name": "SetupRules2", "canvas": "Setup"})
    tree = settle(client)
    check(canvas_visible(tree, "Setup"), "the choice of the rules closed the seat choice")
    return f"seed {seed}"


def find_element(elements: list[dict[str, Any]], name: str) -> Optional[dict[str, Any]]:
    """The element `name` among `elements` of `ui_tree` and their descendants."""
    for element in elements:
        found = element if element.get("name") == name else find_element(element.get("children", []), name)
        if found is not None:
            return found
    return None


def choose_in_options(client: BagiControlClient, segment: str, missing: str, verify: Callable[[], None]) -> None:
    """Clicks `segment` in the page Options, as a person does, lets `verify` check the choice took effect and closes the page."""
    reset(client, 1, "PCCC")
    settle(client)
    client.call("ui_click", {"name": "Options", "canvas": "HudMenu"})
    tree = settle(client, motion=True)
    check(canvas_visible(tree, "Options"), "the button Options did not open the page")
    try:
        client.call("ui_click", {"name": segment, "canvas": "Options"})
    except ControlError as error:
        raise ShotFailure(f"{missing}: {error}") from error
    settle(client)
    verify()
    client.call("ui_click", {"name": "Back", "canvas": "Options"})
    tree = settle(client, motion=True)
    check(not canvas_visible(tree, "Options"), "Back did not close the page Options")


def choose_theme(client: BagiControlClient, theme: str) -> None:
    """Chooses the theme in the page Options and checks the game reports it."""
    segment = "Theme" + theme[:1].upper() + theme[1:]

    def verify() -> None:
        chosen = get_state(client).get("theme")
        check(chosen == theme, f"after the segment {segment} the game has the theme '{chosen}', not '{theme}'")

    choose_in_options(client, segment, f"the page Options has no segment {segment} for the theme '{theme}' (add its row in Options and its words)", verify)


def choose_language(client: BagiControlClient, language: str) -> None:
    """Chooses the language in the page Options and checks its segment is the selected one."""
    segment = "Language" + language[:1].upper() + language[1:]

    def verify() -> None:
        canvases = [canvas for canvas in client.call("ui_tree")["canvases"] if canvas["node"] == "Options"]
        element = find_element([top for canvas in canvases for top in canvas["elements"]], segment)
        check(element is not None and element.get("selected") is True, f"after the segment {segment} the language '{language}' is not selected")

    choose_in_options(client, segment, f"the page Options has no segment {segment} for the language '{language}'", verify)


def options_screen(client: BagiControlClient, seed: int) -> str:
    """The page Options over the table: the button Options of the HUD."""
    reset(client, seed, "PCCC")
    settle(client)
    client.call("ui_click", {"name": "Options", "canvas": "HudMenu"})
    tree = settle(client, motion=True)
    check(canvas_visible(tree, "Options"), "the button Options did not open the page")
    return f"seed {seed}"


def handoff(client: BagiControlClient, seed: int) -> str:
    """Two people at seats 0 and 1: the cover is up right after the start, the screen is to be passed to the person who acts first."""
    reset(client, seed, "PPCC")
    tree = settle(client, motion=True)
    check(canvas_visible(tree, "Handoff"), "the hot-seat cover is not shown after the start with two people")
    return f"seed {seed}"


def rules_screen(client: BagiControlClient, seed: int) -> str:
    """The rules page over the table: Options of the HUD, then the Rules button of the page Options."""
    reset(client, seed, "PCCC")
    settle(client)
    client.call("ui_click", {"name": "Options", "canvas": "HudMenu"})
    settle(client, motion=True)
    client.call("ui_click", {"name": "OptionsRules", "canvas": "Options"})
    tree = settle(client, motion=True)
    check(canvas_visible(tree, "Rules"), "the button Rules of the options did not open the rules page")
    return f"seed {seed}"


def online_screen(client: BagiControlClient, seed: int) -> str:
    """The online panel over Setup: New game, Set up match, then the Online button of Setup (hidden only in a browser build without a server address)."""
    setup_screen(client, seed)
    client.call("ui_click", {"name": "SetupOnline", "canvas": "Setup"})
    tree = settle(client, motion=True)
    check(canvas_visible(tree, "Online"), "the button Online of Setup did not open the online panel")
    return f"seed {seed}"


def online_host_screen(client: BagiControlClient, seed: int) -> str:
    """The Host form of the online panel: the panel as for `online`, then the Host button of its menu."""
    note = online_screen(client, seed)
    client.call("ui_click", {"name": "OnlineMenuHost", "canvas": "Online"})
    tree = settle(client, motion=True)
    check(canvas_visible(tree, "Online"), "the button Host of the panel's menu closed the panel")
    return note


def stats_screen(client: BagiControlClient, seed: int) -> str:
    """The screen Statistics over the numbers of the run's save folder: the page Options, then its Statistics button."""
    options_screen(client, seed)
    client.call("ui_click", {"name": "OptionsStats", "canvas": "Options"})
    tree = settle(client, motion=True)
    check(canvas_visible(tree, "Stats"), "the button Statistics of the options did not open the screen")
    return f"seed {seed}"


def riichi_table(client: BagiControlClient, seed: int) -> str:
    reset(client, seed, "PCCC", RIICHI)
    tree = settle(client)
    check(not canvas_visible(tree, "Setup"), "the seat choice is open on a fresh table")
    check(get_state(client)["rules"]["name"] == RIICHI, "the match does not play the preset riichi")
    return f"seed {seed}"


def riichi_score(client: BagiControlClient, seed: int) -> str:
    """Four people, so that the control API plays the discards; the winner is the viewer."""
    set_position(client, seed, "PPPP", RIICHI_DEAL, rules=RIICHI)
    client.call("perform_action", {"type": "discard", "tile": "Rd", "declareCalling": True})
    client.call("perform_action", {"type": "discard", "tile": "5s", "declareCalling": False})
    client.call("perform_action", {"type": "claim", "claim": "mahjong"})
    pass_frames(client, 3 * SALUTE_FRAMES)  # the hold of the score table and the salute over it run out
    tree = settle(client, motion=True)
    check(canvas_visible(tree, "HandOver"), "the score table is not shown after the declared hand won")
    return f"seed {seed}"


def riichi_draw(client: BagiControlClient, first_seed: int) -> str:
    """Four computers play until a hand ends with no winner and points change hands: some seats wait and some do not."""
    for seed in seeds(first_seed):
        reset(client, seed, "CCCC", RIICHI)
        state = get_state(client)
        if state["phase"] == "hand_over" and state["result"]["kind"] == "drawn" and any(state["result"]["deltas"]):
            tree = settle(client, motion=True)
            check(canvas_visible(tree, "HandOver"), "the screen is not shown after a drawn hand")
            return f"seed {seed}"
    raise ShotFailure(f"no drawn hand with a waiting seat in {SEED_TRIES} seeds from {first_seed}")


def riichi_claim(client: BagiControlClient, seed: int) -> str:
    set_position(client, seed, "PCCC", RIICHI_CLAIM_DEAL, rules=RIICHI)
    pungs = [action.get("red", False) for action in client.call("list_actions")["actions"] if action.get("claim") == "pung"]
    check(sorted(pungs) == [False, True], f"the viewer is not offered the pung with the red five and without it: {pungs}")
    settle(client)
    return f"seed {seed}"


def pass_claims(client: BagiControlClient) -> None:
    while get_state(client)["turn"]["phase"] == "claim":
        client.call("perform_action", {"type": "pass"})


def riichi_marks(client: BagiControlClient, seed: int) -> str:
    """Four people, so that the control API plays every seat; the hot-seat cover of the viewer's turn is then taken away."""
    set_position(client, seed, "PPPP", RIICHI_MARKS_DEAL, rules=RIICHI, on_table={"honba": 2, "tableStakes": 1})
    client.call("perform_action", {"type": "concealed_kong", "tile": "1m"})
    for tile, declare in RIICHI_MARKS_DISCARDS:
        client.call("perform_action", {"type": "discard", "tile": tile, "declareCalling": declare})
        pass_claims(client)
    pass_frames(client, SEEN_FRAMES)
    client.call("ui_click", {"name": "Reveal", "canvas": "Handoff"})
    tree = settle(client, motion=True)
    check(not canvas_visible(tree, "Handoff"), "the hot-seat cover is still up")
    state = get_state(client)
    check(state["seat"] == 0 and len(state["doraIndicators"]) == 2 and len(state["seats"][3]["shownKongs"]) == 1 and state["seats"][3]["calling"],
          "the position is not the viewer's turn after the kong and the declaration of the seat on the left")
    return f"seed {seed}"


SCENES = [
    ("01-fresh-table", fresh_table),
    ("02-claim-window", claim_window),
    ("03-score-table", score_table),
    ("04-standings", standings),
    ("05-setup", setup_screen),
    ("06-handoff", handoff),
    ("07-options", options_screen),
    ("08-rules", rules_screen),
    ("09-online", online_screen),
    ("10-setup-rules", setup_rules),
    ("11-online-host", online_host_screen),
    ("12-stats", stats_screen),
    ("13-burst-win", burst_win),
    ("14-burst-dragon", burst_dragon),
    ("15-burst-kong", burst_kong),
    ("16-burst-confetti", burst_confetti),
    ("17-burst-salute", burst_salute),
    ("18-home", home_screen),
    ("19-riichi-table", riichi_table),
    ("20-riichi-score", riichi_score),
    ("21-riichi-draw", riichi_draw),
    ("22-riichi-claim", riichi_claim),
    ("23-riichi-marks", riichi_marks),
]


def screenshot(client: BagiControlClient, max_size: int) -> tuple[bytes, int, int]:
    """The PNG bytes of a `screenshot` call, with the size read from the file (it has to be the size the answer reports)."""
    shot = client.call("screenshot", {"maxSize": max_size})
    data = base64.b64decode(shot["png_base64"])
    try:
        image = read_png(data)
    except (PngError, ValueError) as error:
        raise ShotFailure(f"the screenshot is not a readable PNG: {error}") from error
    check((image.width, image.height) == (shot["width"], shot["height"]), f"the screenshot says {shot['width']}x{shot['height']}, the picture is {image.width}x{image.height}")
    check(len(image.colors()) > 1, "the screenshot is one flat colour")
    return data, image.width, image.height


def round_half_up(value: float) -> int:
    """The engine's rounding of a size (`std::lround`); Python's `round` takes a half to the even number."""
    return math.floor(value + 0.5)


def output_size(window: tuple[int, int], density: float) -> tuple[int, int]:
    return round_half_up(window[0] * density), round_half_up(window[1] * density)


def copy_size(output: tuple[int, int], max_size: int) -> tuple[int, int]:
    """The size of the picture `maxSize` makes: the longer side is cut to `max_size`, never enlarged, the other side rounded."""
    scale = min(1.0, max_size / max(output))
    return round_half_up(output[0] * scale), round_half_up(output[1] * scale)


def write_shots(client: BagiControlClient, folder: Path, name: str, output: tuple[int, int], small_only: bool) -> list[Path]:
    written = []
    max_sizes = [SMALL_MAX_SIZE] if small_only else [NATIVE_MAX_SIZE, SMALL_MAX_SIZE]
    for max_size in max_sizes:
        width, height = copy_size(output, max_size)
        data, got_width, got_height = screenshot(client, max_size)
        check((got_width, got_height) == (width, height), f"{name}: the picture is {got_width}x{got_height}, expected {width}x{height}")
        path = folder / f"{name}-{width}x{height}.png"
        path.write_bytes(data)
        written.append(path)
    return written


def inside_a_git_work_tree(path: Path) -> bool:
    """True when the nearest existing parent of `path` is in a git work tree."""
    parent = path
    while not parent.exists():
        parent = parent.parent
    result = subprocess.run(["git", "-C", str(parent), "rev-parse", "--show-toplevel"], capture_output=True, text=True)
    return result.returncode == 0


@contextmanager
def temporary_save_folder() -> Iterator[None]:
    """`BAGI_MAHJONG_SAVE_DIR`, which the game inherits, names a fresh folder with the statistics slot of the golden file while the block
    runs; the folder is removed and the variable put back in every way out."""
    previous = os.environ.get(SAVE_DIR_VARIABLE)
    with tempfile.TemporaryDirectory(prefix="bagi-mahjong-shots-saves-") as folder:
        shutil.copyfile(STATS_SLOT_FILE, Path(folder) / STATS_SLOT_FILE.name)
        os.environ[SAVE_DIR_VARIABLE] = folder
        try:
            yield
        finally:
            if previous is None:
                del os.environ[SAVE_DIR_VARIABLE]
            else:
                os.environ[SAVE_DIR_VARIABLE] = previous


@contextmanager
def temporary_window_config(window: tuple[int, int]) -> Iterator[None]:
    """The game's `config/SDLWindowConfig.xml` with the window `window` while the block runs; nothing for the default window.
    Refuses when such a file exists (it is the developer's), and removes its own in every way out (an error, Ctrl-C, SIGTERM)."""
    if window == DEFAULT_WINDOW:
        yield
        return
    path = GAME_CONFIG_DIR / WINDOW_CONFIG_NAME
    if path.exists():
        raise ShotFailure(f"{path} exists: it is not overwritten; move it away for the run or shoot the default window")

    def on_sigterm(_signal: int, _frame: Any) -> None:
        raise SystemExit(EXIT_TERMINATED)

    previous = signal.signal(signal.SIGTERM, on_sigterm)
    try:
        path.write_text(WINDOW_CONFIG.format(width=window[0], height=window[1]), encoding="utf-8", newline="\n")
        yield
    finally:
        path.unlink(missing_ok=True)
        signal.signal(signal.SIGTERM, previous)


def parse_window(text: str) -> tuple[int, int]:
    parts = text.lower().split("x")
    if len(parts) != 2 or not all(part.isdigit() and int(part) > 0 for part in parts):
        raise argparse.ArgumentTypeError(f"'{text}' is not WxH (for example 720x1280)")
    return int(parts[0]), int(parts[1])


def parse_density(text: str) -> float:
    """A finite positive number; the range a window can have is the engine's to judge."""
    try:
        density = float(text)
    except ValueError:
        density = math.nan
    if not math.isfinite(density) or density <= 0:
        raise argparse.ArgumentTypeError(f"'{text}' is not a pixel density (for example 2)")
    return density


def parse_safe_area(text: str) -> dict[str, float]:
    """Four finite numbers `T,R,B,L` as the `safeArea` of `set_window`; the limits of the insets are the engine's to judge."""
    try:
        insets = [float(part) for part in text.split(",")]
    except ValueError:
        insets = []
    if len(insets) != 4 or not all(math.isfinite(inset) for inset in insets):
        raise argparse.ArgumentTypeError(f"'{text}' is not T,R,B,L (for example 28,52,32,30)")
    return dict(zip(("top", "right", "bottom", "left"), insets))


def scene_short_name(full_name: str) -> str:
    return full_name.split("-", 1)[1]


def parse_scenes(text: str) -> list[str]:
    """The names of `--scenes` (comma-separated, without the NN- prefix); an unknown one is a ShotFailure that lists the known."""
    known = [scene_short_name(name) for name, _ in SCENES]
    names = [part.strip() for part in text.split(",") if part.strip()]
    unknown = [name for name in names if name not in known]
    check(bool(names) and not unknown, f"unknown scene {', '.join(unknown) or '(none given)'}; the scenes are: {', '.join(known)}")
    return names


def run(exe: Path, folder: Path, seed: int, window: tuple[int, int], density: float, safe_area: Optional[dict[str, float]], chosen: list[str] | None, theme: Optional[str],
        language: Optional[str]) -> int:
    """Takes the scenes (all, or the short names in `chosen`); returns how many pictures were written."""
    scenes = [(name, scene) for name, scene in SCENES if chosen is None or scene_short_name(name) in chosen]
    count = 0
    folder.mkdir(parents=True, exist_ok=True)
    port = free_port()
    flags = [] if density == 1.0 else [f"--density={density}"]
    with AppProcess(build_app_command(exe, port, headless=True, manual_clock=True, extra=flags), cwd=exe.parent) as game:
        client = game.connect(port)
        try:
            reported = client.call("status")["window"]["density"]
            check(math.isclose(reported, density, rel_tol=1e-6), f"the game runs at density {reported}, not {density}")
            if safe_area is not None:
                client.call("set_window", {"width": window[0], "height": window[1], "density": density, "safeArea": safe_area})
            if theme is not None:
                choose_theme(client, theme)
            if language is not None:
                choose_language(client, language)
            for name, scene in scenes:
                note = f"{scene(client, seed)}, theme {get_state(client).get('theme')}"
                for path in write_shots(client, folder, name, output_size(window, density), small_only=chosen is not None):
                    print(f"{path.name}: {note}", flush=True)
                    count += 1
            client.call("quit")
        except (ShotFailure, ControlError, ConnectionClosed, OSError) as error:
            raise ShotFailure(f"{error}\n--- game log (tail) ---\n{game.log_tail()}") from error
        finally:
            try:
                client.close()
            except (OSError, ConnectionClosed):
                pass
    return count


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--exe", required=True, type=Path, help="the game executable")
    parser.add_argument("--label", required=True, help="the name of the folder in --out (before, after, ...)")
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT, help=f"the folder of the folders (default {DEFAULT_OUT}); outside every git work tree")
    parser.add_argument("--window", type=parse_window, default=DEFAULT_WINDOW, metavar="WxH",
                        help="the size of the headless window (default %dx%d); another size is made by a temporary config/SDLWindowConfig.xml" % DEFAULT_WINDOW)
    parser.add_argument("--density", type=parse_density, default=1.0, metavar="D",
                        help="output pixels per window unit (default 1): the pictures of the same window on a denser display")
    parser.add_argument("--safe-area", type=parse_safe_area, default=None, metavar="T,R,B,L",
                        help="the insets of the window in window units, as a phone has them (default none)")
    parser.add_argument("--scenes", default=None, metavar="a,b",
                        help="only these scenes (names without the NN- prefix), only the small copy; default all twenty-three, both copies")
    parser.add_argument("--theme", help="the theme id to choose in the page Options before the scenes (default: the theme the game starts with)")
    parser.add_argument("--language", metavar="ID", help="the language (en, ru) to choose in the page Options before the scenes (default: the one the game starts with)")
    parser.add_argument("--seed", type=int, default=1, help="the first seed (scenes that need a state search from here)")
    args = parser.parse_args()

    try:
        chosen = None if args.scenes is None else parse_scenes(args.scenes)
    except ShotFailure as error:  # exit 1 as every failure (argparse would exit 2)
        print(f"FAILED: {error}")
        return EXIT_FAILED
    if not args.exe.is_file():
        print(f"SKIPPED: {args.exe} does not exist")
        return EXIT_SKIPPED
    if not args.label or args.label in (".", "..") or "/" in args.label or "\\" in args.label or os.sep in args.label:
        print(f"FAILED: the label '{args.label}' is not a folder name")
        return EXIT_FAILED
    out = args.out.expanduser().resolve()
    if inside_a_git_work_tree(out):
        print(f"FAILED: {out} lies inside a git work tree; the pictures are never committed")
        return EXIT_FAILED

    folder = out / args.label
    try:
        with temporary_window_config(args.window), temporary_save_folder():
            count = run(args.exe.resolve(), folder, args.seed, args.window, args.density, args.safe_area, chosen, args.theme, args.language)  # the game runs with its own directory as the working directory
    except (ShotFailure, AppLaunchError, OSError) as error:
        print(f"FAILED: {error}")
        return EXIT_FAILED
    print(f"DONE: {count} pictures in {folder}")
    return EXIT_DONE


if __name__ == "__main__":
    sys.exit(main())
