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

For `/qa`, `/qa-loop` and `shots.py`; the template is `engine/.claude/rules/qa-project.md`.

## Replay of a reproduction (the todo agents)

"The replay commands of `qa-project.md`" for a `bug-*` entry:

- `BAGI_MAHJONG_SAVE_DIR= python3 engine/tools/control/bagi_play.py build/macos-debug/bin/BagiMahjong <scenario>` fails before the fix and passes after it.
- When the repro plan says `bagi_play` passes: `BAGI_MAHJONG_SAVE_DIR= python3 engine/tools/qa/bagi_qa.py replay --exe build/macos-debug/bin/BagiMahjong --invariants tests/qa/invariants.py <scenario>` exits 1 before the fix and 0 after it.

An uncut recording is cut first with `bagi_qa.py shrink`, or the report says why not. The ctests `BagiMahjongScenario.<short>` and `BagiMahjongQaReplay.<short>` exist only with `-DMAHJONG_QA_TESTS=ON`.

## Terms

`<engine>` is `engine`, `<R>` this repository, `<product>` `BagiMahjong` (the browser charter: "A browser game"), `<invariants>` `tests/qa/invariants.py`, `<out>` `Out folder` + `<date>-<slug>/`.

## Session

| Field | Value here |
|-------|------------|
| Product | `BagiMahjong` |
| Preset | `macos-debug` |
| Invariants module | `tests/qa/invariants.py` |
| Loop preset | `macos-release`; build it first: `cmake --build --preset macos-release --target BagiMahjong` |
| Extra start flags | none |
| First scene | the table with `Home` open (an accepted action, a `reset` or a `set_state` closes it) |
| Known state | `reset(seed, seats, hands, level \| levels)`, all optional and kept (`seats` `"PCCC"`; `level` or `levels`, never both: `src/Mahjong/CLAUDE.md`); `set_state`: `tests/qa/positions.py` |
| Out folder | `~/.claude/plans/qa/` |
| Bug area | `mahjong` (`engine` when the cause is in the engine) |
| Bug id prefix | `bug-` |
| Scenario folder | `tests/scenarios/` |
| Editor content files | the member `EDITOR_CONTENT_FILES` of `<invariants>`: `config/SceneConfig.xml` and every `config/nodes/Mahjong*.xml` |
| Editor charter | `none` |

**A session runs with `BAGI_MAHJONG_SAVE_DIR=` empty** (saving off; the ctests set it, `bagi_play.py` by hand does not). A monkey run: `BAGI_MAHJONG_SAVE_DIR= python3 engine/tools/qa/bagi_monkey.py --exe build/macos-debug/bin/BagiMahjong --invariants tests/qa/invariants.py --seed 1 --start '{"seats": "PCCC", "hands": 8}'`.

**QA runs only on the owner's instruction**: the scenario and replay ctests (and `MahjongQaChecks`) need `cmake --preset <p> -DMAHJONG_QA_TESTS=ON`.

### A browser game

The product is `engine/tools/web/web_app.py` as `launch(exe=...)` (`engine/.claude/rules/control-web-link.md`) over a `web-debug` page; SDK, venv and the shaders' cook: `docs/web.md`. From the root:

```bash
cmake --preset web-debug -DENGINE_WEB_SHADER_DIR="$PWD/build/macos-release/cooked/BagiMahjong" && cmake --build --preset web-debug --target BagiMahjong
python3 engine/tools/web/package.py build/web-debug/bin build/web-control-dist/mahjong --app BagiMahjong --web-app web/app.json
PATH="$PWD/build/web-venv/bin:$PATH" BAGI_WEB_DIST="$PWD/build/web-control-dist/mahjong" python3 <the session's script>
```

- `bagi_qa.py` takes the same `PATH` and absolute `BAGI_WEB_DIST`.
- Exit 77 / `SKIPPED:`: the charter is skipped.
- No `set_window` (`--window` / `--density` in `extra`), no `--editor`; fresh storage each launch (the tester question over `Home`).
- A page slower than `DEFAULT_STARTUP_TIMEOUT` is an `engine` entry.
- A finding is replayed on the desktop first; one only in the page: `bagi_qa.py replay --exe engine/tools/web/web_app.py` above, its scenario only in `bug-<short>-repro.md`, never `tests/scenarios/`; area `engine` if the cause is the bridge, page or engine.

