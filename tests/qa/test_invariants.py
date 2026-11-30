"""The invariants of Mahjong against real answers of the game (`real_states.py`) and states made from them by one change each: no game, no build."""

import json
import unittest

import real_states as real
from qa_support import INVARIANTS, REPOSITORY, bagi_qa_checks, edited, names

import bagi_qa_scene_file  # the engine's, on `sys.path` only after qa_support

TRUE_STATES = {
    "persons turn": real.PERSONS_TURN,
    "claim window": real.CLAIM_WINDOW,
    "robbing window": real.ROB_WINDOW,
    "robbed hand": real.ROBBED_HAND_OVER,
    "last hand of the match": real.LIMIT_HAND_OVER,
    "match over": real.MATCH_OVER,
    "spectator table": real.SPECTATOR_HAND_OVER,
    "drawn hand": real.DRAWN_HAND_OVER,
    "flowers": real.FLOWERS_TURN,
    "own concealed kong": real.KONG_OWN,
    "a concealed kong seen from another seat": real.KONG_OTHER_VIEW,
}


# The tile the person of PERSONS_TURN discards in the tests of the actions (the last of its sorted hand, so not the first)
TILE = real.PERSONS_TURN["state"]["hand"][-1]


def check(state, previous=None):
    return names(INVARIANTS.check_state(state, previous))


class TrueStatesTest(unittest.TestCase):
    def test_a_real_state_gives_no_violation(self):
        for what, answer in TRUE_STATES.items():
            with self.subTest(what):
                self.assertEqual(check(answer), [])
                self.assertEqual(check(answer, answer), [])

    def test_the_hand_that_ends_the_match_keeps_the_points(self):
        self.assertEqual(check(real.MATCH_OVER, real.LIMIT_HAND_OVER), [])

    def test_a_new_match_may_start_with_other_scores(self):
        self.assertEqual(check(real.PERSONS_TURN, real.LIMIT_HAND_OVER), [])

    def test_the_module_loads_as_the_qa_tools_load_it(self):
        self.assertIsNotNone(INVARIANTS.check_state)
        self.assertIsNotNone(INVARIANTS.check_action)
        self.assertIsNotNone(INVARIANTS.monkey_moves)
        self.assertEqual(INVARIANTS.known_deviations, frozenset())

    def test_a_shown_canvas_that_is_not_laid_out_is_a_bug_and_a_hidden_one_is_not(self):
        tree = {"canvases": [{"node": "Rules", "visible": False, "laidOut": False}, {"node": "HandOver", "visible": True, "laidOut": False}]}
        bugs, deviations = bagi_qa_checks.apply_known(bagi_qa_checks.check_ui_tree(tree), INVARIANTS.known_deviations)
        self.assertEqual([(bug.name, bug.details["canvas"]) for bug in bugs], [(bagi_qa_checks.NAME_UI_NOT_LAID_OUT, "HandOver")])
        self.assertEqual(deviations, [])


class ShapeTest(unittest.TestCase):
    def test_a_missing_key_is_a_violation_not_an_exception(self):
        for key in ("seats", "turn", "hand", "wall", "handsPlayed", "phase", "discards"):
            with self.subTest(key):
                without = edited(real.PERSONS_TURN)
                del without["state"][key]
                self.assertEqual(check(without), ["state_shape"])

    def test_what_is_no_answer_is_a_violation(self):
        for answer in (None, {}, {"state": None}, {"state": []}):
            with self.subTest(answer):
                self.assertEqual(check(answer), ["state_shape"])

    def test_four_seats_of_their_own_keys(self):
        self.assertEqual(check(edited(real.PERSONS_TURN, (("state", "seats"), real.PERSONS_TURN["state"]["seats"][:3]))), ["state_shape"])
        without = edited(real.PERSONS_TURN)
        del without["state"]["seats"][2]["melds"]
        self.assertEqual(check(without), ["state_shape"])

    def test_a_phase_that_is_none_of_the_three(self):
        self.assertEqual(check(edited(real.PERSONS_TURN, (("state", "phase"), "paused"))), ["state_shape", "state_shape"])

    def test_an_unknown_tile_in_the_hand(self):
        self.assertEqual(check(edited(real.PERSONS_TURN, (("state", "hand", 0), "0p"))), ["state_shape"])

    def test_the_result_is_there_exactly_when_the_hand_is_over(self):
        without = edited(real.ROBBED_HAND_OVER)
        del without["state"]["result"]
        self.assertEqual(check(without), ["state_shape"])
        self.assertEqual(check(edited(real.PERSONS_TURN, (("state", "result"), real.ROBBED_HAND_OVER["state"]["result"]))), ["peek_result"])

    def test_the_result_lists_four_hands(self):
        short = edited(real.ROBBED_HAND_OVER)
        del short["state"]["result"]["seats"][3]
        self.assertEqual(check(short), ["state_shape"])


