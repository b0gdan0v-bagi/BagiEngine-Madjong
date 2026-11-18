"""The checks over `ui_tree` (`mahjong_ui_checks.py`) with hand-written trees made from real states: no game, no build."""

import copy
import unittest

import mahjong_ui_checks as ui
import real_states as real

WIND_LETTERS = {"en": {"East": "E", "South": "S", "West": "W", "North": "N"}, "ru": {"East": "В", "South": "Ю", "West": "З", "North": "С"}}
WALL_WORD = {"en": "Wall", "ru": "Стена"}
SEAT_WORD = {"en": "Seat", "ru": "Место"}
HAND_OVER_PHASE = "hand_over"
CONTROL_SCREENS = ("Setup", "Rules", "RulesAction", "Options")
WINDOW = {"width": 640, "height": 480, "userScale": 1.5}

STATES = {
    "persons turn": real.PERSONS_TURN,
    "claim window, seat 1 at the bottom": real.CLAIM_WINDOW,
    "hand over": real.ROBBED_HAND_OVER,
    "match over": real.MATCH_OVER,
    "spectator": real.SPECTATOR_HAND_OVER,
}


def label(name, text):
    return {"name": name, "text": text, "visible": True, "children": []}


def canvas(node, elements=(), visible=False, issues=()):
    return {"node": node, "visible": visible, "laidOut": True, "issues": list(issues), "elements": list(elements)}


