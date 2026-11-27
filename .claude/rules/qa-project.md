---
paths:
  - "tests/qa/**/*"
  - "tests/scenarios/**/*"
  - "tools/ui_shots.py"
  - "config/nodes/**/*"
  - "engine/tools/qa/**/*"
  - "engine/tools/shots/**/*"
---

# QA facts of this repository

Read by the skills `qa` and `qa-loop` (the library they drive: `engine/tools/qa/CLAUDE.md`) and by `engine/tools/shots/shots.py` (the `## Screenshots` set at the end). The headings and fields are those of the engine's `engine/.claude/rules/qa-project.md`, its template; the build facts are in `build-project.md`, the todo areas in `todo-project.md`.

## Replay of a reproduction (the todo agents)

The commands the `todo-*` agents mean by "the replay commands of `qa-project.md`" for a `bug-*` entry:

- `BAGI_MAHJONG_SAVE_DIR= python3 engine/tools/control/bagi_play.py build/macos-debug/bin/BagiMahjong <scenario>` fails before the fix and passes after it.
- When the repro plan says `bagi_play` passes: `BAGI_MAHJONG_SAVE_DIR= python3 engine/tools/qa/bagi_qa.py replay --exe build/macos-debug/bin/BagiMahjong --invariants tests/qa/invariants.py <scenario>` exits 1 before the fix (the finding recurs) and 0 after it.