class PointsTest(unittest.TestCase):
    def test_a_score_that_changed_within_a_match(self):
        changed = edited(real.LIMIT_HAND_OVER, (("state", "seats", 1, "score"), 210))
        self.assertEqual(check(changed, real.LIMIT_HAND_OVER), ["score_sum_changed"])

    def test_a_score_that_is_not_a_multiple_of_ten(self):
        odd = edited(real.PERSONS_TURN, (("state", "seats", 0, "score"), 2005), (("state", "seats", 1, "score"), 1995))
        self.assertEqual(check(odd, real.PERSONS_TURN), ["score_not_multiple_of_ten"])

    def test_a_match_that_starts_with_the_wrong_sum(self):
        thin = edited(real.PERSONS_TURN, *[(("state", "seats", seat, "score"), 1000) for seat in range(4)])
        self.assertEqual(check(thin), ["score_sum_start"])
        self.assertEqual(check(thin, real.LIMIT_HAND_OVER), ["score_sum_start"])

    def test_a_position_set_with_other_scores_is_not_judged_by_the_start_sum(self):
        uneven = edited(real.PERSONS_TURN, (("state", "seats", 0, "score"), 100), (("state", "seats", 1, "score"), 200))
        self.assertEqual(check(uneven), [])
        later = edited(uneven, (("state", "handsPlayed"), 3))
        self.assertEqual(check(later), [])

    def test_a_jump_of_more_than_one_hand_is_a_new_match(self):
        self.assertEqual(check(real.LIMIT_HAND_OVER, real.PERSONS_TURN), [])


class PeekingTest(unittest.TestCase):
    def test_a_tile_list_on_another_seat(self):
        peeked = edited(real.PERSONS_TURN, (("state", "seats", 1, "concealed"), ["1p"] * 13))
        self.assertEqual(check(peeked), ["peek_seat_tiles"])

    def test_the_hand_has_the_concealed_count_of_its_seat(self):
        short = edited(real.PERSONS_TURN)
        short["state"]["hand"].pop()
        self.assertEqual(check(short), ["peek_hand_size", "tile_count"])

    def test_a_spectator_has_no_hand(self):
        self.assertEqual(check(edited(real.SPECTATOR_HAND_OVER, (("state", "hand"), ["1p"]))), ["peek_spectator_hand"])

    def test_the_concealed_meld_of_another_seat_is_not_named(self):
        meld = {"kind": "kong", "tiles": ["1p"] * 4, "concealed": True, "from": None, "fromDiscard": False, "claimed": None}
        named = edited(real.KONG_OTHER_VIEW, (("state", "seats", 0, "melds"), [meld]))
        self.assertEqual(check(named), ["peek_concealed_meld"])

    def test_the_own_concealed_kong_is_named(self):
        self.assertEqual(real.KONG_OWN["state"]["seats"][0]["melds"][0]["concealed"], True)
        self.assertEqual(check(real.KONG_OWN), [])

    def test_a_pending_tile_belongs_to_a_window(self):
        self.assertEqual(check(edited(real.PERSONS_TURN, (("state", "turn", "pendingTile"), "5p"))), ["pending_tile_mismatch"])
        self.assertEqual(check(edited(real.CLAIM_WINDOW, (("state", "turn", "pendingTile"), None))), ["pending_tile_mismatch"])
        self.assertEqual(check(edited(real.ROBBED_HAND_OVER, (("state", "turn", "pendingTile"), "5p"))), ["pending_tile_mismatch"])