## Invariants

Generic: `engine/tools/qa/CLAUDE.md`; the game's: `<invariants>` (its docstring is the truth).

- `hand_over` lists only `next_hand` and `match_over` nothing: the module never sees `list_actions`, a charter checks it.
- **The charters' own** (`tests/qa/mahjong_ui_checks.py`, `tests/qa/positions.py`; put `tests/qa` on `sys.path`): `ui_findings(tree, state, language, after_control_action)` (raise with `session.flag`), `unexpected_ui_issues(tree, window)`, `set_state` positions.
- **A hand seen being won holds its score table back** for `kWinHoldSeconds` of game time (`src/Mahjong/Table/UiPalette.h`), while the burst plays: step past it before `ui_findings`, or `HandOver` "is not shown in the phase 'hand_over'" is a false finding.

## Standing charters

| Charter | Covers |
|---------|--------|
| Hot seat with two and with three people | `reset` `PPCC`, `PPPC`: the `Handoff` cover, `seat` follows the actor, no other hand shown |
| A language switch on every screen | `LanguageRu` / `LanguageEn` (canvas `Options`) on the table, `Home`, `Options`, `Setup`, the rules pages, the score table; `ui_findings`; a shot of each in both |
| The rules pages in every window | `Options` > `OptionsRules`, `RulesNext` to the last page, `RulesBack`, `RulesClose` (canvas `RulesAction`), in each `set_window` size of `tests/CLAUDE.md` ("shape helpers") and `userScale` 1.5 |
| A whole match of four computers at every level | `reset` `CCCC`, `level` 1 to 8, `next_hand` to `match_over`, points stay 4 x the start |
| The claim and robbing windows | `set_state` from `positions.py` (`ROBBING_DEAL`, `LIMIT_DEAL`, the log with `until`): the window's buttons, `pendingTile`, a claim and a pass, the result's `source` |
| The narrow windows | `set_window` 640 x 480 and 720 x 480 at `userScale` 1.5, 610 x 600 no inset (`ActionsCompact`), 360 x 780 at density 2.6; `QaSession(ui_every=0)`, `unexpected_ui_issues` after each, `Options`, `Rules`, `Home`, `Setup` open |
| The editor: edit a node of the table and save into the overlay | `launch(exe=..., editor=True)`, `widen_left_dock`, `select_node(session, "CenterPanel")`, `set_number_field(session, LAYER_FIELD, 11)`, `dirty` then `save`; `compare_scene_files` (`config/SceneConfig.xml` vs `scene_document(session)["file"]`, `MahjongScene`) shows only `{"kind": "attribute", "path": "nodes/MahjongCenterPanel", "name": "layer", "value": "11"}`; a second session on the same `content_overlay` shows it, log clean; shots before/after Save and of the restart; `git status --short` unchanged |
| The browser page: a match over the bridge in both languages and in a phone window | "A browser game"; first `ui_click` `Consent` / `ConsentDecline` once its show ends; never `SetupOnline`. `reset` `PCCC` 8 hands to `match_over`; one claim window (`robbing_deal()`, `CLAIM_WINDOW_ACTIONS`, `Handoff` → `Reveal`); `ui_findings`; both languages on table, `Options`, score table; a session with `extra=("--window=360x780", "--density=2.6")` and `unexpected_ui_issues`; shots judged by eye (no reference compare) |

## Monkey

`--start` and `--kinds` of `engine/tools/qa/bagi_monkey.py` are the columns.

| Charter | Start | Kinds |
|---------|-------|-------|
| Hot seat with two and with three people | `{"seats": "PPCC", "hands": 8}` | `action,reset,step` |
| A whole match of four computers at every level | `{"seats": "CCCC", "hands": 8}` | `action,reset,step` |
| A language switch on every screen | `{"seats": "PCCC", "hands": 8}` | all (no `ui_findings`) |
| The rules pages, the claim and robbing windows, the narrow windows | none (no `set_state`) | none |
| The editor: edit a node of the table and save into the overlay | none (no ImGui) | none |
| The browser page: a match over the bridge in both languages and in a phone window | none (would click `Online`) | none |

Budget per seed: 200 steps or `--minutes 3`.

## Known deviations

