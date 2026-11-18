"""The invariants of Mahjong against real answers of the game (`real_states.py`) and states made from them by one change each: no game, no build."""

import unittest

import real_states as real
from qa_support import INVARIANTS, edited, names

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
        self.assertEqual(INVARIANTS.known_deviations, frozenset())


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


if __name__ == "__main__":
    unittest.main()
