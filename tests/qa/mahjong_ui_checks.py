"""Checks over a `ui_tree` answer against the state, which `invariants.py` cannot make (`check_state` never sees the tree).

Pure functions, no I/O: a charter script imports this module through `sys.path` (`tests/qa/`) and raises each finding with
`session.flag(f.name, f.message, f.details, expect=f.expect)`. `expect` is the expectation of the line that shows the finding (the
`ui_tree` call): it fails while the bug is there.

The tree has to be one taken after the scene read the game (`SETTLE_FRAMES` frames and the end of a screen's show, as `screens_shown` of
`tests/control_smoke.py` does), or a screen just opened is "not shown yet". `state` is the `get_state` answer or its `state`.
"""

from typing import Any, NamedTuple

SEAT_COUNT = 4
ENGLISH = "en"

# The pages of the score table and of the standings are shown exactly while the game is in that phase
HAND_OVER_CANVASES = ("HandOver", "HandOverAction")
MATCH_OVER_CANVASES = ("MatchOver",)
# `perform_action`, `reset` and `set_state` close the screens a person opened (`src/Mahjong/CLAUDE.md`)
CLOSED_BY_CONTROL = ("Setup", "Rules", "RulesAction", "Options")
HAND_OVER, MATCH_OVER = "hand_over", "match_over"
ROUNDS_PER_MATCH = 4  # `kRoundsPerMatch` of `Game/Match.h`

NAME_CANVAS_MISSING = "ui.canvas_missing"
NAME_ELEMENT_MISSING = "ui.element_missing"
NAME_SCREEN_SHOWN = "ui.screen_shown_wrongly"
NAME_SCREEN_OPEN = "ui.screen_open_after_control"
NAME_LABEL = "ui.label_differs"
NAME_NEW_ISSUE = "ui.new_issue"
NAME_NOT_LAID_OUT = "ui.visible_not_laid_out"

# The `issues` of a canvas that are the game's layout in a window, not bugs: each `{"width", "height", "userScale", "canvas", "issue"}`
# (the window as `status.window` gives it, `issue` the kind of the validator's issue). Nothing is written about one yet, so the narrow
# windows' charter shows what the live tree says; an entry is added only with its reason.
KNOWN_UI_ISSUES: list[dict[str, Any]] = []


class UiFinding(NamedTuple):
    name: str
    message: str
    details: dict[str, Any]
    expect: dict[str, Any] | None


def ui_findings(tree, state, language, after_control_action):
    """What disagrees between the screen and the game: the screens that come and go, and the HUD's labels by screen position.

    `language` is the id of the string table (`en`: a label is compared whole; any other: only its numbers, the words and the wind
    letter being the string table's). `after_control_action` is true when the last call was a `perform_action`, `reset` or `set_state`.
    """
    state = _state_of(state)
    canvases = {canvas.get("node"): (index, canvas) for index, canvas in enumerate(tree.get("canvases", []))}
    findings = []
    findings += _shown_not_laid_out(tree)
    findings += _screens(canvases, state, after_control_action)
    findings += _labels(tree, state, language)
    return findings


def unexpected_ui_issues(tree, window):
    """One finding per canvas of `tree` whose `issues` are not all in `KNOWN_UI_ISSUES` for `window` (`status.window`: width, height, userScale)."""
    findings = []
    for index, canvas in enumerate(tree.get("canvases", [])):
        new = [issue for issue in canvas.get("issues") or [] if not _is_known(window, canvas.get("node"), issue)]
        if new:
            node = canvas.get("node")
            kinds = ", ".join(str(issue.get("kind", "issue")) for issue in new)
            findings.append(
                UiFinding(
                    NAME_NEW_ISSUE,
                    f"the canvas '{node}' has layout issues in the window {_window_text(window)}: {kinds}",
                    {"canvas": node, "issues": new, "window": dict(window)},
                    {"pointers": {f"/canvases/{index}/issues": []}},
                )
            )
    return findings


def _shown_not_laid_out(tree):
    """A canvas that is shown and not laid out.

    `generic.ui_not_laid_out` is in `KNOWN_DEVIATIONS` of `invariants.py` (the engine's check flags a hidden canvas that was never shown
    too), which would hide this case; this is the same check for the canvases that matter.
    """
    findings = []
    for index, canvas in enumerate(tree.get("canvases", [])):
        if canvas.get("visible") and not canvas.get("laidOut"):
            node = canvas.get("node", f"#{index}")
            findings.append(
                UiFinding(
                    NAME_NOT_LAID_OUT,
                    f"the canvas '{node}' is shown and not laid out",
                    {"canvas": node},
                    {"pointers": {f"/canvases/{index}/laidOut": True}},
                )
            )
    return findings