- `KNOWN_DEVIATIONS`: nothing today.
- `KNOWN_UI_ISSUES`: none today (no `issues` in the charters' window sizes).

Not filed by the editor charter:

- Save writes the live scene: run-time changes become `<node ref>` overrides, `editor.saved_scene_changed` even with nothing edited (engine entries `editor-play-in-editor`, `prefab-overrides-reflection`).
- `ui_tree` may call `HintButton` too small in a small landscape viewport.

A finding: a lost `<node ref>`, the edit missing, a saved scene that fails or warns, a write into the checkout.

## The editor

The editor charter is run by `/qa` with a session script over `engine/tools/qa/bagi_qa_editor.py` (general rules: "The editor" of `engine/.claude/rules/qa-project.md`); `/qa-loop` skips it while `Editor charter` is `none`.

- The script `flag`s a `compare_scene_files` violation and is the reproduction in `bug-<short>-repro.md`.
- A scenario with `--editor` never goes into `tests/scenarios/` (`bagi_play.py` does not guard the content files).

# The screenshots of this repository

For the architect (`**Shots:**`), the `todo-loop` conductor and the reviewer (`engine/tools/shots/CLAUDE.md`). The command is `tools/ui_shots.py` (`tools/CLAUDE.md`).

## Which scenes a node file changes

`config/nodes/Mahjong<Name>.xml` → the scenes showing it; a component or `config/UIStyle` change reaches every scene that shows what it draws.

| Node | Scenes |
|------|--------|
| `Table`, `SeatPlates`, `CenterPanel`, `TileHover`, `Hud`, `HudMenu`, `HintsButton` | all twenty-three (the table is under every screen) |
| `Actions`, `ActionsCompact` | `claim-window`, `riichi-claim` |
| `HandOver`, `HandOverAction` | `score-table`, `burst-salute`, `riichi-score`, `riichi-draw` |
| `MatchOver` | `standings`, `burst-confetti` |
| `Bursts` | `burst-win`, `burst-dragon`, `burst-kong`, `burst-salute`, `burst-confetti` |
| `Home` | `home`, and `setup`, `setup-rules`, `online`, `online-host` (the backdrop behind their dim) |
| `Setup` | `setup`, `setup-rules`, and `online` and `online-host` (dimmed behind the panel) |
| `Consent` | none (browser build only) |
| `Options`, `Rules`, `RulesAction` | `options`, `rules` |
| `Stats` | `stats` |
| `Handoff` | `handoff` |
| `Online` | `online`, `online-host` |
| `Hints`, `HintsWhy` | none (hints off in every scene) |
| `Practice` | none (no scene opens it) |
| `TutorialScreen` | none (no scene opens it; its `?` in the title of `Setup` is in `setup`, its `Learn` on `Home` in `home`) |
| `Review`, `ReviewAction` | none (no scene opens it) |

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
    "home": "the home screen (New game over the table)",
    "setup": "the seat choice (New game, then Set up match)",
    "handoff": "the hot-seat cover between two people",
    "options": "the page Options over the table",
    "rules": "the rules page (Options, then Rules)",
    "online": "the online panel over Setup, its menu page",
    "setup-rules": "the seat choice with the Hong Kong rules chosen in the dropdown of the rules",
    "online-host": "the form of a room to host (the online panel, then Host)",
    "stats": "the screen Statistics (Options, then Statistics) over the numbers of tests/golden/stats/stats.save",
    "burst-win": "the sparks of a limit hand a person has just won, on the winning tile; the score table is still held back",
    "burst-dragon": "the sparks on the kong of a red dragon a person has just claimed",
    "burst-kong": "the small sparks on a concealed kong the person has just declared",
    "burst-confetti": "the confetti over the standings after a person won the last hand of the match",
    "burst-salute": "the salute over the score table of a limit hand a person has just won",
    "riichi-table": "the table after the deal of a riichi match, the person's seat at the bottom",
    "riichi-score": "the score table of a declared riichi hand won on a discard: yaku lines in han, then han, fu and points",
    "riichi-draw": "the screen after a drawn hand under riichi, waiting seats marked and paid",
    "riichi-claim": "the person may claim a discard under riichi: a pung with the red five and one without it, told apart by their pictures",
    "riichi-marks": "mid hand under riichi: two dora indicators, the left seat's concealed kong and riichi stick, the honba and bets words, the viewer in furiten"
  },
  "sizes": ["1920x1080", "720x1280"],
  "defaultSize": "1920x1080"
}
```
