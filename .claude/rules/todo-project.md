---
paths:
  - ".env.example"
  - ".claude/agents/**/*"
---

# The todo areas of this repository

For the `todo-*` skills and agents (terms: `todo-loop`, "Areas and the repository rules"). Paths from the game root. "The engine's file" is `engine/.claude/rules/todo-project.md` (same headings).

## Areas

| Area | `<area>` (todo store) | `<R>` (git repository) | `<base>` |
|------|-----------------------|------------------------|----------|
| app | `mahjong` | `.` | `main` |
| engine | `engine` | `engine` | `mahjong/<user>/<pc>` (the app branch of the engine; `python3 engine/tools/todo/worker.py names`) |

`<engine>` is `engine`: `python3 engine/tools/todo/todo.py <command>` from this root for both areas; `TODO_API_URL`, `TODO_API_TOKEN` (this checkout's own) from the git-ignored `.env` (`.env.example`). No push, no pull of the store (git pushes are the owner's: `engine-and-todo.md`).

**The root:** the main checkout (holds the base branches), or a worker `../BagiEngine-Madjong.workers/w<k>`; claim `origin` `BagiEngine-Madjong@<host>`. **The store's docs:** `engine/tools/todo/CLAUDE.md` ("The loader", "Settings", "Commands", "The data", "Workers"); BagiTodo's `docs/reference/` `workers.md`, `data.md`, `skills.md`. An engine branch `todo/<user>/<pc>/<id>` is cut in `engine/` from the app branch.

## Read first

`CLAUDE.md` (the game; first for anything about Mahjong), `engine/CLAUDE.md`, the nested `CLAUDE.md` of the touched directories and the matching `.claude/rules/` file of `<R>`; for a new test `tests/CLAUDE.md` (game) or `engine/.claude/rules/tests-module.md` (engine).

## Build and test (baseline and reviewer)

