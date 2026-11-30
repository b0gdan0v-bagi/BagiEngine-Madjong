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

`<engine>` is `engine`, `<R>` this repository, `<product>` `BagiMahjong` (`build/<preset>/bin/BagiMahjong`; the browser charter starts a page in its place, "A browser game"), `<invariants>` `tests/qa/invariants.py`, `<out>` the folder of one session (`Out folder` + `<date>-<slug>/`).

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
| Editor content files | the member `EDITOR_CONTENT_FILES` of `<invariants>`: `config/SceneConfig.xml` and every `config/nodes/Mahjong*.xml` |
| Editor charter | `none` |

The game saves under `saves/` and writes `logs/matches/` in its working directory (both git-ignored), so **a session runs with `BAGI_MAHJONG_SAVE_DIR=` set empty**: the game started by the QA tools inherits the environment, and an empty value switches saving off (`src/Mahjong/Save/CLAUDE.md`). A monkey run from the shell: `BAGI_MAHJONG_SAVE_DIR= python3 engine/tools/qa/bagi_monkey.py --exe build/macos-debug/bin/BagiMahjong --invariants tests/qa/invariants.py --seed 1 --start '{"seats": "PCCC", "hands": 8}'`. The ctest entries of the scenarios (`BagiMahjongScenario.*`, `BagiMahjongQaReplay.*`, registered only with `MAHJONG_QA_TESTS`) get it empty from `CMakeLists.txt`; a scenario played by hand with `bagi_play.py` does not, set it in the shell.

**QA runs only on the owner's instruction** (`/qa`, `/qa-loop`, `tests/qa`, the scenario and replay ctest entries): they are not in the default ctest; switch them on with `cmake --preset <p> -DMAHJONG_QA_TESTS=ON` (they then include `MahjongQaChecks`).

### A browser game

The product of the browser charter is `engine/tools/web/web_game.py` as the executable (`launch(exe=...)`; its contract: `engine/.claude/rules/control-web-link.md`). Only a Debug page dials the control bridge, so the page is a `web-debug` build. The Emscripten SDK, the `-local` presets and the Playwright venv `build/web-venv`: `docs/web.md` (its head and "Browser smoke"). From the root:

```bash
cmake --preset web-debug && cmake --build --preset web-debug --target BagiMahjong
python3 engine/tools/web/package.py build/web-debug/bin build/web-control-dist/mahjong --game BagiMahjong --app web/app.json
PATH="$PWD/build/web-venv/bin:$PATH" BAGI_WEB_DIST="$PWD/build/web-control-dist/mahjong" python3 <the session's script>
```

- A worker folder runs `export EM_CACHE="$PWD/build/emcache-web" EMSDK_PYTHON="$(command -v python3.14)"`, builds the preset `web-debug-local` of its `CMakeUserPresets.json` and packages `build/web-debug-local/bin`.
- `bagi_qa.py` on the page takes the same `PATH` and `BAGI_WEB_DIST` (absolute). The venv goes on `PATH` because `web_game.py` itself falls back only to `engine/build/web-venv`.
- Without a dist, Playwright or the browser `web_game.py` exits 77 and the launch fails with its `SKIPPED:` line: report the charter as skipped.
- What differs from the desktop game: no `set_window` (the size is `--window` / `--density` in `extra` of the launch), no `--editor`, `status.window.headless` is false, and `BAGI_MAHJONG_SAVE_DIR` means nothing (each launch opens a new browser context, so the storage is empty and the tester question lies over `Setup`).
- `QaSession` waits for a page no longer than for a desktop game (`DEFAULT_STARTUP_TIMEOUT` of `engine/tools/control/game_process.py`): a page that takes longer goes into the report and is an `engine` entry.
- A finding of the browser charter is first replayed on the desktop build (`bagi_qa.py replay` as under "Replay of a reproduction", which tolerates the refused click on `Consent`). One that recurs only in the page is replayed with `bagi_qa.py replay --exe engine/tools/web/web_game.py` in the environment above; its scenario stays in `bug-<short>-repro.md` and never goes into `tests/scenarios/` (the scenario ctests play the desktop executable). Its area is `engine` when the cause is the bridge, the page or the engine.

## Invariants

The generic ones (no new Warning / Error / Fatal line, a version that never goes back, a listed action that is accepted, every shown canvas laid out, no canvas with layout `issues`) are in `engine/tools/qa/CLAUDE.md`. The game's are in `<invariants>`, which holds the equations in its docstring; the module is the truth.

