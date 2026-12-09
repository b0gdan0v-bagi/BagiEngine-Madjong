#!/usr/bin/env python3
"""Smoke test of the tutorial of Mahjong: starts BagiMahjong with --control, headless on the manual clock, and plays the guided first hand
over the control API as a player does (ctest entry BagiMahjongTutorialSmoke).

    python3 tests/tutorial_smoke.py --exe build/macos-debug/bin/BagiMahjong

The first start offers the tutorial; `ui_click` on Next accepts it, and every step is then done by `click_at` on the `target` that
`tutorial_state` gives, or by Next. The steps have to come in the order of config/MahjongTutorial.xml, the tutorial has to end completed with
`Setup` open, and the log has to be clean. The hand is replayed by `tutorial_start` and left by `tutorial_skip`; a restart on the same save
folder offers nothing. Saves and match logs go to temporary folders.
Exit code: 0 passed, 1 failed, 77 skipped (the executable does not exist; ctest reads 77 as "skipped").
"""

import argparse
import os
import shutil
import sys
import tempfile
import xml.etree.ElementTree as ElementTree
from pathlib import Path
from typing import Any

ROOT = Path(__file__).resolve().parents[1]
ENGINE_DIR = Path(os.environ.get("BAGI_ENGINE_DIR") or ROOT / "engine")
sys.path.insert(0, str(ENGINE_DIR / "tools" / "control"))

from bagi_session import GameSession  # noqa: E402

EXIT_PASSED = 0
EXIT_FAILED = 1
EXIT_SKIPPED = 77
SAVE_DIR_VARIABLE = "BAGI_MAHJONG_SAVE_DIR"  # src/Mahjong/Save/MatchSaveStore.h
LOG_DIR_VARIABLE = "BAGI_MAHJONG_LOG_DIR"  # src/Mahjong/MatchLogWriter.h
STEPS_FILE = ROOT / "config" / "MahjongTutorial.xml"
OFFER = "offer"
GUIDED_HAND = "firstHand"
WAITING_STEPS = {"others", "waitChow", "waitKong", "waitWin"}  # the computers play, there is nothing to press
NEXT_BUTTON = "TutorialNext"
FRAME_SECONDS = 0.25  # the longest frame the engine allows (Time::kMaxFrameTime): a few of them are one step of a computer
SETTLE_FRAMES = 4  # a press is applied at the next update, the step that follows is active the update after and drawn with it
FRAME_LIMIT = 1000  # far more frames than the guided hand takes


def check(condition: bool, message: str) -> None:
    if not condition:
        raise AssertionError(message)


def steps_of(tutorial: str) -> list[str]:
    found = ElementTree.parse(STEPS_FILE).getroot().find(f"./tutorials/tutorial[@id='{tutorial}']")
    check(found is not None, f"{STEPS_FILE.name} has no tutorial {tutorial}")
    return [step.get("id", "") for step in found.findall("./steps/step")]


def settle(session: GameSession, frames: int = SETTLE_FRAMES) -> dict[str, Any]:
    session.step(frames, FRAME_SECONDS)
    return session.call("tutorial_state")


def record_of(state: dict[str, Any], tutorial: str) -> str:
    return next(entry["state"] for entry in state["tutorials"] if entry["id"] == tutorial)


def canvas_is_open(session: GameSession, node: str) -> bool:
    tree = session.call("ui_tree")
    return next(canvas for canvas in tree["canvases"] if canvas["node"] == node)["visible"]


def setup_is_open(session: GameSession) -> bool:
    return canvas_is_open(session, "Setup")


def home_is_open(session: GameSession) -> bool:
    return canvas_is_open(session, "Home")


def press_next(session: GameSession) -> None:
    clicked = session.call("ui_click", {"name": NEXT_BUTTON})
    check(clicked["consumed"] and clicked["action"] == NEXT_BUTTON, f"the click on Next was not taken: {clicked}")


def press_target(session: GameSession, state: dict[str, Any]) -> None:
    target = state["target"]
    session.call("click_at", {"x": target["x"] + target["w"] / 2, "y": target["y"] + target["h"] / 2})


