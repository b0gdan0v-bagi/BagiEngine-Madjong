# tools/

- `arena/main.cpp`, `charts/main.cpp`, `analyzer/main.cpp` — thin `main`s of `BagiMahjongArena`, `BagiMahjongCharts` and `BagiMahjongAnalyzer`; the logic and contract are in `src/Mahjong/Arena/CLAUDE.md`, `src/Mahjong/Analyzer/CLAUDE.md` and `docs/bot-arena.md`, `docs/charts-claims.md`, `docs/charts-discards.md`, `docs/ev-analyzer.md`.
- `server/` — `main.cpp` of `BagiMahjongServer` (`src/Mahjong/Online/CLAUDE.md`) and the Railway IaC partial of the room service (`package-lock.json` is a copy of `web/`'s, only the name differs). Deploy: `docs/web.md`.
- `ui_shots.py` — the UI scenes from `BagiMahjong --headless --control --manual-clock`, each as `<NN>-<scene>-<W>x<H>.png` plus a copy scaled to 640 on its longer side; options in `--help`.
  - `--out` must be outside any git work tree (the tool refuses one inside); pictures are never committed.
  - `--scenes a,b` writes **only the small copy**: the set of the todo loop (`.claude/rules/qa-project.md` maps node files to scenes); the small file name is the pairing key of `engine/tools/shots/shots.py diff`. Two runs of one build give byte-equal pictures.
  - `--density D`: names carry the picture size only, so use one label (folder) per density; the todo loop's set stays at 1. `--theme <id>` picks a theme through `Options` first; use one label per theme.
  - `--safe-area T,R,B,L` (window units, the order of `set_window`'s `safeArea`) gives the window a phone's insets by one `set_window` before the theme and the scenes; names carry no insets, so one label per set.
  - `--window WxH` (the size is the headless window's from its start) is made by a **temporary** `config/SDLWindowConfig.xml`, removed in a `finally` (also on Ctrl-C and SIGTERM); the tool refuses to start when that file already exists.
  - A screen that opens gets `MOTION_FRAMES` on the manual clock before the picture (a card's show fades for 0.18 s).
- `collect_logs.py` — gathers testers' match logs into `logs/collected/`, each once, with `index.json`, verified by `BagiMahjongArena --logs=DIR --check`. It **never hides a drop**: a log that does not replay is not copied and goes to the index as `dropped` with the reason. `--recheck` after a rules change. Refuses a `--to` that git would track. `--store URL` downloads the web service's matches; one is deleted on the server only after its file is read back equal, and an unfinished one waits as `<id>.part` until it ends or idles (`state.json`). Exit 0 / 1 (verifier or request failed) / 2. Test: `tests/collect_logs_test.py` (ctest `MahjongCollectLogs`). Contract: `docs/tester-match-logs.md`.
- `mahjong_tune.py` — `train` and `judge` of the weighted computer player's weights (method, numbers, verdict rule: `docs/bot-weights.md`).
  - `WEIGHTS` is the one list a coordinate is added to.
  - **A tie generation** (every elite member a twin of the mean: it played the same hands) does not move `mu` and widens `sigma` by 1.25 up to the start sigma; its record has `"tie": true`.
  - Logs and the ledger are **refused inside any git work tree** and never overwritten. `--resume` must write the same bytes as an uninterrupted run, which is why the state is kept at the log's 6 decimals.
  - Seed ranges are guarded and a bad one is refused, never clamped: the judged ranges (`JUDGED_RANGES`, constants, not options) are never trained or explored on. The start weights must score exactly 0 against Normal, else it stops.
  - `--rules` (both commands, default the classic): the name and hash the arena reports (one call, `probe_rules`) go into the log's header and the ledger's keys **only for rules other than the classic**, so classic logs and entries keep their bytes. A log of other rules is neither resumed nor judged from (`--weights` takes any), and every call must report the same identity (a preset file edited during a run).
  - `--base` / `--start` (`train`): the weights go on a base player (a level or a spec with knobs, default `normal`) and the mean starts at given weights (default Normal's); the monitoring call then pairs the mean with the start on the base, which must score exactly 0. The header gets `base` only when it is not `normal`, so a default run keeps its bytes; `judge` refuses a log of another base (its rule pairs with Normal).
  - `judge` takes the last `newMean` of a **finished** log (never a best generation) or explicit `--weights`. **A call plays once per weights and rules** (the ledger), and the verdict is a function of the ledger, so a repeat prints the same bytes; a failed call has no entry and is played by the next command.
  - Exit 0 / 1 (the arena or a file failed) / 2 (refused). Test: `tests/mahjong_tune_test.py` (ctest `MahjongTune`).
- `make_tiles.py`, `make_emblems.py`, `make_icons.py` — the art (below).
- `make_app_icons.py` — the web app icons (`web/icons/`) from the Red Dragon cell on the `classic` felt (a copy of the colour: the icon does not follow the theme). Run it after a change of the art; `--check` compares the pixels.
- `web_smoke.py` — the browser smoke of the packaged page (`engine/tools/web/package.py --game BagiMahjong`); Playwright as in `engine/tools/web/CLAUDE.md`, "The browser smoke". `python tools/web_smoke.py --dist dist --browser-channel chrome --expect-console "Initialized with \d+ worker threads"` (`dist-single` with `"single-thread mode"`). Beyond the engine's checks it plays a first move and checks `Continue` after a reload (a fresh IndexedDB). Every scenario first answers the upload consent with Don't send. East is a dice draw, so no outcome of the first move is assumed (it answers a claim window and clicks again). The clicks are coordinates for a 1280 x 720 window: **when Setup changes, re-check `START_CLICK`, `CONTINUE_CLICK` and `PLATE_REGION`**. `--stats` (a `web-release-stats` page, `docs/web.md`) adds the profiler overlay check. Exit codes as the engine's smoke. `--check` runs the browser-free helpers; `--tile-click 5,5` must exit 1.

## Tile art

Our own art (owner decision: no third-party tile set, no font file). The script is a small software rasterizer with a bitmap font of our own and one function per face; the art *is* the script.

- `python3 tools/make_tiles.py` writes `assets/tiles/tiles.png` and `config/TextureLibrary.xml`. **Run `--check` after every change.** `--preview OUT.png` (outside the repository) writes a contact sheet at four sizes for judging readability.
- Cell = tile id; after the faces, a back and a stack per theme (`BACK_SETS`; `TileBackSet` in `TileAtlas.h`), the ivory sides the same in every set. `CELL_W`, `CELL_H`, `COLUMNS` are the one place of the geometry and must match `src/Mahjong/Table/TileAtlas.h`.
- The white pad (`WHITE_PAD_*`) lies below the classic stack's square: solid opaque white that the table tints for its tile shadows, so a shadow and a face share one texture. The game samples only its inner part (`WhiteRect()` in `TileAtlas.h`, the sprite `Atlas_White`); `--check` holds the pad solid and the rest of that strip empty.
- The patterns are laid out in `ART_FACE` and mapped into the smaller `BODY_FACE` by `art_view`, so a change of the side width moves `ART_SCALE`, not the layouts.
- Every face but the back has a corner index so a tile reads at discard size. Never loosen `index_problems`: shrink the art. The White dragon's index is a hollow frame (a `W` would read as West).

## Emblem art

`python3 tools/make_emblems.py` writes `assets/emblems/emblems.png` (the person, the computer levels, the turn and calling rings). It reuses `Canvas`, the font and the PNG encoder of `make_tiles.py`. **Run `--check` after a change**; `--preview OUT.png` (outside the repository). The cell numbers and `DISC_RADIUS` must match `src/Mahjong/Table/EmblemAtlas.h`. The whole `assets/` folder reaches the build and the web package, so a new asset needs no line elsewhere.

## Icon art

`python3 tools/make_icons.py` writes `assets/icons/icons.png` (`ICON_NAMES`, white on transparent so the scene's `tint` colours an icon). The sprites `Icon_<name>` are in `config/TextureLibrary.xml`, which **`make_tiles.py` writes** (tiles, then `make_icons.sprite_entries()`): after a change of the icons run both scripts. **Run `--check` after a change**; `--preview OUT.png` (outside the repository). The numbers must match the copy in `tests/IconSpritesTest.cpp`; the scene names a sprite by its library name, so there is no C++ header.
