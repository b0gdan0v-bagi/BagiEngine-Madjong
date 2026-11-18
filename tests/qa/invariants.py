"""The invariants of Mahjong for tools/qa (the contract is `engine/tools/qa/CLAUDE.md`, "A game's invariants module").

Standard library only. The module is loaded by path and may import `bagi_qa_checks` alone; the checks over `ui_tree` and the named
positions are `mahjong_ui_checks.py` and `positions.py`, which a charter script imports itself (`tests/qa/` on `sys.path`).

The state is the answer of `get_state`: `{game, version, state}`, the shape of `src/Mahjong/MahjongStateJson.cpp`. Names of the
violations are stable, a reproduction is matched by them.

Choices a reader would otherwise have to guess:

* **Points.** The state does not carry `startingScore` and `set_state` may begin with any scores, so the four scores add up to
  the sum of `previous` while the match goes on, and only a state that begins a match (no `previous`, or `handsPlayed` went down
  or up by more than one: a hand ends only through `next_hand`) is compared with `4 * STARTING_SCORE`, and only when
  `handsPlayed` is 0 and the four scores are equal. A `set_state` with other scores that keeps `handsPlayed` is taken for the
  same match: a charter that does it starts its checks again. In `hand_over` the scores of the seats are those before the hand is
  settled (the settlement is applied by `next_hand`); in `match_over` they include it. `result.scores` are not match scores but
  what each hand is worth on its own (`breakdown.score`), the payments are `result.deltas`.
* **Tiles.** The tiles the state shows, plus the loose reserve and the dead wall that the rules keep out of it, make one set
  (`Game/Wall.h`, `Game/HandModel.cpp`):

      own hand + concealedCount of the other seats       (for a spectator: concealedCount of all four)
    + the tiles of every meld listed in `melds`          (a chow or pung 3, a kong 4; the viewer's concealed kongs are listed)
    + 4 * the concealed kongs that are not listed        (`concealedKongs` of the other seats: counted, never named)
    + `bonus` of every seat                              (flowers and seasons laid open, only with flowers)
    + `discards`                                         (the pile: a claimed discard has left it, the pending one is in it)
    + `wall`                                             (the live wall, `Wall::LiveCount`)
    + the loose reserve                                  (`kLooseTiles`; refilled from the live tail, so fewer only when `wall` is 0)
    + the dead wall                                      (`kDeadWallTiles`, never drawn)

  equals 136, or 144 with flowers (the state does not say which, so the sum must be one of the two).
* **Who holds what.** Whether a listed action is accepted, and that `hand_over` lists only `next_hand` and `match_over` nothing,
  are facts of `list_actions`, which this module never sees (`check_action` gets the actions the charter performed): a charter's
  helper holds them.
"""

import json
from collections import Counter

from bagi_qa_checks import Move, Violation

STARTING_SCORE = 2000
SEAT_COUNT = 4
SCORE_STEP = 10
# The sets of tiles: 136 without flowers, 144 with them (`BuildTileSet`)
TILE_SET_SIZES = (136, 144)
DEAD_WALL_TILES = 14
LOOSE_TILES = 2
KONG_TILES = 4

PHASES = ("playing", "hand_over", "match_over")
PLAYING, MATCH_OVER = PHASES[0], PHASES[2]
TURN_PHASES = ("discard", "claim", "rob_kong", "finished")
WINDOW_PHASES = ("claim", "rob_kong")
RESULT_KINDS = ("win", "drawn")

STATE_KEYS = {"phase", "seat", "seatWind", "roundWind", "east", "level", "levels", "hand", "turn", "seats", "discards", "wall", "handsPlayed", "handsTotal", "version"}
TURN_KEYS = {"phase", "current", "pendingTile", "yourTurn"}
SEAT_KEYS = {"kind", "wind", "score", "concealedCount", "melds", "concealedKongs", "bonus", "discardCount", "calling"}
RESULT_KEYS = {"kind", "winner", "winningTile", "source", "from", "loose", "lastLiveTile", "seats", "scores", "deltas"}
RESULT_SEAT_KEYS = {"concealed", "melds", "bonus", "breakdown"}
BREAKDOWN_KEYS = {"won", "lines", "points", "doubles", "raw", "score", "limitHand"}
MELD_KEYS = {"kind", "tiles", "concealed"}
# The seat entry's lists that are public; every other list in it would be somebody's tiles
SEAT_PUBLIC_LISTS = {"melds", "bonus"}

