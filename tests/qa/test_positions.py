"""The named positions (`positions.py`) in plain Python: a typo in a deal shows here, without a game."""

import json
import re
import unittest
from collections import Counter

import positions

TILE = re.compile(r"^([1-9][mps]|[ESWN]w|[RGW]d)$")
HAND_TILES = 13
TILE_COPIES = 4
DEALS = {"ROBBING_DEAL": positions.ROBBING_DEAL, "LIMIT_DEAL": positions.LIMIT_DEAL}


class DealsTest(unittest.TestCase):
    def test_each_deal_has_four_hands_of_thirteen_and_no_fifth_copy(self):
        for name, deal in DEALS.items():
            with self.subTest(name):
                self.assertEqual(len(deal["hands"]), positions.SEAT_COUNT)
                tiles = []
                for hand in deal["hands"]:
                    hand_tiles = hand.split()
                    self.assertEqual(len(hand_tiles), HAND_TILES, hand)
                    tiles += hand_tiles
                tiles += deal["live"].split()
                self.assertEqual([tile for tile in tiles if not TILE.match(tile)], [])
                self.assertEqual({tile: count for tile, count in Counter(tiles).items() if count > TILE_COPIES}, {})
                self.assertIn(deal["east"], range(positions.SEAT_COUNT))

    def test_the_actions_name_tiles(self):
        for action in positions.ROBBING_ACTIONS + positions.LIMIT_ACTIONS:
            self.assertTrue("tile" not in action or TILE.match(action["tile"]), action)

    def test_the_claim_window_follows_from_the_first_action(self):
        deal = positions.ROBBING_DEAL
        self.assertEqual(positions.CLAIM_WINDOW_ACTIONS[0]["tile"], "5p")
        self.assertEqual(deal["hands"][0].split().count("5p"), 1)
        self.assertEqual(deal["hands"][1].split().count("5p"), 2)  # seat 1 can pung the 5p of seat 0
        self.assertEqual(positions.PUNG_ACTIONS[-1], {"type": "claim", "claim": "pung"})


class LogTest(unittest.TestCase):
    def test_every_line_is_json_and_the_log_ends_with_a_newline(self):
        events = [json.loads(line) for line in positions.LOG_TEXT.splitlines()]
        self.assertEqual(len(events), len(positions.LOG_LINES))
        self.assertTrue(positions.LOG_TEXT.endswith("\n"))
        self.assertEqual(events[0]["event"], "start")

    def test_the_cut_is_inside_the_log_and_the_log_starts_from_the_robbing_deal(self):
        self.assertTrue(0 < positions.LOG_EVENTS_AT_CLAIM <= len(positions.LOG_LINES))
        start = json.loads(positions.LOG_LINES[0])["state"]["deal"]
        self.assertEqual([hand.split() for hand in positions.ROBBING_DEAL["hands"]], start["hands"])
        self.assertEqual(positions.ROBBING_DEAL["live"].split(), start["live"])

    def test_the_log_plays_the_claim_actions(self):
        actions = [json.loads(line)["action"] for line in positions.LOG_LINES if '"event":"action"' in line]
        self.assertEqual(actions[:2], positions.PUNG_ACTIONS)


class ParamsTest(unittest.TestCase):
    def test_a_position_is_a_copy(self):
        params = positions.robbing_deal()
        params["deal"]["hands"][0] = "x"
        self.assertNotEqual(positions.ROBBING_DEAL["hands"][0], "x")

    def test_the_params_of_each_position(self):
        self.assertEqual(positions.robbing_deal("PCCC"), {"seats": "PCCC", "settings": {"handsPerMatch": 8}, "deal": positions.ROBBING_DEAL})
        last = positions.limit_deal(scores=positions.LIMIT_SCORES)
        self.assertEqual((last["handsPlayed"], last["scores"]), (7, [100, 200, 300, 400]))
        self.assertNotIn("scores", positions.limit_deal())
        self.assertEqual(positions.log_position(), {"log": positions.LOG_TEXT, "seats": "PPPP", "until": 4})
        self.assertNotIn("until", positions.log_position(until=None))
        self.assertEqual(positions.reset(3, "PCCC"), {"seed": 3, "seats": "PCCC", "hands": 8})
        self.assertEqual(positions.reset(3, "PCCC", level=2)["level"], 2)


if __name__ == "__main__":
    unittest.main()