- **Before a build:** `git -C engine submodule status` initialized (`engine/external/emsdk` may show `-`). In a worker never `git submodule update`.
- **Game build** (`<p>` = `macos-debug`): `python3 engine/tools/runlog/runlog.py build --preset <p> [--configure] --target BagiMahjong MahjongTests MahjongToolsTests` (`--configure` when `build-project.md` "Build" asks; missing `jinja2`: `export PATH="$PWD/engine/.venv/bin:$PATH"`, no Homebrew LLVM on `PATH`), `python3 engine/tools/runlog/runlog.py test --preset <p>` (10-minute timeout or background), and the four scripts of `build-project.md` "Includes" (label `extended` is not in the preset).
- A diff under `src/Mahjong/Online/`, `tools/server/`, `tests/rooms_smoke.py`, `tests/MahjongRoomsJudge.h` or `engine/src/Modules/{Rooms,RoomServer,RoomClient}/` also builds `BagiMahjongServer` (else `BagiMahjongRoomSmoke` skips). A web build only when a WP names it.
- **Not run by the loop:** `macos-profile` / `MahjongTableAllocTest`, QA entries (`MAHJONG_QA_TESTS` off), `<p>-all` (the owner's `alltests`: `macos-debug-all`, area `mahjong`), `/perf`.
- **Recorded runs:** `runlog.py` is cmake's and ctest's own command, output and exit code, and records the run in the store (`engine/tools/runlog/CLAUDE.md`; it never fails or waits), so the game's slow targets, cache misses and flaky tests show in `todo.py runs report slowest|flaky|failures --repo BagiEngine-Madjong`. Every build and `ctest` of this section goes through it.
- **Engine entry:** the game build and the engine's own (the engine's file, same section: `python3 tools/runlog/runlog.py`), run from `engine/`; `BagiEngineTests` is not a game target. Each build has its own baseline.
- **Baseline** (yes): `python3 engine/CI/scripts/baseline_cache.py get --root <R> --preset <p> --out <file>` (`<R>` `.` or `engine`); on a miss (exit 1) build, `ctest` into a log, the failing names into `<file>` (the engine's file), `python3 engine/CI/scripts/baseline_cache.py put --root <R> --preset <p> --file <file>`. The game key ignores `engine/`: `get` only while `git diff --quiet HEAD` exits 0 at the root, else build it (`put` refuses).
- **Targeted tests (a `quick` run):** no full `ctest`. For C++ build the one test executable that covers the change (`MahjongTests` what ships, `MahjongToolsTests` the tools: `tests/CLAUDE.md`) and run its suites from `build/<p>`: `bin/<exe> --gtest_filter='<Suite>*'`. For a Python tool its own test file, `python3 tests/<tool>_test.py` (needs no build). For docs and rules only, the doc checks of "Checks of a change".
- **The reviewer:** all of the above, both rounds, and again for the entry's `<R>` after a merge whose base moved. **Report of a run:** the `build` skill, then `build/<p>/bin/BagiMahjong` (`run`).

## Checks of a change

### Both areas

- **Format** before each commit: `PATH=/opt/homebrew/opt/llvm/bin:$PATH python3 engine/CI/scripts/format_sources.py --changed --root <R>`; new files, in `<R>`: `git ls-files --others --exclude-standard -- '<dir>/*.h' '<dir>/*.cpp' | xargs /opt/homebrew/opt/llvm/bin/clang-format -i --style=file`. Every WP has `- [ ] clang-format`.
- **Includes:** `python3 engine/CI/scripts/strip_pch_includes.py --all --root <R> --dir <dir>`.
- **Docs:** the folder's nested `CLAUDE.md`, within `python3 engine/CI/scripts/check_doc_budget.py --root <R>` (cut older detail, not yours).
- **Comment-only change:** only `*.md` and C-family sources, and `python3 engine/CI/scripts/check_comment_only.py --base <start> --root <R>` exits 0; the finding kind `comment` is about C-family comments.
- **Writing skill:** `cpp-senior-programmer`. **Checklist skill:** `kovalev-review-checklist`, `checklist: available` when `~/.claude/skills/kovalev-review-checklist/SKILL.md` exists, else `unavailable` (without Skill read it and `patterns.md`); general points only, not MEF; `CLAUDE.md` wins.

### Game (`<R>` `.`)

- **Includes, types, pool strings, log calls:** the four script rows of `build-project.md` "Includes" (ctests `MahjongIncludesCheck`, `MahjongTypesCheck`, `MahjongPoolStringsCheck`, `MahjongLogCalls` are `extended`). A new hit is fixed or marked (`//-NoStd: <why>`, an allowlist row with a reason), never added to `CI/types_baseline.txt` (`--update-baseline` drops obsolete lines). Reviewer: a new hit or a raised baseline is blocking; a marker without a real reason is a finding.
- **Code points:** `CLAUDE.md` "Rules for the code" and the engine's file, "Checks of a change".
- **Content formats** (`config/CLAUDE.md`, "Content version"): engine format changes reach the game only via `python3 engine/tools/migrate/migrate.py .`; renaming a reflected game class or field changes its config files in the same commit.

### Engine (`<R>` `engine`)

- The engine's file, "Checks of a change", run from `engine/` (rows `Check`, `Types check`, `Pool strings check` of `engine/.claude/rules/build-project.md`, "Includes").
- Never edits the game's content files; after a content version bump the plan's "Left for the owner" says to run `python3 engine/tools/migrate/migrate.py .` after `Update engine`.

## Build folders

`python3 engine/CI/scripts/prune_build_presets.py --root <R>`, once with `--root .` and once with `--root engine`: removes the CMake folders `build/<preset>` besides the default preset of the OS. A folder Ninja is using or has just written stays (`busy`, still exit 0); exit 1 names the folder it could not remove. Never in the owner's own checkout (`engine/.claude/rules/build-project.md`, "Build folders of a worker").

## Shots

On, for both areas, with the game's set: `.claude/rules/qa-project.md`, `## Screenshots`. Scene names only from `python3 engine/tools/shots/shots.py scenes` at the checkout root (no output or exit 77: no scene).

- Before: `python3 engine/tools/shots/shots.py capture --label before --out ~/.claude/plans/todo-loop-<plan id>-shots --scenes "<list>"` from the loop's root; after: the same with `--label after`.
- Compare: `python3 engine/tools/shots/shots.py diff <folder>` writes `<folder>/diff.txt` (a `summary:` line, a line per pair; not `unchanged` = changed).
- Exit 0: the folder; exit 1 or 77: `shots unavailable: <reason>`, never a stop. Pictures inform, never gate.

## Changelog and version

On for an entry of the area `engine` when `engine/tools/changelog/changelog.py` exists on the app branch (`todo-merge` looks once); none for `mahjong`. `<changelog>` is `python3 engine/tools/changelog/changelog.py`. A developer never writes a fragment. `todo-merge` follows the same section of the engine's file with `<engine>` = `<R>` = `engine`.

## Shared submodule

`engine/` is the area `engine` (`<R>` and `<S>` `engine`, base the app branch).

- The game's clean checks use `--ignore-submodules=all`; workers: `Workers`.
- A game entry built on an engine entry is paired (`todo-loop`, "Paired"); one whose premise is missing in the engine is `skip: needs engine change`.
- **The pointer:** after an engine merge `todo-merge` takes `<old>` = `git rev-parse HEAD:engine` before `git add engine`, makes one commit `Update engine: <title> (<version>)` (no version with the changelog off), then puts `python3 engine/tools/changelog/changelog.py breaking --since <old> --repo engine` into the report.

## Workers

3 workers: `python3 engine/tools/todo/worker.py create 3` in the main checkout makes `../BagiEngine-Madjong.workers/w1` ... `w3`, each with its own `build/` and `engine/` (a worktree of the main checkout's engine module). The main checkout stays the owner's.

- **Shared files** (not busy alone): every `CLAUDE.md` (root and nested: `src/Mahjong/*/`, `config/`, `tests/`, `tools/`) and `README.md`; the developer keeps to its own lines.
- The rest counts. UI entries meet in `src/Mahjong/Components/MahjongTableComponent.cpp`, `src/Mahjong/Components/MahjongHudComponent.cpp`, `tests/MahjongTableTestSupport.h`. A scene node is `config/nodes/Mahjong<Name>.xml` (name the file, not the folder, in a plan's Files); adding, removing or reordering one also touches `config/SceneConfig.xml` and `tests/MahjongSceneFilesTest.cpp`.

## Automatic picking

**Off in this file:** no live allowlist line and no `Daily cap` line (examples are code spans); adding them is the owner's step. Rules: `todo-loop`, "Automatic picking", and the engine's file.

- Allowlist `- <area>: <id prefix>, <id prefix>` (`*` = all). Examples: `- engine: *`, `- mahjong: mahjong-`.
- `Daily cap` (dollars) mandatory, `Review limit` optional (at most 3). Examples: `- Daily cap: $20`, `- Review limit: 2`.
- Two parked entries in a row stop it until the owner deletes `auto-pick.json` of the folder `python3 engine/tools/todo/worker.py state` prints. No classifier cases recorded here yet.

**Stays the owner's, never automatic:** the merge into a base branch, `git push`, licences, product decisions, a change of a public format or protocol the entry does not ask for, anything that goes against the text of an entry.

## Zones nobody edits

The vendored code of the engine: `engine/src/Modules/EABase/`, `dr_libs/`, `fmt/`, `imgui/`, `pugixml/`, `RmlUi/`, `stb/`, `tracy/` (all under `engine/src/Modules/`), and `engine/external/`. Also `.env`. The rest of `engine/` only through an engine-area entry, in its own branch.

## Classifier

`eligible` is a concrete, bounded piece of game or engine work that can be done and checked without the owner. Extra reasons:

- `owner decision`: the entry names a decision, an open design question, a license or a product choice.
- `owner step`: hosting, a phone, a production check or a deploy; name an open `owner` entry for it: `owner step: <owner id>`.
- `needs platform`: checkable only on a platform, device or browser this machine lacks.
- `needs engine change`: a **game** entry needing an `engine/` change that no merged or eligible engine entry covers (never for an engine entry).
- A `deep` level: scoring, the hand model, the computer player, the control protocol, an engine core change.
- Example answer lines: `{"area": "mahjong", "id": "mahjong-layouts", "verdict": "eligible", "size": "M", "level": "normal", "pipeline": "standard", "touches": ["config/nodes/MahjongHud.xml", "src/Mahjong/Components/MahjongHudComponent.cpp"], "reason": "one line"}`, `{"area": "mahjong", "id": "mahjong-hints", "verdict": "skip", "size": null, "reason": "needs engine change: it waits for the in-game UI of the engine"}`.