PLAYABLE_TILES = frozenset([f"{rank}{suit}" for suit in "psm" for rank in range(1, 10)] + ["Ew", "Sw", "Ww", "Nw", "Rd", "Wd", "Gd"])
BONUS_TILES = frozenset([f"{kind}{number}" for kind in "FT" for number in range(1, 5)])

# Reset forms of the monkey: the four seat setups, the short match and a weak, a middle and the strongest computer
RESET_SEATS = ("PCCC", "PPCC", "PPPC", "CCCC")
RESET_HANDS = 8
RESET_LEVELS = (1, 5, 10)
RESET_KIND = "reset"
RESET_METHOD = "reset"

# `check_ui_tree` of the engine flags every canvas that is not `laidOut`, whether it is shown or not, and a hidden screen that has never
# been shown (`Setup`, `Rules`, `HandOver`, ...) is not laid out yet. That is the engine's check being too wide, not a bug of the game,
# but the entry also hides a canvas that IS shown and not laid out: `mahjong_ui_checks.ui_findings` flags that case under its own name
# (`ui.visible_not_laid_out`). Remove the entry when the engine's check skips canvases with `visible: false`.
KNOWN_DEVIATIONS: set[str] = {"generic.ui_not_laid_out"}


def is_int(value):
    return isinstance(value, int) and not isinstance(value, bool)


def is_tile_list(value, names):
    return isinstance(value, list) and all(isinstance(tile, str) and tile in names for tile in value)


def check_state(answer, previous):
    """The state has its shape; shows only what its viewer may see; keeps the points, the hands and the 136 or 144 tiles."""
    shape = _check_shape(answer)
    if shape:
        return shape
    state = answer["state"]
    found = []
    found.extend(_check_points(state, previous["state"] if _is_answer(previous) and not _check_shape(previous) else None))
    found.extend(_check_peeking(state))
    found.extend(_check_tile_count(state))
    found.extend(_check_hands(state))
    return found


def check_action(action, result, before, after):
    """A refused action changes nothing, the version included; an accepted one moves the version, says the phase the state shows and
    shows what it did (a discard leaves the hand, `next_hand` settles the hand `result` showed).

    `result` is the whole answer of `perform_action` (`{game, outcome, version}`) or None when it was refused; `before` and `after` are
    the `get_state` answers around it.
    """
    # A malformed answer is the finding of `check_state`, which sees every answer; here it only means there is nothing to compare
    if _check_shape(before) or _check_shape(after):
        return []
    state_before, state_after = before["state"], after["state"]
    if result is None:
        if before.get("version") != after.get("version") or state_before != state_after:
            return [Violation("refused_action_changed_state", f"{action!r} was refused, the state went from version {before.get('version')} to {after.get('version')}")]
        return []
    found = []
    if is_int(before.get("version")) and is_int(after.get("version")) and after["version"] == before["version"]:
        found.append(Violation("accepted_action_kept_version", f"{action!r} was accepted and the version stayed {before['version']}"))
    outcome = result.get("outcome") if isinstance(result, dict) else None
    if not isinstance(outcome, dict):
        return found + [Violation("state_shape", f"the answer of {action!r} has no outcome object: {result!r}")]
    if outcome.get("phase") != state_after.get("phase"):
        found.append(Violation("outcome_phase_differs", f"the outcome of {action!r} says phase {outcome.get('phase')!r}, the state after it {state_after.get('phase')!r}"))
    action_type = action.get("type") if isinstance(action, dict) else None
    if action_type == "next_hand":
        found.extend(_check_settlement(outcome, state_before, state_after))
    elif action_type == "discard":
        found.extend(_check_discard(action, state_before, state_after))
    return found