class TileCountTest(unittest.TestCase):
    def test_a_tile_less_in_the_pile(self):
        gone = edited(real.CLAIM_WINDOW)
        gone["state"]["discards"].pop()
        self.assertEqual(check(gone), ["tile_count"])

    def test_a_tile_more_in_the_live_wall(self):
        self.assertEqual(check(edited(real.PERSONS_TURN, (("state", "wall"), 68))), ["tile_count"])

    def test_a_concealed_kong_of_another_seat_counts_four(self):
        self.assertEqual(check(edited(real.KONG_OTHER_VIEW, (("state", "seats", 0, "concealedKongs"), 0))), ["tile_count"])

    def test_a_bonus_tile_needs_the_set_with_flowers(self):
        self.assertEqual(check(edited(real.FLOWERS_TURN, (("state", "seats", 3, "bonus"), ["F1"]))), ["tile_count"])
        without = edited(real.FLOWERS_TURN)
        without["state"]["seats"][0]["bonus"] = []
        self.assertEqual(check(without), ["tile_count"])

    def test_both_sizes_of_the_set_are_true(self):
        self.assertEqual(check(real.PERSONS_TURN), [])
        self.assertEqual(check(real.FLOWERS_TURN), [])

    def test_an_empty_live_wall_leaves_the_loose_reserve_unfilled(self):
        drawn = edited(real.PERSONS_TURN, (("state", "wall"), 0), (("state", "discards"), [{"tile": "1p", "seat": 0}] * 67))
        self.assertEqual(check(drawn), [])
        self.assertEqual(check(edited(drawn, (("state", "wall"), 0), (("state", "discards"), [{"tile": "1p", "seat": 0}] * 69))), [])
        self.assertEqual(check(edited(drawn, (("state", "discards"), [{"tile": "1p", "seat": 0}] * 70))), ["tile_count"])

    def test_a_loose_reserve_smaller_than_its_size_needs_an_empty_live_wall(self):
        self.assertEqual(check(edited(real.PERSONS_TURN, (("state", "wall"), 66), (("state", "discards"), [{"tile": "1p", "seat": 0}] * 2))), ["tile_count"])


class HandsTest(unittest.TestCase):
    def test_hands_played_is_at_most_the_total(self):
        self.assertEqual(check(edited(real.PERSONS_TURN, (("state", "handsPlayed"), 9))), ["hands_out_of_range"])

    def test_the_match_is_over_exactly_when_all_hands_are_played(self):
        self.assertEqual(check(edited(real.MATCH_OVER, (("state", "handsPlayed"), 5))), ["hands_match_over"])
        self.assertEqual(check(edited(real.LIMIT_HAND_OVER, (("state", "handsPlayed"), 8))), ["hands_match_over"])

    def test_the_payments_add_up_to_zero(self):
        self.assertEqual(check(edited(real.ROBBED_HAND_OVER, (("state", "result", "deltas", 0), -990))), ["result_deltas"])

    def test_the_scores_of_the_result_are_the_breakdowns(self):
        self.assertEqual(check(edited(real.ROBBED_HAND_OVER, (("state", "result", "scores", 0), 10))), ["result_scores"])

    def test_the_hands_of_the_result_are_the_hands_of_the_table(self):
        short = edited(real.ROBBED_HAND_OVER)
        short["state"]["result"]["seats"][1]["concealed"].pop()
        self.assertEqual(check(short), ["result_hand_differs"])
        other = edited(real.ROBBED_HAND_OVER, (("state", "result", "seats", 0, "concealed", 0), "9m"))
        self.assertEqual(check(other), ["result_hand_differs"])


def accepted(action, before, **outcome):
    """The answer of an accepted `perform_action` that would lead from `before` to a state of version one more."""
    return {"game": "Mahjong", "outcome": {"applied": action, "phase": "playing", "version": before["version"] + 1, **outcome}, "version": before["version"] + 1}