def tree_of(answer, language="en", visible=()):
    """What the scene shows for `answer`: the labels the node files make from it, the screens in `visible` and the ones the phase shows."""
    state = answer["state"]
    phase = state["phase"]
    shown = set(visible)
    if phase == HAND_OVER_PHASE:
        shown |= set(ui.HAND_OVER_CANVASES)
    if phase == ui.MATCH_OVER:
        shown |= set(ui.MATCH_OVER_CANVASES)
    hands_per_round = max(1, state["handsTotal"] // 4)
    hand_in_round = min(state["handsPlayed"], state["handsTotal"] - 1) % hands_per_round + 1
    bottom = state["seat"] if state["seat"] is not None else 0
    panel = [
        label("PanelRound", f"{state['roundWind'] if language == 'en' else 'Восток'} {hand_in_round}"),
        label("PanelWall", f"{WALL_WORD[language]} {state['wall']}"),
    ]
    plates = []
    for position in range(4):
        seat = (bottom + position) % 4
        seat_state = state["seats"][seat]
        panel.append(label(f"PanelSeat{position}", f"{WIND_LETTERS[language][seat_state['wind']]} {seat_state['score']}"))
        plates.append(label(f"PlateName{position}", f"{SEAT_WORD[language]} {seat + 1} ({seat_state['wind']})"))
    nodes = {"Hud": [], "SeatPlates": plates, "CenterPanel": panel}
    for node in (*ui.HAND_OVER_CANVASES, *ui.MATCH_OVER_CANVASES, *ui.CLOSED_BY_CONTROL):
        nodes[node] = []
    return {"scene": "MahjongScene", "canvases": [canvas(node, elements, node in shown) for node, elements in nodes.items()]}


def resolve(tree, pointer):
    value = tree
    for part in pointer.strip("/").split("/"):
        value = value[int(part)] if isinstance(value, list) else value[part]
    return value


def findings(tree, answer, language="en", after_control_action=False):
    return ui.ui_findings(tree, answer, language, after_control_action)


def names(found):
    return sorted(finding.name for finding in found)


def with_text(tree, name, text):
    def walk(elements):
        for element in elements:
            if element["name"] == name:
                element["text"] = text
            walk(element["children"])

    tree = copy.deepcopy(tree)
    for canvas_ in tree["canvases"]:
        walk(canvas_["elements"])
    return tree


def with_visible(tree, node, visible):
    tree = copy.deepcopy(tree)
    for canvas_ in tree["canvases"]:
        if canvas_["node"] == node:
            canvas_["visible"] = visible
    return tree


class AgreeingTreesTest(unittest.TestCase):
    def test_a_tree_that_follows_the_state_gives_nothing(self):
        for language in ("en", "ru"):
            for what, answer in STATES.items():
                for after_control_action in (False, True):
                    with self.subTest(language=language, state=what, after=after_control_action):
                        self.assertEqual(findings(tree_of(answer, language), answer, language, after_control_action), [])

    def test_the_state_may_be_the_answer_or_its_state(self):
        answer = real.CLAIM_WINDOW
        self.assertEqual(findings(tree_of(answer), answer["state"]), [])

    def test_a_screen_a_person_opened_is_fine_without_a_control_action(self):
        answer = real.PERSONS_TURN
        self.assertEqual(findings(tree_of(answer, visible=CONTROL_SCREENS), answer), [])

    def test_the_seat_choice_over_the_standings_is_fine(self):
        answer = real.MATCH_OVER
        self.assertEqual(findings(tree_of(answer, visible={"Setup"}), answer), [])


class ScreensTest(unittest.TestCase):
    def test_the_score_table_is_missing_in_a_finished_hand(self):
        answer = real.ROBBED_HAND_OVER
        for node in ui.HAND_OVER_CANVASES:
            with self.subTest(node):
                found = findings(with_visible(tree_of(answer), node, False), answer)
                self.assertEqual(names(found), [ui.NAME_SCREEN_SHOWN])
                self.assertEqual(found[0].details["canvas"], node)

    def test_the_score_table_is_shown_while_the_hand_is_played(self):
        answer = real.PERSONS_TURN
        found = findings(with_visible(tree_of(answer), "HandOverAction", True), answer)
        self.assertEqual(names(found), [ui.NAME_SCREEN_SHOWN])

    def test_the_standings_follow_the_match(self):
        self.assertEqual(names(findings(with_visible(tree_of(real.MATCH_OVER), "MatchOver", False), real.MATCH_OVER)), [ui.NAME_SCREEN_SHOWN])
        self.assertEqual(names(findings(with_visible(tree_of(real.ROBBED_HAND_OVER), "MatchOver", True), real.ROBBED_HAND_OVER)), [ui.NAME_SCREEN_SHOWN])

    def test_a_control_action_closes_the_screens_of_the_person(self):
        answer = real.PERSONS_TURN
        for node in CONTROL_SCREENS:
            with self.subTest(node):
                found = findings(tree_of(answer, visible={node}), answer, after_control_action=True)
                self.assertEqual(names(found), [ui.NAME_SCREEN_OPEN])
                self.assertEqual(found[0].details["canvas"], node)

    def test_the_expectation_points_at_the_canvas_and_fails_while_the_bug_is_there(self):
        answer = real.PERSONS_TURN
        tree = tree_of(answer, visible={"Rules"})
        [finding] = findings(tree, answer, after_control_action=True)
        [(pointer, wanted)] = finding.expect["pointers"].items()
        self.assertEqual(resolve(tree, pointer.rsplit("/", 1)[0])["node"], "Rules")
        self.assertNotEqual(resolve(tree, pointer), wanted)

    def test_a_missing_canvas_is_a_finding(self):
        answer = real.PERSONS_TURN
        tree = tree_of(answer)
        tree["canvases"] = [canvas_ for canvas_ in tree["canvases"] if canvas_["node"] != "MatchOver"]
        self.assertEqual(names(findings(tree, answer)), [ui.NAME_CANVAS_MISSING])


class LaidOutTest(unittest.TestCase):
    """`generic.ui_not_laid_out` is a known deviation (a hidden canvas never shown is not laid out), so a shown one is this module's to flag."""

    def with_laid_out(self, tree, node, laid_out):
        tree = copy.deepcopy(tree)
        for canvas_ in tree["canvases"]:
            if canvas_["node"] == node:
                canvas_["laidOut"] = laid_out
        return tree

    def test_a_hidden_canvas_that_was_never_laid_out_is_fine(self):
        answer = real.PERSONS_TURN
        self.assertEqual(findings(self.with_laid_out(tree_of(answer), "Rules", False), answer), [])

    def test_a_shown_canvas_that_is_not_laid_out_is_a_finding(self):
        answer = real.ROBBED_HAND_OVER
        found = findings(self.with_laid_out(tree_of(answer), "HandOver", False), answer)
        self.assertEqual(names(found), [ui.NAME_NOT_LAID_OUT])
        self.assertEqual(found[0].details["canvas"], "HandOver")

    def test_the_expectation_points_at_the_canvas_and_fails_while_the_bug_is_there(self):
        answer = real.PERSONS_TURN
        tree = self.with_laid_out(tree_of(answer, visible={"Setup"}), "Setup", False)
        [finding] = findings(tree, answer)
        [(pointer, wanted)] = finding.expect["pointers"].items()
        self.assertEqual(resolve(tree, pointer.rsplit("/", 1)[0])["node"], "Setup")
        self.assertNotEqual(resolve(tree, pointer), wanted)


class LabelsTest(unittest.TestCase):
    def test_each_label_that_differs_is_named(self):
        answer = real.CLAIM_WINDOW
        tree = tree_of(answer)
        broken = {
            "PanelRound": "East 4",
            "PanelWall": "Wall 1",
            "PanelSeat0": "S 1999",
            "PanelSeat2": "W 2000",
            "PlateName1": "Seat 2 (East)",
        }
        for name, text in broken.items():
            with self.subTest(name):
                found = findings(with_text(tree, name, text), answer)
                self.assertEqual(names(found), [ui.NAME_LABEL])
                self.assertEqual(found[0].details["element"], name)

    def test_the_labels_follow_the_screen_position_not_the_seat(self):
        answer = real.CLAIM_WINDOW  # seat 1 is at the bottom
        tree = with_text(tree_of(answer), "PanelSeat0", "E 2000")  # the dealer's letter at the bottom, where the state has seat 1
        self.assertEqual(names(findings(tree, answer)), [ui.NAME_LABEL])

    def test_the_whole_english_text_is_compared(self):
        answer = real.PERSONS_TURN
        tree = tree_of(answer)
        value = tree["canvases"][2]["elements"][1]["text"]
        self.assertEqual(names(findings(with_text(tree, "PanelWall", value + " tiles"), answer)), [ui.NAME_LABEL])

    def test_russian_is_compared_by_its_numbers(self):
        answer = real.CLAIM_WINDOW
        tree = tree_of(answer, "ru")
        self.assertEqual(findings(with_text(tree, "PanelSeat0", "Q " + str(answer["state"]["seats"][1]["score"])), answer, "ru"), [])
        self.assertEqual(names(findings(with_text(tree, "PanelSeat0", "В 1"), answer, "ru")), [ui.NAME_LABEL])
        self.assertEqual(names(findings(with_text(tree, "PanelWall", "Стена"), answer, "ru")), [ui.NAME_LABEL])
        self.assertEqual(names(findings(with_text(tree, "PlateName3", "Место 3"), answer, "ru")), [ui.NAME_LABEL])
        self.assertEqual(names(findings(with_text(tree, "PanelRound", "Восток 9"), answer, "ru")), [ui.NAME_LABEL])

    def test_the_hand_in_the_round_stays_in_the_last_hand_of_the_match(self):
        answer = copy.deepcopy(real.MATCH_OVER)
        answer["state"]["handsPlayed"] = answer["state"]["handsTotal"]
        tree = tree_of(answer)
        hands_per_round = answer["state"]["handsTotal"] // 4
        self.assertEqual(findings(with_text(tree, "PanelRound", f"{answer['state']['roundWind']} {hands_per_round}"), answer), [])

    def test_a_missing_element_is_a_finding(self):
        answer = real.PERSONS_TURN
        tree = tree_of(answer)
        tree["canvases"][1]["elements"] = tree["canvases"][1]["elements"][1:]
        found = findings(tree, answer)
        self.assertEqual(names(found), [ui.NAME_ELEMENT_MISSING])
        self.assertEqual(found[0].details["element"], "PlateName0")

    def test_the_expectation_points_at_the_text(self):
        answer = real.PERSONS_TURN
        tree = with_text(tree_of(answer), "PanelWall", "Wall 1")
        [finding] = findings(tree, answer)
        [(pointer, wanted)] = finding.expect["pointers"].items()
        self.assertEqual(resolve(tree, pointer.rsplit("/", 1)[0])["name"], "PanelWall")
        self.assertEqual(wanted, f"Wall {answer['state']['wall']}")
        self.assertNotEqual(resolve(tree, pointer), wanted)

    def test_an_element_in_a_child_is_found(self):
        answer = real.PERSONS_TURN
        tree = tree_of(answer)
        wall = tree["canvases"][2]["elements"].pop(1)
        tree["canvases"][2]["elements"][0]["children"].append(wall)
        self.assertEqual(findings(tree, answer), [])
        tree = with_text(tree, "PanelWall", "Wall 1")
        [finding] = findings(tree, answer)
        self.assertEqual(resolve(tree, finding.expect["pointers"].popitem()[0].rsplit("/", 1)[0])["name"], "PanelWall")


class UnexpectedIssuesTest(unittest.TestCase):
    ISSUE = {"kind": "Overlap", "element": "Close", "other": "Page"}

    def tree(self, node="Rules", issues=(ISSUE,)):
        return {"canvases": [canvas("Hud"), canvas(node, issues=issues)]}

    def setUp(self):
        self.addCleanup(ui.KNOWN_UI_ISSUES.clear)

    def test_a_clean_tree_gives_nothing(self):
        self.assertEqual(ui.unexpected_ui_issues(self.tree(issues=()), WINDOW), [])

    def test_an_issue_is_a_finding_that_names_canvas_and_window(self):
        [found] = ui.unexpected_ui_issues(self.tree(), WINDOW)
        self.assertEqual(found.name, ui.NAME_NEW_ISSUE)
        self.assertEqual((found.details["canvas"], found.details["window"]), ("Rules", WINDOW))
        self.assertIn("640 x 480", found.message)
        self.assertEqual(found.expect, {"pointers": {"/canvases/1/issues": []}})

    def test_a_known_issue_of_that_window_gives_nothing(self):
        ui.KNOWN_UI_ISSUES.append({**WINDOW, "canvas": "Rules", "issue": "Overlap"})
        self.assertEqual(ui.unexpected_ui_issues(self.tree(), WINDOW), [])

    def test_the_same_issue_elsewhere_is_new(self):
        ui.KNOWN_UI_ISSUES.append({**WINDOW, "canvas": "Rules", "issue": "Overlap"})
        self.assertEqual(len(ui.unexpected_ui_issues(self.tree(), {**WINDOW, "width": 720})), 1)
        self.assertEqual(len(ui.unexpected_ui_issues(self.tree(), {**WINDOW, "userScale": 1.0})), 1)
        self.assertEqual(len(ui.unexpected_ui_issues(self.tree(node="Options"), WINDOW)), 1)
        self.assertEqual(len(ui.unexpected_ui_issues(self.tree(issues=[{"kind": "OutsideRegion"}]), WINDOW)), 1)

    def test_only_the_new_issues_are_reported(self):
        ui.KNOWN_UI_ISSUES.append({**WINDOW, "canvas": "Rules", "issue": "Overlap"})
        [found] = ui.unexpected_ui_issues(self.tree(issues=[self.ISSUE, {"kind": "OutsideRegion"}]), WINDOW)
        self.assertEqual([issue["kind"] for issue in found.details["issues"]], ["OutsideRegion"])

    def test_nothing_is_known_yet(self):
        self.assertEqual(ui.KNOWN_UI_ISSUES, [])


if __name__ == "__main__":
    unittest.main()