def monkey_moves(answer, moves):
    """The generic moves, plus a `reset` per seat setup and computer level; sorted and without duplicates.

    Nothing is dropped: no generic move of Mahjong is too slow for a walk.
    """
    resets = [
        Move(RESET_KIND, RESET_METHOD, {"seats": seats, "hands": RESET_HANDS, "level": level}, f"reset {seats} level {level}")
        for seats in RESET_SEATS
        for level in RESET_LEVELS
    ]
    unique = {(move.kind, move.method, json.dumps(move.params, sort_keys=True)): move for move in list(moves) + resets}
    return [unique[key] for key in sorted(unique)]


def _is_answer(answer):
    return isinstance(answer, dict) and isinstance(answer.get("state"), dict)


def _shape(what, message):
    return Violation("state_shape", f"{what}: {message}")


def _missing(found, expected, what):
    """A `state_shape` violation when `found` is not an object or lacks a key of `expected`, else None."""
    if not isinstance(found, dict):
        return _shape(what, "is not an object")
    lacking = sorted(expected - set(found))
    return _shape(what, f"lacks the keys {lacking}") if lacking else None


def _check_shape(answer):
    """Everything the later checks read is there with its type, so they never raise."""
    if not _is_answer(answer):
        return [_shape("get_state", f"has no state object: {answer!r}")]
    state = answer["state"]
    found = []

    def need(problem):
        if problem is not None:
            found.append(problem)

    need(_missing(state, STATE_KEYS, "the state"))
    if found:
        return found
    if not is_int(answer.get("version")):
        found.append(_shape("the answer", f"version {answer.get('version')!r} is not an integer"))
    if state["phase"] not in PHASES:
        found.append(_shape("the state", f"unknown phase {state['phase']!r}"))
    if (state["phase"] == PLAYING) == ("result" in state):
        found.append(Violation("peek_result", "a result while the hand is played") if state["phase"] == PLAYING else _shape("the state", f"phase {state['phase']} has no result"))
    for key in ("wall", "handsPlayed", "handsTotal"):
        if not is_int(state[key]):
            found.append(_shape("the state", f"{key} {state[key]!r} is not an integer"))
    if not is_tile_list(state["hand"], PLAYABLE_TILES):
        found.append(_shape("the state", f"hand {state['hand']!r} is not a list of tile names"))
    need(_missing(state["turn"], TURN_KEYS, "the turn"))
    if isinstance(state["turn"], dict) and state["turn"].get("phase") not in TURN_PHASES:
        found.append(_shape("the turn", f"unknown phase {state['turn'].get('phase')!r}"))
    discards = state["discards"]
    if not isinstance(discards, list) or not all(isinstance(entry, dict) and entry.get("tile") in PLAYABLE_TILES for entry in discards):
        found.append(_shape("the state", f"discards {discards!r} is not a list of {{tile, seat}}"))
    seats = state["seats"]
    if not isinstance(seats, list) or len(seats) != SEAT_COUNT:
        return found + [_shape("the state", f"seats is not a list of {SEAT_COUNT}")]
    for index, seat in enumerate(seats):
        found.extend(_seat_shape(seat, f"seat {index}"))
    if "result" in state:
        found.extend(_result_shape(state["result"]))
    return found


def _seat_shape(seat, what):
    problem = _missing(seat, SEAT_KEYS, what)
    if problem is not None:
        return [problem]
    found = []
    for key in ("score", "concealedCount", "concealedKongs", "discardCount"):
        if not is_int(seat[key]):
            found.append(_shape(what, f"{key} {seat[key]!r} is not an integer"))
    if not is_tile_list(seat["bonus"], BONUS_TILES):
        found.append(_shape(what, f"bonus {seat['bonus']!r} is not a list of bonus tiles"))
    if not isinstance(seat["melds"], list):
        return found + [_shape(what, "melds is not a list")]
    for meld in seat["melds"]:
        if _missing(meld, MELD_KEYS, f"{what} meld") is not None or not is_tile_list(meld["tiles"], PLAYABLE_TILES):
            found.append(_shape(what, f"a meld has no tiles: {meld!r}"))
    return found