An uncut recording is cut first with `bagi_qa.py shrink`, or the report says why it cannot be. The ctests `BagiMahjongScenario.<short>` and `BagiMahjongQaReplay.<short>` exist only with `-DMAHJONG_QA_TESTS=ON` (QA on the owner's word, "Session").

## Terms

`<engine>` is `engine`, `<R>` this repository, `<product>` `BagiMahjong` (`build/<preset>/bin/BagiMahjong`), `<invariants>` `tests/qa/invariants.py`, `<out>` the folder of one session (`Out folder` + `<date>-<slug>/`).

## Session

| Field | Value here |
|-------|------------|
| Product | `BagiMahjong` |
| Preset | `macos-debug` |
| Invariants module | `tests/qa/invariants.py` |
| Loop preset | `macos-release`: its `BagiMahjong` answers the control API (a monkey walk of 200 moves ran clean on it), so the unattended `/qa-loop` takes it; build it first (`cmake --build --preset macos-release --target BagiMahjong`), an older binary can fail on the engine's current config |
| Extra start flags | none |
| First scene | the table with `Setup` open (`Start()` opens it; an accepted action, a `reset` and a `set_state` close it) |
| Known state | `reset(seed, seats, hands, level \| levels)`, all optional; given values are kept for the next match (`seats` `"PCCC"`: a letter per seat, `P` a person, `C` a computer; `hands` 8 or 16; `level` 1..10 for all four seats or `levels` for each, never both; `src/Mahjong/CLAUDE.md`). `set_state` starts a position: `tests/qa/positions.py` |
| Out folder | `~/.claude/plans/qa/` |
| Bug area | `mahjong` (`engine` when the cause is in the engine) |
| Bug id prefix | `bug-` |
| Scenario folder | `tests/scenarios/` |
| Editor content files | `none` |
| Editor charter | `none` |

The game saves under `saves/` and writes `logs/matches/` in its working directory (both git-ignored), so **a session runs with `BAGI_MAHJONG_SAVE_DIR=` set empty**: the game started by the QA tools inherits the environment, and an empty value switches saving off (`src/Mahjong/Save/CLAUDE.md`). A monkey run from the shell: `BAGI_MAHJONG_SAVE_DIR= python3 engine/tools/qa/bagi_monkey.py --exe build/macos-debug/bin/BagiMahjong --invariants tests/qa/invariants.py --seed 1 --start '{"seats": "PCCC", "hands": 8}'`. The ctest entries of the scenarios (`BagiMahjongScenario.*`, `BagiMahjongQaReplay.*`, registered only with `MAHJONG_QA_TESTS`) get it empty from `CMakeLists.txt`; a scenario played by hand with `bagi_play.py` does not, set it in the shell.

**QA runs only on the owner's instruction** (`/qa`, `/qa-loop`, `tests/qa`, the scenario and replay ctest entries): they are not in the default ctest; switch them on with `cmake --preset <p> -DMAHJONG_QA_TESTS=ON` (they then include `MahjongQaChecks`).

## Invariants

The generic ones (no new Warning / Error / Fatal line, a version that never goes back, a listed action that is accepted, no canvas with layout `issues`) are in `engine/tools/qa/CLAUDE.md`. The game's are in `<invariants>`, which holds the equations in its docstring; the module is the truth.

- **State** (`check_state`): the shape of `get_state`; the points (the four scores keep their sum while the match goes on, a multiple of 10; a fresh match is 4 x 2000); **no peeking** (the hand is the viewer's own and as long as `concealedCount`, no seat lists tiles but `melds` and `bonus`, no `result` while the hand is played, `pendingTile` only in a claim or robbing window); **the tiles** the state shows plus the loose reserve and the dead wall are 136 or 144; the hands (`handsPlayed` in range, `match_over` exactly at the end, four hands and zero-sum `deltas` in a result).
- **Action** (`check_action`): a refused action changes nothing, the version included; an accepted one moves the version and its outcome names the phase the state shows; a person's discard leaves the hand; `next_hand` settles the hand the result showed. That `hand_over` lists only `next_hand` and `match_over` lists nothing is a fact of `list_actions`, which the module never sees: a charter checks it.
- **The charters' own** (`tests/qa/mahjong_ui_checks.py`, `tests/qa/positions.py`; a script puts `tests/qa` on `sys.path`): `ui_findings(tree, state, language, after_control_action)` (the score table and the standings are shown exactly in `hand_over` / `match_over`; `Setup`, `Rules`, `RulesAction`, `Options` are closed after a control action; the plates' and the centre panel's labels equal the state by screen position, the whole text in English and only the numbers in Russian; a canvas that is shown and not laid out, see "Known deviations"), raised with `session.flag(name, message, details, expect=...)`; `unexpected_ui_issues(tree, window)`; the named positions of `set_state`.

## Standing charters

A charter is one sentence; `/qa` takes the first when none is named.

| Charter | Covers |
|---------|--------|
| Hot seat with two and with three people | `reset` `PPCC` and `PPPC`: the `Handoff` cover between people, `seat` of `get_state` follows the person to act, no hand of another person on the cover |
| A language switch on every screen | `ui_click` `LanguageRu` / `LanguageEn` (canvas `Options`, the `Language` row of `config/nodes/MahjongOptions.xml`) on the table, `Options`, `Setup` (`NewGame` of `HudMenu` opens it), the rules pages and the score table; both languages, the plates' labels and the score table follow (`ui_findings`), a screenshot of each screen in both |
| The rules pages in every window | `Options` > `OptionsRules`, `RulesNext` to the last page, `RulesBack`, `RulesClose` (canvas `RulesAction`), in each size of `set_window`: the matrix and the narrow sizes of `tests/CLAUDE.md` ("shape helpers"), and `userScale` 1.5 |
| A whole match of four computers at every level | `reset` `CCCC` with `level` 1 to 10, `next_hand` to `match_over`, the points stay 4 x the start; levels 6 to 10 are Normal (`src/Mahjong/Game/CLAUDE.md`, "Levels"), a hand takes under a second in Debug, so a time budget per level is a guard only |
| The claim and robbing windows | `set_state` from `positions.py` (`ROBBING_DEAL`, `LIMIT_DEAL`, the log with `until`): the action buttons of the window, `pendingTile`, a claim and a pass, the result's `source` |
| The narrow windows | `set_window` 640 x 480 and 720 x 480 at `userScale` 1.5, 610 x 600 with no inset (the compact row `ActionsCompact`; with side insets the rule keeps `Actions`, `tests/CLAUDE.md`), 360 x 780 at density 2.6; `QaSession(ui_every=0)` and `unexpected_ui_issues(tree, window)` after each size, with `Options`, `Rules` and `Setup` open |

## Monkey

`engine/tools/qa/bagi_monkey.py` (`engine/tools/qa/CLAUDE.md`, "The monkey"); `--start` and `--kinds` are the columns.

| Charter | Start | Kinds |
|---------|-------|-------|
| Hot seat with two and with three people | `{"seats": "PPCC", "hands": 8}` | `action,reset,step` |
| A whole match of four computers at every level | `{"seats": "CCCC", "hands": 8}` | `action,reset,step` |
| A language switch on every screen | `{"seats": "PCCC", "hands": 8}` | all (`click` reaches the language rows; the walk never runs `ui_findings`, so the plates' and the score table's labels are not checked: the charter by hand does that) |
| The rules pages, the claim and robbing windows, the narrow windows | none: a walk has no `set_state`, does not read a page to its last one and does not call `unexpected_ui_issues` | none |

Budget per seed: the runner's default of 200 steps and `--minutes 3`, whichever ends first (a Debug game does 200 moves in about a minute). `monkey_moves` adds a `reset` per seat setup (`PCCC`, `PPCC`, `PPPC`, `CCCC`, 8 hands) and per level (1, 5, 10) and drops nothing: measured in Debug, a `set_window` takes 0.03 to 0.3 s, a `reset` of four computers at level 10 and a whole match 0.5 s.

## Known deviations

- **`generic.ui_not_laid_out`**: the engine's check (`check_ui_tree`) flags every canvas that is not `laidOut` without looking at `visible`, and a hidden screen that was never shown (`Setup`, `Rules`, `HandOver`, `Handoff`, ...) has no layout yet, so every walk and replay trips on it. It is in `KNOWN_DEVIATIONS` of the module for that reason only and it **hides a shown canvas that is not laid out**: `ui_findings` flags that case itself as `ui.visible_not_laid_out`, which a charter script raises (the monkey and the ctest replays do not call it). When the engine's check skips canvases with `visible: false`, remove the entry and the own check.
- `KNOWN_UI_ISSUES` (layout issues of a window that are not bugs): none today. The `ui_tree` of the table, `Setup`, `Options` and the rules pages has no `issues` at 1280 x 720, 640 x 480 and 720 x 480 (at `userScale` 1 and 1.5), 610 x 600 with side insets and 360 x 780 at density 2.6.

## The editor

This game has no editor charter, so `/qa` and `/qa-loop` skip their editor steps. A scenario whose header has `--editor` never goes into `tests/scenarios/`: the scenario ctests would start the editor with it, and `bagi_play.py` does not guard the content files.

# The screenshots of this repository

Read by the architect (the `**Shots:**` line of a plan), the conductor of `todo-loop` and the reviewer (before / after pictures of a slice that changes how something looks; the tool and the agents' rules: `engine/tools/shots/CLAUDE.md`). The command is `tools/ui_shots.py` (`tools/CLAUDE.md`): headless, manual clock, seed fixed, so one build gives equal pictures.

## Which scenes a node file changes

`config/nodes/Mahjong<Name>.xml` and the scenes that show it; a `**Shots:**` line names the scenes of the nodes the slice changes (a change of a component or of `config/UIStyle` reaches every scene that shows what it draws).

| Node | Scenes |
|------|--------|
| `Table`, `SeatPlates`, `CenterPanel`, `TileHover`, `Hud`, `HudMenu`, `HintsButton` | all nine (the table is under every screen) |
| `Actions`, `ActionsCompact` | `claim-window` |
| `HandOver`, `HandOverAction` | `score-table` |
| `MatchOver` | `standings` |
| `Setup` | `setup`, and `online` (dimmed behind the panel) |
| `Consent` | none (the upload question exists only in a browser build) |
| `Options`, `Rules`, `RulesAction` | `options`, `rules` |
| `Handoff` | `handoff` |
| `Online`, `OnlineEntry` | `online` |
| `Hints`, `HintsWhy` | none (the hints are off in every scene) |
| `Review`, `ReviewAction` | none (no scene opens the review of a hand) |

## Screenshots

```json
{
  "preset": "macos-debug",
  "targets": ["BagiMahjong"],
  "exe": "BagiMahjong",
  "command": ["{python}", "{root}/tools/ui_shots.py", "--exe", "{exe}", "--label", "{label}", "--out", "{out}", "--scenes", "{scenes}", "--window", "{window}"],
  "scenes": {
    "fresh-table": "the table after the deal, the person's seat at the bottom, no screen open",
    "claim-window": "the person may claim the last discard: the action buttons over the table",
    "score-table": "the score table after a won hand",
    "standings": "the standings at the end of the match",
    "setup": "the seat choice (New game)",
    "handoff": "the hot-seat cover between two people",
    "options": "the page Options over the table",
    "rules": "the rules page (Options, then Rules)",
    "online": "the online panel over Setup, its menu page"
  },
  "sizes": ["1920x1080", "720x1280"],
  "defaultSize": "1920x1080"
}
```
