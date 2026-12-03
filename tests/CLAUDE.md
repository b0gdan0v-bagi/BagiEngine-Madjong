# tests/ — the two gtest executables and the smoke tests

Rules of the engine: `engine/.claude/rules/tests-module.md`. New rule code gets a gtest case. **Which executable:** tests of what ships go to `MahjongTests`; tests of `Arena/`, `Analyzer/`, `ToolsCommon/`, the control adapter's match tests and computer-player cases of 2 s or more in Debug go to `MahjongToolsTests` (`<p>-apk` leaves it out), whose files the regex of `CMakeLists.txt` names. A new feature gets a new test file when the existing one is big and shared. `MahjongTypesCheck` covers `tests/` too. **This file says which helper to reach for and the rules a test must keep, not what each test checks;** a test file is named after what it tests (`<Thing>Test.cpp`).

## Helpers (header only)

Included as `<tests/Name.h>` (the repository root is the include root of both). Look in the header for the names; before writing a helper, find the one that has it.

| Header | Use it for |
|--------|-----------|
| `FixedWall.h` | **every test that needs to know what a seat holds or draws**: `FixedWallSpec` (notation texts), `MakeFixedDeal` / `MakeFixedWall` / `MakeModel`, the sample position, tile id lists |
| `HandTestSupport.h` | seats, tiles from notation (`T("5p")`), seeded hands, the quiet table (`QuietSpec`), random play (`PlayHand`), score totals. A failing case never crashes: it reads through `Require` / `At` / `Back` of `<Common/Require.h>` |
| `ComputerTestSupport.h` | the shared positions of the computer player (waits, the open pung of 5p, the window South answers), the rng's position, weights, a shipped preset by name (`PresetNamed`), a profile without its plan's gate (`WithoutWorth`). **`SameTableView` is the one comparison of views** |
| `ComputerSearchTestSupport.h`, `ComputerThinkingHold.h` | the search tests' share; `ScopedHold` parks every search task |
| `ArenaTestSupport.h` | arena players and the one strength reference of Normal (`kStrength...`) |
| `OwnDrawsTestSupport.h` | views made by hand (no model) and rated discards |
| `HongKongWaitSupport.h` | the positions of `HongKongWaitTest` and `HongKongHintsTest`: hand-made views of a seat that waits under `hong-kong` |
| `HintsTestSupport.h` | hints, coach, calling marks without a scene; `SwappedOthersModel` proves no peeking |
| `ScoreTestSupport.h` | score inputs from notation, meld builders, the expected rule numbers, the classic payments, `HongKongSettings()` and the preset's minimum (`kHongKongMinimumFan`) |
| `ScoreTableTestSupport.h` | score tables from the text of a `<table>` element, over a base or whole; rules with such a table over the classic; the shipped classic table |
| `RulesGoldenSupport.h` | the records of `golden/rules/`: their rule sets, line formats, first-difference messages, scripted hands, and the adapters (the one place a change of the rules' interface is met) |
| `ShantenReference.h` | the search over a hand's readings that the shipped `Shanten` has to agree with; the seeded hands of the shanten tests (`HandMaker`) |
| `MahjongJsonTestSupport.h` | canonical JSON and `golden/` files; a defect in a line is made with the engine's `JsonWith` / `JsonWithout` |
| `MahjongControlTestSupport.h`, `MahjongGameControlFixture.h` | the control adapter's answers as owned replies (a failure fails the test); the fixture of a game and its adapter, no scene |
| `GameFileEnvironments.h` | keeps a binary off the disk (logs to a session folder, saving off): a file whose cases build a game includes it |
| `MatchTestSupport.h`, `SessionTestSupport.h`, `MatchLogTestSupport.h`, `OldLogSupport.h` | match invariants (`MatchAudit`); who sits at a session and a hand played there with a stand-in for its people; playing a match out and replaying its log, fake upload sinks; a log with the passes of a settled window's other seats put in (`WithSettledWindowPasses`) |
| `StringsTestSupport.h` | the shipped strings and the online notice texts (`OnlineNoticeTexts`); `ShippedWords(language)` is shared: never switch its language (`LoadShippedWords` for a table a file switches) |
| `ShippedScene.h`, `ShippedThemes.h`, `ShippedTableLayout.h`, `ShippedHudValues.h` | the shipped config files from the source tree. `ShippedScene.h` is **the one place** that knows where the scene is and expands the node refs; `ShippedTableLayout.h` has `MakeTableLayout` / `RebuildTableLayout` over the shipped spec; a table component made outside `MahjongTableTestBase` is handed the spec (`UseLayoutSpec`) |
| `MahjongTableTestSupport.h` | `MahjongTableTestBase`: the shipped scene and the game, a recording renderer as big as the view (a view point is a pixel), input (`Click`, `Tap`, `HoverAt`), canvases and elements (may be null: read through `Require`), panels and flights; `QuitCounter` counts the quit requests while it lives. `Click` and `HoverAt` are true when a handler **other than the table and the hints** took it; a canvas just shown or hidden consumes clicks until `SettleTransitions()` ran. Loads `en`; flights off |
| `MahjongTouchTestSupport.h`, `TableShapeTestSupport.h` | the window size matrix and the phone, narrow and compact windows (`ForEachTableWindow`, `SetWindow`: `TearDown` gives the density back), clearance and word-fit checks; the fixture of the portrait, narrow and wide tables |
| `MahjongButtonSupport.h` | a button is one composed element: its action, value and text as written or as shown. Whether an element takes clicks is `IsInteractive()`, never the field `interactive` |
| `CoachCardTestSupport.h` | the coach card's variables and its longest texts |
| `RectTestSupport.h`, `UiStyleTestSupport.h` | rects without a scene (`kMinTouch`, tolerances); colours of the palette, contrast checks (`kKnownLowContrastPairs`: pairs of `classic` only, never held to the ratio) |
| `AtlasTestSupport.h` | an atlas from the source tree |
| `TutorialTestSupport.h` | the shipped hand and steps of the tutorial, the hand's reader over a text, one action of a `TutorialTable`, a runner that writes a progress |
| `MahjongTutorialSceneSupport.h` | the fixture of the tutorial on the shipped scene (a temporary save folder, so the offer is made): the state by `tutorial_state`, a walk through the guided hand as a player (mouse or touch) with a hook per step |
| `MahjongRoomsJudge.h` | judges every text a room sends. `rooms_smoke.py` holds the same rule in Python: **change both together** |
| `MahjongHubTransport.h`, `MahjongOnlineTestSupport.h`, `MahjongGameOnlineTestSupport.h`, `MahjongOnlineTableTestSupport.h` | the engine's `HubWorld` for the game (`HubPlayer` plays the first listed action, so a match needs computers to win a hand); `MahjongSeatedGame` and its texts; a `MahjongGame`'s client over the hub; the scene beside the hub |

## Files worth a note

- **`golden/stats/*.save`** are statistics slots of earlier builds (`MahjongStatsTest`; `stats.save` has no online numbers, `stats_online.save` has them): each written once, never rewritten, a later build has to read it.
- **Goldens:** `MahjongRng` (values), `ComputerLevel` (scores of Normal), `RuleSetClassicGolden` (the classic play of whole matches), `ArenaClassicRules` (its arena report), `ArenaReportJson`, `ArenaChartsReport`, `ArenaLogsReport`, `AnalyzerReport` (bytes of `golden/`), `MatchLogGolden` (real old logs: copy more from `logs/matches/`, no names), `MahjongGameSetState`. `ComputerSearchCost` is disabled cost cases, run in Release (`docs/bot-search.md`). `ArenaHandPlanShare` is a disabled measurement (the share of hands with a plan active), run by hand in Release.
- **`golden/rules/`** (`RulesGolden*Test.cpp`, `ArenaRulesGoldenTest.cpp`) is the record of the rules as the former C++ scored them, which the data has to match (`docs/rules-in-data.md`, "The proof before the deletion"). **It is never written again** and has no writer, so the corpus generator, the chooser and the positions its checks play do not change either; only the arena reports, which follow the computer player, have one (a `DISABLED_Write...` case run by hand). A golden test reaches the rules through the adapters.
- **No peeking** is proved by `ComputerView`, `ArenaTester`, `AnalyzerRun`, `HudFacts`, `TutorialSteps`.
- **`TableLayout`:** properties, not pixels (tile sizes are read from the layout); the exact numbers are the named goldens `TheLandscapeTableKeepsTheNumbersOfItsDesign`, one per other shape.
- **`MahjongSceneFiles`:** `kSceneNodes` is the one table of nodes and the contract of the table canvases. `MahjongTableAlloc` runs in `macos-profile` only.
- **Python, no build:** `collect_logs_test.py` (ctest `MahjongCollectLogs`, a fake verifier), `mahjong_tune_test.py` (ctest `MahjongTune`, fake arena scripts, the C++ it mirrors read from the sources).
- **QA runs only on the owner's instruction** (`/qa`, `/qa-loop`, `qa/`, `scenarios/`): their ctest entries exist only after `cmake --preset <p> -DMAHJONG_QA_TESTS=ON`.
- **`qa/`** (ctest `MahjongQaChecks` through `qa/run_tests.py`: unittest, no game; 77 when the engine has no `tools/qa`): the invariants (`invariants.py`, real answers in `real_states.py`), `mahjong_ui_checks.py` (`KNOWN_UI_ISSUES` is the one place of known layout issues) and `positions.py` (the positions of `control_smoke.py`: change a deal in both).
- **`scenarios/`** (`*.jsonl`, ctests `BagiMahjongScenario.<file>` and `BagiMahjongQaReplay.<file>`): control sessions with hand-written `expect`s and the positions of `qa/positions.py` copied in. A new file gets both entries at the next build; its header needs `--headless` and `--manual-clock`. `screens-follow-hand` points into `ui_tree` by canvas index of `config/SceneConfig.xml`, so a node added or moved shifts them: ask `ui_tree` for the new indexes.
- **`rooms_smoke.py`** (ctest `BagiMahjongRoomSmoke`), **`control_smoke.py`** (ctest `BagiMahjongControlSmoke`) and **`tutorial_smoke.py`** (ctest `BagiMahjongTutorialSmoke`): drive `BagiMahjongServer` / `BagiMahjong --headless --control` with the engine's control tools loaded from `BAGI_ENGINE_DIR`; they do not build the executable (missing: skip, 77). The last two set `BAGI_MAHJONG_SAVE_DIR` and `BAGI_MAHJONG_LOG_DIR` to temp folders, so a game of theirs offers the tutorial over `Setup` until it is answered or a `reset` closes the panel: a scenario that clicks `Setup` first skips it. By hand: `BAGI_ENGINE_DIR=engine python3 tests/<name>.py --exe <executable>`.