def play_the_guided_hand(session: GameSession, state: dict[str, Any]) -> list[str]:
    """Does what each active step asks of a player until the runner is idle; the ids of the steps in the order they were shown."""
    seen: list[str] = []
    for _ in range(FRAME_LIMIT):
        if state["phase"] == "idle":
            return seen
        if state["phase"] == "active":
            step = state["step"]
            if not seen or seen[-1] != step:
                seen.append(step)
                print(f"  {step}: {state['text']}", flush=True)
                check("target" in state, f"the step {step} points at nothing")
            if state["confirm"]:
                press_next(session)
            elif step not in WAITING_STEPS:
                press_target(session, state)
        state = settle(session, 1)
    raise AssertionError(f"the hand stands at {state.get('step')} after {FRAME_LIMIT} frames: {seen}")


def check_log(session: GameSession) -> None:
    session.quit()  # the game's stdout is block-buffered: a Warning is in its log for sure only after it has exited
    problems = session.log_problems()
    check(problems == [], f"the log has problems: {problems[:5]}")


def play_first_start(session: GameSession) -> None:
    state = settle(session)
    check(state["attached"] and state.get("tutorial") == OFFER and state["phase"] == "active", f"a first start offers no tutorial: {state}")
    check("target" in state, "the offer points at nothing")
    check(home_is_open(session), "the offer is not over Home")
    press_next(session)
    state = settle(session)
    check(state.get("tutorial") == GUIDED_HAND, f"Next did not begin the guided hand: {state}")

    seen = play_the_guided_hand(session, state)
    check(seen == steps_of(GUIDED_HAND), f"the steps came as {seen}")
    state = settle(session)
    check(record_of(state, GUIDED_HAND) == "completed" and record_of(state, OFFER) == "completed", f"the tutorial is not completed: {state['tutorials']}")
    check(setup_is_open(session), "the seat choice is not open after the tutorial")

    session.call("tutorial_start", {"id": GUIDED_HAND, "replay": True})
    state = settle(session)
    check(state.get("step") == steps_of(GUIDED_HAND)[0], f"a replay does not begin at the first step: {state}")
    check(not setup_is_open(session), "the replay is under the seat choice")
    session.call("tutorial_skip")
    state = settle(session)
    check(state["phase"] == "idle" and record_of(state, GUIDED_HAND) == "skipped", f"after a skip: {state}")
    check(setup_is_open(session), "the seat choice is not open after a skip")


def play_restart(session: GameSession) -> None:
    state = settle(session)
    check(state["attached"] and state["phase"] == "idle", f"a restart offers a tutorial again: {state}")
    check(record_of(state, OFFER) == "completed", f"the answer to the offer was not saved: {state['tutorials']}")
    check(home_is_open(session), "Home is not open at the start")


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--exe", type=Path, required=True, help="the game executable")
    arguments = parser.parse_args()
    if not arguments.exe.is_file():
        print(f"SKIPPED: {arguments.exe} does not exist")
        return EXIT_SKIPPED

    # The game saves the progress and logs its matches: both go to folders of this run, never to the owner's `saves/` and `logs/`
    save_dir = tempfile.mkdtemp(prefix="bagi-mahjong-tutorial-saves-")
    log_dir = tempfile.mkdtemp(prefix="bagi-mahjong-tutorial-logs-")
    os.environ[SAVE_DIR_VARIABLE] = save_dir
    os.environ[LOG_DIR_VARIABLE] = log_dir
    session = GameSession()
    try:
        for name, scenario in (("a first start", play_first_start), ("a restart", play_restart)):
            print(f"{name}: running", flush=True)
            session.launch(exe=str(arguments.exe.resolve()))
            scenario(session)
            check_log(session)
    except AssertionError as error:
        print(f"FAILED: {error}")
        return EXIT_FAILED
    finally:
        session.close()
        shutil.rmtree(save_dir, ignore_errors=True)
        shutil.rmtree(log_dir, ignore_errors=True)
    print("PASSED")
    return EXIT_PASSED


if __name__ == "__main__":
    sys.exit(main())