def _result_shape(result):
    problem = _missing(result, RESULT_KEYS, "the result")
    if problem is not None:
        return [problem]
    found = []
    if result["kind"] not in RESULT_KINDS:
        found.append(_shape("the result", f"unknown kind {result['kind']!r}"))
    for key in ("scores", "deltas"):
        if not (isinstance(result[key], list) and len(result[key]) == SEAT_COUNT and all(is_int(value) for value in result[key])):
            found.append(_shape("the result", f"{key} {result[key]!r} is not four integers"))
    if not isinstance(result["seats"], list) or len(result["seats"]) != SEAT_COUNT:
        return found + [_shape("the result", "has not four hands")]
    for index, hand in enumerate(result["seats"]):
        problem = _missing(hand, RESULT_SEAT_KEYS, f"hand {index} of the result")
        if problem is not None:
            found.append(problem)
            continue
        found.append(_missing(hand["breakdown"], BREAKDOWN_KEYS, f"breakdown {index}"))
        if not is_tile_list(hand["concealed"], PLAYABLE_TILES):
            found.append(_shape(f"hand {index} of the result", f"concealed {hand['concealed']!r} is not a list of tile names"))
    return [problem for problem in found if problem is not None]


def _scores(state):
    return [seat["score"] for seat in state["seats"]]


def _check_points(state, previous):
    scores = _scores(state)
    found = []
    if any(score % SCORE_STEP for score in scores):
        found.append(Violation("score_not_multiple_of_ten", f"a score is not a multiple of {SCORE_STEP}: {scores}"))
    played = state["handsPlayed"]
    continues = previous is not None and 0 <= played - previous["handsPlayed"] <= 1
    if continues:
        before = sum(_scores(previous))
        if sum(scores) != before:
            found.append(Violation("score_sum_changed", f"the scores {_scores(previous)} (sum {before}) became {scores} (sum {sum(scores)}) in the same match"))
    elif played == 0 and len(set(scores)) == 1 and sum(scores) != SEAT_COUNT * STARTING_SCORE:
        found.append(Violation("score_sum_start", f"a match began with the scores {scores}, not {SEAT_COUNT} x {STARTING_SCORE}"))
    return found


def _check_peeking(state):
    found = []
    seat, hand, seats = state["seat"], state["hand"], state["seats"]
    if seat is None:
        if hand != []:
            found.append(Violation("peek_spectator_hand", f"a spectator's state carries a hand: {hand}"))
    elif not (is_int(seat) and 0 <= seat < SEAT_COUNT):
        return [_shape("the state", f"seat {seat!r} is neither a seat nor null")]
    elif len(hand) != seats[seat]["concealedCount"]:
        found.append(Violation("peek_hand_size", f"seat {seat} shows {len(hand)} tiles in its hand and concealedCount {seats[seat]['concealedCount']}"))
    for index, entry in enumerate(seats):
        lists = sorted(key for key, value in entry.items() if isinstance(value, list) and key not in SEAT_PUBLIC_LISTS)
        if lists:
            found.append(Violation("peek_seat_tiles", f"seat {index} carries the lists {lists}"))
        if index != seat and any(meld["concealed"] for meld in entry["melds"]):
            found.append(Violation("peek_concealed_meld", f"seat {index} names a concealed meld: {entry['melds']}"))
    turn = state["turn"]
    in_window = turn["phase"] in WINDOW_PHASES
    pending = turn["pendingTile"]
    if in_window != (isinstance(pending, str) and pending in PLAYABLE_TILES) or (not in_window and pending is not None):
        found.append(Violation("pending_tile_mismatch", f"the turn is in phase {turn['phase']!r} and pendingTile is {pending!r}"))
    return found