def after_discard(before, tile):
    """`before` after its viewer discarded `tile` and nobody has acted since."""
    after = edited(before, (("version",), before["version"] + 1))
    state = after["state"]
    state["hand"].remove(tile)
    state["seats"][state["seat"]]["concealedCount"] -= 1
    state["seats"][state["seat"]]["discardCount"] += 1
    state["discards"].append({"tile": tile, "seat": state["seat"]})
    return after


class ActionTest(unittest.TestCase):
    DISCARD = {"type": "discard", "tile": TILE, "declareCalling": False}

    def test_a_discard_that_leaves_the_hand(self):
        before = real.PERSONS_TURN
        after = after_discard(before, TILE)
        self.assertEqual(names(INVARIANTS.check_action(self.DISCARD, accepted(self.DISCARD, before), before, after)), [])

    def test_a_discard_followed_by_a_draw_of_the_same_kind(self):
        before = real.PERSONS_TURN
        after = after_discard(before, TILE)
        after["state"]["hand"] = sorted(after["state"]["hand"] + [TILE])
        after["state"]["seats"][0]["concealedCount"] += 1
        self.assertEqual(names(INVARIANTS.check_action(self.DISCARD, accepted(self.DISCARD, before), before, after)), [])

    def test_a_discard_that_took_another_tile(self):
        before = real.PERSONS_TURN
        wrong = edited(after_discard(before, TILE), (("state", "hand", 0), TILE))
        self.assertEqual(names(INVARIANTS.check_action(self.DISCARD, accepted(self.DISCARD, before), before, wrong)), ["discard_hand_differs"])

    def test_a_discard_that_left_two_tiles(self):
        before = real.PERSONS_TURN
        after = after_discard(before, TILE)
        after["state"]["hand"].pop()
        self.assertEqual(names(INVARIANTS.check_action(self.DISCARD, accepted(self.DISCARD, before), before, after)), ["discard_hand_differs"])

    def test_a_discard_that_was_not_counted(self):
        before = real.PERSONS_TURN
        after = edited(before, (("version",), before["version"] + 1))
        self.assertEqual(names(INVARIANTS.check_action(self.DISCARD, accepted(self.DISCARD, before), before, after)), ["discard_not_counted"])

    def test_the_next_person_of_a_hot_seat_is_not_compared(self):
        before = real.PERSONS_TURN
        after = edited(real.CLAIM_WINDOW, (("version",), before["version"] + 1))
        self.assertEqual(names(INVARIANTS.check_action(self.DISCARD, accepted(self.DISCARD, before), before, after)), [])

    def test_a_refused_action_changes_nothing(self):
        before = real.PERSONS_TURN
        self.assertEqual(INVARIANTS.check_action(self.DISCARD, None, before, edited(before)), [])
        self.assertEqual(names(INVARIANTS.check_action(self.DISCARD, None, before, edited(before, (("version",), 3)))), ["refused_action_changed_state"])
        self.assertEqual(names(INVARIANTS.check_action(self.DISCARD, None, before, after_discard(before, TILE))), ["refused_action_changed_state"])

    def test_an_accepted_action_moves_the_version(self):
        before = real.PERSONS_TURN
        after = after_discard(before, TILE)
        after["version"] = before["version"]
        self.assertEqual(names(INVARIANTS.check_action(self.DISCARD, accepted(self.DISCARD, before), before, after)), ["accepted_action_kept_version"])

    def test_the_outcome_says_the_phase_of_the_state(self):
        before = real.PERSONS_TURN
        answer = accepted(self.DISCARD, before)
        answer["outcome"]["phase"] = "hand_over"
        self.assertEqual(names(INVARIANTS.check_action(self.DISCARD, answer, before, after_discard(before, TILE))), ["outcome_phase_differs"])

    def test_next_hand_settles_the_hand_that_was_shown(self):
        action = {"type": "next_hand"}
        self.assertEqual(INVARIANTS.check_action(action, real.LIMIT_NEXT_HAND, real.LIMIT_HAND_OVER, real.MATCH_OVER), [])

    def test_next_hand_that_settled_another_hand(self):
        action = {"type": "next_hand"}
        other = edited(real.LIMIT_NEXT_HAND, (("outcome", "settlement", "deltas", 0), 2000), (("outcome", "settlement", "deltas", 1), 0))
        self.assertEqual(names(INVARIANTS.check_action(action, other, real.LIMIT_HAND_OVER, real.MATCH_OVER)), ["settlement_differs_result"])

    def test_next_hand_that_left_the_scores_as_they_were(self):
        action = {"type": "next_hand"}
        unsettled = edited(real.MATCH_OVER, *[(("state", "seats", seat, "score"), real.LIMIT_HAND_OVER["state"]["seats"][seat]["score"]) for seat in range(4)])
        self.assertEqual(names(INVARIANTS.check_action(action, real.LIMIT_NEXT_HAND, real.LIMIT_HAND_OVER, unsettled)), ["settlement_not_applied"])

    def test_next_hand_with_no_settlement(self):
        action = {"type": "next_hand"}
        bare = edited(real.LIMIT_NEXT_HAND)
        del bare["outcome"]["settlement"]
        self.assertEqual(names(INVARIANTS.check_action(action, bare, real.LIMIT_HAND_OVER, real.MATCH_OVER)), ["settlement_missing"])

    def test_a_malformed_state_is_left_to_check_state(self):
        self.assertEqual(INVARIANTS.check_action(self.DISCARD, accepted(self.DISCARD, real.PERSONS_TURN), {}, real.PERSONS_TURN), [])