- **State** (`check_state`): the shape of `get_state`; the points (the four scores keep their sum while the match goes on, a multiple of 10; a fresh match is 4 x 2000); **no peeking** (the hand is the viewer's own and as long as `concealedCount`, no seat lists tiles but `melds` and `bonus`, no `result` while the hand is played, `pendingTile` only in a claim or robbing window); **the tiles** the state shows plus the loose reserve and the dead wall are 136 or 144; the hands (`handsPlayed` in range, `match_over` exactly at the end, four hands and zero-sum `deltas` in a result).
- **Action** (`check_action`): a refused action changes nothing, the version included; an accepted one moves the version and its outcome names the phase the state shows; a person's discard leaves the hand; `next_hand` settles the hand the result showed. That `hand_over` lists only `next_hand` and `match_over` lists nothing is a fact of `list_actions`, which the module never sees: a charter checks it.
- **The charters' own** (`tests/qa/mahjong_ui_checks.py`, `tests/qa/positions.py`; a script puts `tests/qa` on `sys.path`): `ui_findings(tree, state, language, after_control_action)` (the score table and the standings are shown exactly in `hand_over` / `match_over`; `Setup`, `Rules`, `RulesAction`, `Options` are closed after a control action; the plates' and the centre panel's labels equal the state by screen position, the whole text in English and only the numbers in Russian), raised with `session.flag(name, message, details, expect=...)`; `unexpected_ui_issues(tree, window)`; the named positions of `set_state`.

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
| The editor: edit a node of the table and save into the overlay | `launch(exe=..., editor=True)`; `widen_left_dock`, `select_node(session, "CenterPanel")`, `set_number_field(session, LAYER_FIELD, 11)` (the node file says 10); `dirty` is true, `save`, `dirty` is false; `compare_scene_files` of `config/SceneConfig.xml` against `scene_document(session)["file"]`, scene `MahjongScene`, with the one edit `{"kind": "attribute", "path": "nodes/MahjongCenterPanel", "name": "layer", "value": "11"}`, every `<node ref>` staying; a second session on the same `content_overlay` shows the new layer (`scene_tree`) with no new Warning, Error or Fatal line; `shot(label, 1280)` of the selected node before Save, after Save and of the second start; `git status --short` at the end as before |
| The browser page: a match over the bridge in both languages and in a phone window | the product of "A browser game". In each session first answer the tester question, `ui_click` canvas `Consent`, element `ConsentDecline`, after a `step` long enough for its show to end (a click during it is eaten): nothing is sent. Never `SetupOnline`, the `Online` button of `Setup` (the shipped `webServer` is the hosted room server). `reset` `PCCC` with `hands` 8, listed actions to `hand_over`, `next_hand` and on to `match_over`; one claim window by `set_state` (`robbing_deal()` and `CLAIM_WINDOW_ACTIONS` of `positions.py`, the `Handoff` cover answered with `Reveal`); `ui_findings` after control actions; `LanguageRu` / `LanguageEn` on the table, `Options` and the score table; a second session at a phone window (`extra=("--window=360x780", "--density=2.6")`, a size of the narrow-windows charter) with `unexpected_ui_issues(tree, window)`; a shot of the table, the claim window, the score table, the standings and `Options`, looked at by eye (the browser renders other pixels than the desktop: no reference compare) |

## Monkey

`engine/tools/qa/bagi_monkey.py` (`engine/tools/qa/CLAUDE.md`, "The monkey"); `--start` and `--kinds` are the columns.

| Charter | Start | Kinds |
|---------|-------|-------|
| Hot seat with two and with three people | `{"seats": "PPCC", "hands": 8}` | `action,reset,step` |
| A whole match of four computers at every level | `{"seats": "CCCC", "hands": 8}` | `action,reset,step` |
| A language switch on every screen | `{"seats": "PCCC", "hands": 8}` | all (`click` reaches the language rows; the walk never runs `ui_findings`, so the plates' and the score table's labels are not checked: the charter by hand does that) |
| The rules pages, the claim and robbing windows, the narrow windows | none: a walk has no `set_state`, does not read a page to its last one and does not call `unexpected_ui_issues` | none |
| The editor: edit a node of the table and save into the overlay | none: a walk knows no ImGui | none |
| The browser page: a match over the bridge in both languages and in a phone window | none: a walk would click `Online` | none |

Budget per seed: the runner's default of 200 steps and `--minutes 3`, whichever ends first (a Debug game does 200 moves in about a minute). `monkey_moves` adds a `reset` per seat setup (`PCCC`, `PPCC`, `PPPC`, `CCCC`, 8 hands) and per level (1, 5, 10) and drops nothing: measured in Debug, a `set_window` takes 0.03 to 0.3 s, a `reset` of four computers at level 10 and a whole match 0.5 s.

## Known deviations

- `KNOWN_DEVIATIONS` of the module holds nothing today.
- `KNOWN_UI_ISSUES` (layout issues of a window that are not bugs): none today. The `ui_tree` of the table, `Setup`, `Options` and the rules pages has no `issues` at 1280 x 720, 640 x 480 and 720 x 480 (at `userScale` 1 and 1.5), 610 x 600 with side insets and 360 x 780 at density 2.6.

These are no names but properties the editor charter meets, so they are not filed (a name in `KNOWN_DEVIATIONS` would hide real faults):

- Save writes the live scene, so what the components changed at run time (the visibility of a canvas or an element, tile pictures; a changed element brings its canvas's whole element list) becomes an override on a `<node ref>` and shows as `editor.saved_scene_changed` beside the asked edit, also with nothing edited (engine entries `editor-play-in-editor` and `prefab-overrides-reflection`; `engine/.claude/rules/control-scene-api.md`, "Saving (`scene_save`)": it writes the live scene).
- `ui_tree` may call `HintButton` too small in a small landscape viewport (a `SceneView` canvas has no floor).

What is a finding there: a lost `<node ref>`, the asked edit missing, a saved scene that does not load or logs a warning, a write into the checkout.

## The editor

The editor charter of "Standing charters" is run by `/qa` with a script of the session over the moves of `engine/tools/qa/bagi_qa_editor.py` (the general rules: "The editor" of `engine/.claude/rules/qa-project.md`); `/qa-loop` skips it while `Editor charter` of "Session" is `none`.

- Save writes the copy in the content overlay (`QaSession` starts every editor with `--content-overlay`), never the checkout; the guard over `Editor content files` is the second line.
- A violation of `compare_scene_files` is the script's to `flag`, once the properties under "Known deviations" are set aside. With no ready command, the session's script is its reproduction and goes into `bug-<short>-repro.md`.
- A scenario whose header has `--editor` never goes into `tests/scenarios/`: the scenario ctests would start the editor with it, and `bagi_play.py` does not guard the content files.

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
| `Practice` | none (no scene opens the practice) |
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