def _check_tile_count(state):
    seat, seats = state["seat"], state["seats"]
    shown = state["wall"] + len(state["discards"])
    for index, entry in enumerate(seats):
        own = index == seat
        shown += len(state["hand"]) if own else entry["concealedCount"]
        listed_concealed = 0
        for meld in entry["melds"]:
            shown += len(meld["tiles"])
            listed_concealed += bool(meld["concealed"])
        shown += KONG_TILES * (entry["concealedKongs"] - listed_concealed) + len(entry["bonus"])
    reserve = [size - shown - DEAD_WALL_TILES for size in TILE_SET_SIZES]
    allowed = (LOOSE_TILES,) if state["wall"] > 0 else range(LOOSE_TILES + 1)
    if not any(loose in allowed for loose in reserve):
        return [
            Violation(
                "tile_count",
                f"the state shows {shown} tiles with {state['wall']} in the live wall; with the dead wall ({DEAD_WALL_TILES}) and a loose reserve of {list(allowed)} that is not one of {TILE_SET_SIZES}",
            )
        ]
    return []


def _check_hands(state):
    found = []
    played, total, phase = state["handsPlayed"], state["handsTotal"], state["phase"]
    if not 0 <= played <= total:
        found.append(Violation("hands_out_of_range", f"handsPlayed {played} is not in 0..{total}"))
    elif (phase == MATCH_OVER) != (played == total):
        found.append(Violation("hands_match_over", f"phase {phase} with handsPlayed {played} of {total}"))
    result = state.get("result")
    if result is None:
        return found
    if sum(result["deltas"]):
        found.append(Violation("result_deltas", f"the payments do not add up to zero: {result['deltas']}"))
    own_scores = [hand["breakdown"].get("score") for hand in result["seats"]]
    if own_scores != result["scores"]:
        found.append(Violation("result_scores", f"result.scores {result['scores']} differ from the breakdowns {own_scores}"))
    for index, hand in enumerate(result["seats"]):
        shown = state["seats"][index]
        if len(hand["concealed"]) != shown["concealedCount"] or (index == state["seat"] and hand["concealed"] != state["hand"]):
            found.append(Violation("result_hand_differs", f"the result shows {hand['concealed']} for seat {index}, the state {shown['concealedCount']} tiles and hand {state['hand']}"))
    return found


def _check_settlement(outcome, state_before, state_after):
    result = state_before.get("result")
    settlement = outcome.get("settlement")
    if not isinstance(result, dict) or not isinstance(settlement, dict):
        return [Violation("settlement_missing", f"next_hand was accepted with the result {result!r} before it and the settlement {settlement!r}")]
    found = []
    if settlement.get("deltas") != result["deltas"] or settlement.get("scores") != result["scores"]:
        found.append(Violation("settlement_differs_result", f"next_hand settled {settlement}, the result shown was deltas {result['deltas']} scores {result['scores']}"))
    expected = [score + delta for score, delta in zip(_scores(state_before), result["deltas"])]
    if _scores(state_after) != expected:
        found.append(Violation("settlement_not_applied", f"the scores were {_scores(state_before)}, the deltas {result['deltas']}, and became {_scores(state_after)}"))
    return found


def _check_discard(action, state_before, state_after):
    """A person's discard: the seat's `discardCount` grows, and its hand loses that one tile and gains at most one draw.

    Only while the same seat is the viewer (a hot seat hands the table to the next person). The draw is the only way in: the
    computers play after the discard and a person's own claim is another action.
    """
    seat = state_before["seat"]
    if seat is None or state_after["seat"] != seat or not isinstance(action.get("tile"), str):
        return []
    found = []
    counted = state_before["seats"][seat]["discardCount"], state_after["seats"][seat]["discardCount"]
    if counted[1] != counted[0] + 1:
        found.append(Violation("discard_not_counted", f"seat {seat} discarded {action['tile']}, its discardCount went {counted[0]} -> {counted[1]}"))
    kept = Counter(state_before["hand"])
    kept[action["tile"]] -= 1
    after = Counter(state_after["hand"])
    gained = len(state_after["hand"]) - (len(state_before["hand"]) - 1)
    if kept[action["tile"]] < 0 or any(after[tile] < count for tile, count in kept.items()) or gained not in (0, 1):
        found.append(Violation("discard_hand_differs", f"seat {seat} discarded {action['tile']} from {state_before['hand']} and holds {state_after['hand']}"))
    return found