class MonkeyMovesTest(unittest.TestCase):
    STEP = bagi_qa_checks.Move("step", "step", {"frames": 1}, "step 1")
    ACTION = bagi_qa_checks.Move("action", "perform_action", {"type": "pass"}, "pass")

    def moves(self, given):
        return INVARIANTS.monkey_moves(real.PERSONS_TURN, given)

    def test_a_reset_for_each_seat_setup_and_level(self):
        resets = [move for move in self.moves([]) if move.kind == "reset"]
        self.assertEqual(len(resets), 12)
        self.assertEqual({move.params["seats"] for move in resets}, {"PCCC", "PPCC", "PPPC", "CCCC"})
        self.assertEqual({move.params["level"] for move in resets}, {1, 5, 10})
        self.assertTrue(all(move.method == "reset" and move.params["hands"] == 8 for move in resets))
        self.assertIn(bagi_qa_checks.Move("reset", "reset", {"seats": "PCCC", "hands": 8, "level": 5}, "reset PCCC level 5"), resets)

    def test_the_list_is_sorted_and_without_duplicates(self):
        listed = self.moves([self.STEP, self.ACTION, self.STEP, self.ACTION])
        keys = [(move.kind, move.method, json.dumps(move.params, sort_keys=True)) for move in listed]
        self.assertEqual(keys, sorted(keys))
        self.assertEqual(len(keys), len(set(keys)))
        self.assertEqual(len(listed), 14)

    def test_a_list_with_nothing_to_add_comes_back_as_it_was(self):
        complete = self.moves([self.STEP, self.ACTION])
        self.assertEqual(self.moves(complete), complete)
        self.assertEqual(self.moves(list(reversed(complete))), complete)


class EditorContentFilesTest(unittest.TestCase):
    def test_the_guarded_files_exist_and_hold_every_node_file_of_the_scene(self):
        files = INVARIANTS.editor_content_files
        self.assertEqual([name for name in files if not (REPOSITORY / name).is_file()], [])
        self.assertIn("config/SceneConfig.xml", files)
        scenes = bagi_qa_scene_file.read_scene_file(REPOSITORY / "config/SceneConfig.xml").scenes
        referenced = {f"config/{node.get('ref')}.xml" for scene in scenes for node in scene.iter("node") if node.get("ref")}
        self.assertTrue(referenced)
        self.assertEqual(referenced - set(files), set())


if __name__ == "__main__":
    unittest.main()