def _is_known(window, node, issue):
    for known in KNOWN_UI_ISSUES:
        if known["canvas"] == node and known["issue"] == issue.get("kind") and all(known.get(key) == window.get(key) for key in ("width", "height", "userScale")):
            return True
    return False


def _window_text(window):
    return f"{window.get('width')} x {window.get('height')} at user scale {window.get('userScale', 1.0)}"


def _state_of(answer):
    return answer["state"] if "state" in answer and "phase" not in answer else answer


def _screens(canvases, state, after_control_action):
    findings = []
    wanted = [(node, state["phase"] == HAND_OVER) for node in HAND_OVER_CANVASES]
    wanted += [(node, state["phase"] == MATCH_OVER) for node in MATCH_OVER_CANVASES]
    for node, shown in wanted:
        if node not in canvases:
            findings.append(_missing_canvas(node))
            continue
        index, canvas = canvases[node]
        if bool(canvas.get("visible")) != shown:
            what = "is not shown" if shown else "is shown"
            findings.append(
                UiFinding(
                    NAME_SCREEN_SHOWN,
                    f"the screen '{node}' {what} in the phase '{state['phase']}'",
                    {"canvas": node, "phase": state["phase"], "visible": canvas.get("visible")},
                    {"pointers": {f"/canvases/{index}/visible": shown}},
                )
            )
    if after_control_action:
        for node in CLOSED_BY_CONTROL:
            if node not in canvases:
                findings.append(_missing_canvas(node))
                continue
            index, canvas = canvases[node]
            if canvas.get("visible"):
                findings.append(
                    UiFinding(
                        NAME_SCREEN_OPEN,
                        f"the screen '{node}' is still open after a control action",
                        {"canvas": node},
                        {"pointers": {f"/canvases/{index}/visible": False}},
                    )
                )
    return findings


def _missing_canvas(node):
    return UiFinding(NAME_CANVAS_MISSING, f"the tree has no canvas '{node}'", {"canvas": node}, None)


def _labels(tree, state, language):
    findings = []
    hands_per_round = max(1, state["handsTotal"] // ROUNDS_PER_MATCH)
    hand_in_round = min(state["handsPlayed"], state["handsTotal"] - 1) % hands_per_round + 1
    bottom = state["seat"] if state["seat"] is not None else 0
    english = language == ENGLISH

    # (element, the whole text in English, the number a text must end with in every language)
    wanted = [
        ("PanelRound", f"{state['roundWind']} {hand_in_round}", str(hand_in_round)),
        ("PanelWall", f"Wall {state['wall']}", str(state["wall"])),
    ]
    for position in range(SEAT_COUNT):
        seat = (bottom + position) % SEAT_COUNT
        score = str(state["seats"][seat]["score"])
        wanted.append((f"PanelSeat{position}", f"{state['seats'][seat]['wind'][0]} {score}", score))
    for name, whole, number in wanted:
        findings += _label(tree, name, whole if english else None, number)
    for position in range(SEAT_COUNT):
        seat = (bottom + position) % SEAT_COUNT
        number = str(seat + 1)
        findings += _label(tree, f"PlateName{position}", f"Seat {number}" if english else None, number, contains=True)
    return findings


def _label(tree, name, whole, number, contains=False):
    """`whole` (None in another language) must equal the text, or be in it with `contains`; else the text must end with the whole number `number` (or hold it with `contains`)."""
    found = _find(tree, name)
    if found is None:
        return [UiFinding(NAME_ELEMENT_MISSING, f"the tree has no element '{name}'", {"element": name}, None)]
    pointer, element = found
    text = element.get("text")
    text = text if isinstance(text, str) else ""
    words = text.split()
    if whole is not None:
        good = whole in text if contains else text == whole
        wanted = whole
    else:
        good = number in words if contains else bool(words) and words[-1] == number
        wanted = f"a text with the number {number}"
    if good:
        return []
    expect = {"pointers": {pointer + "/text": whole}} if whole is not None and not contains else None
    message = f"the label '{name}' says '{text}', the state says {wanted}"
    return [UiFinding(NAME_LABEL, message, {"element": name, "text": text, "wanted": wanted}, expect)]


def _find(tree, name):
    """(the JSON pointer of the first element called `name`, the element) in the canvases of `tree`, or None."""

    def search(element, pointer):
        if element.get("name") == name:
            return pointer, element
        for index, child in enumerate(element.get("children", [])):
            found = search(child, f"{pointer}/children/{index}")
            if found is not None:
                return found
        return None

    for canvas_index, canvas in enumerate(tree.get("canvases", [])):
        for index, element in enumerate(canvas.get("elements", [])):
            found = search(element, f"/canvases/{canvas_index}/elements/{index}")
            if found is not None:
                return found
    return None
