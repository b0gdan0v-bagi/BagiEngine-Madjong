---
paths:
  - ".env.example"
  - ".claude/agents/**/*"
---

# The todo areas of this repository

Read by the skills `todo-loop`, `todo-merge`, `todo-dispatch`, `todo-loop-parallel`, `todo-add`, `todo-db` and by the agents `todo-*`. The skills and agents are one copy in the submodule (`engine/.claude/`), linked here by symlinks; `engine/.claude/skills/todo-loop/SKILL.md`, "Areas and the repository rules", explains the terms below. The engine is developed from this checkout: its entries are worked here, in the `engine/` submodule. Paths are from the game root; the engine has a file of the same name with the same headings.

## Areas

| Area | `<area>` (todo store) | `<R>` (git repository) | `<base>` |
|------|-----------------------|------------------------|----------|
| game | `mahjong` | `.` | `main` |
| engine | `engine` | `engine` | `games/mahjong` (the `branch` of `.gitmodules`) |

`<engine>` is `engine`. The CLI runs from this repository's root as `python3 engine/tools/todo/todo.py <command>` for both areas (an entry knows its area; `list --area mahjong|engine` narrows); `TODO_API_URL` and `TODO_API_TOKEN` come from the git-ignored `.env` of this repository (`.env.example`); the token is this checkout's own, limited to its areas. `engine/tools/todo/todo.py` is the loader of the CLI the service hands out; there is no push and no pull.

**The root** the skills run and claim from is the main checkout (it holds the base branches), or a worker folder `../BagiEngine-Madjong.workers/w<k>` for a loop; the claim records `origin` `BagiEngine-Madjong@<host>`. **The store's docs:** `engine/tools/todo/CLAUDE.md` ("The loader", "Settings", "Commands"; "The data" with Dependency, Inbox and Tags; "Workers" with Queues), and for what it does not hold BagiTodo's `docs/reference/`: `workers.md` ("Features"), `data.md` ("Tags"), `skills.md`.

An engine entry's branch `todo/<id>` is cut in `engine/` from `games/mahjong`; its commits and the merge are in the engine repository, its status is in the store. The game repository only ever changes the pointer of `engine/` (`Shared submodule` below). A game entry that needs engine work waits (skip reason in `Classifier`) until the engine entry for it is merged, or is paired with it while it is in `review`.

## Read first

`CLAUDE.md` of this repository (the game; it comes first for anything about Mahjong) and `engine/CLAUDE.md` (style, DO and DON'T, the engine's contract), the nested `CLAUDE.md` of the touched directories and the matching `.claude/rules/` file of `<R>`; for a new test `tests/CLAUDE.md` (game) or `engine/.claude/rules/tests-module.md` (engine). A test pins a contract or reproduces a bug.

## Build and test (baseline and reviewer)

- **Before a build:** the engine's own submodules are initialized (`git -C engine submodule status`), except `engine/external/emsdk`, which may show `-` (web builds only) and is no failed precondition. In a worker never `git submodule update`.
- **Game build** (`<p>` is `macos-debug`): `cmake --preset <p>` when `build-project.md` "Build" asks for it (for a missing `jinja2`: `export PATH="$PWD/engine/.venv/bin:$PATH"`; never put Homebrew LLVM on `PATH` for it), then `cmake --build --preset <p> --target BagiMahjong MahjongTests MahjongToolsTests` and `ctest --preset <p>`. This build contains the engine as the game uses it. `ctest --preset <p>` takes minutes in Debug: give the call 10 minutes or run it in the background.
- The default preset leaves out the label `extended`, the game's four static checks included: beside `ctest --preset <p>` the developer and the reviewer (both rounds) run the four scripts of `build-project.md` "Includes" from the root.
- A diff under `src/Mahjong/Online/`, `tools/server/`, `tests/rooms_smoke.py`, `tests/MahjongRoomsJudge.h` or the engine's room modules (`engine/src/Modules/Rooms/`, `engine/src/Modules/RoomServer/`, `engine/src/Modules/RoomClient/`) also builds the target `BagiMahjongServer`, else `BagiMahjongRoomSmoke` is skipped. A web build only when a WP names it (`docs/web.md`).
- **Not run by the loop:** `macos-profile` and `MahjongTableAllocTest` (only when the owner asks), the QA entries (`MAHJONG_QA_TESTS` stays off), `<p>-all` (the owner's `alltests`: preset `macos-debug-all`, area `mahjong`), the benchmarks (`/perf`).
- **Engine entry** (`<R>` `engine`): both the game build above and the engine on its own, with the configure step, the targets, the tests and the extra runs of `engine/.claude/rules/todo-project.md`, "Build and test (baseline and reviewer)", run from `engine/` (its submodule command not in a worker). `BagiEngineTests` is no target of the game build. Each build is compared with its own baseline.
- **Baseline** (yes): `python3 engine/CI/scripts/baseline_cache.py get --root <R> --preset <p> --out <file>` (`<R>` is `.` for the game build, `engine` for the engine's own) reuses the one any worker took. On a miss (exit 1) build, run `ctest --preset <p>` into a log, write the failing names to `<file>` as the engine's section describes, and `python3 engine/CI/scripts/baseline_cache.py put --root <R> --preset <p> --file <file>`. The key of the game build is the game commit and the preset only, so it holds only while `engine/` stands at the recorded pointer (`git diff --quiet HEAD` at the root exits 0); otherwise do not use `get`: take the baseline by building (`put` refuses to store it).
- **The reviewer:** the builds, `ctest --preset <p>` and the scripts above, in both rounds. After a merge whose base moved (`todo-merge`): the same for `<R>` of the entry (an engine entry: both builds).
- **The report of a run:** build with the `build` skill (after a branch switch a rebuild is expected), start `build/<p>/bin/BagiMahjong` (the `run` skill).
- LSP is clangd: its diagnostics are a hint (headers that rely on the PCH can show errors the build does not have); the build and the tests decide. The full commands: `build-project.md`.

## Checks of a change

### Both areas

- **Format** before each commit. Tracked files: `PATH=/opt/homebrew/opt/llvm/bin:$PATH python3 engine/CI/scripts/format_sources.py --changed --root <R>` (it skips untracked files). New files, run in `<R>` (`build-project.md` "Format"): `git ls-files --others --exclude-standard -- '<dir>/*.h' '<dir>/*.cpp' | xargs /opt/homebrew/opt/llvm/bin/clang-format -i --style=file`. The `PATH=` prefix on that one command only. Every WP of a plan has the box `- [ ] clang-format`.
- **Includes** changed: `python3 engine/CI/scripts/strip_pch_includes.py --all --root <R> --dir <dir>` on the touched directory (`strip-pch-includes`).
- **Docs:** the nested `CLAUDE.md` of the folder the change is about, within the budget of `python3 engine/CI/scripts/check_doc_budget.py --root <R>`; when your text pushes a file over, cut older detail of that file rather than yours.
- **Comment-only change:** only `*.md` and C-family sources, and `python3 engine/CI/scripts/check_comment_only.py --base <start> --root <R>` exits 0 (the code is the same without the comments). The `comment` kind of a blocking finding is about comments in C-family sources.
- **Writing skill:** `cpp-senior-programmer`.
- **Checklist skill** (the reviewer's flag): `kovalev-review-checklist`; the conductor passes `checklist: available` when `~/.claude/skills/kovalev-review-checklist/SKILL.md` exists, else `unavailable`. If the Skill call does not work from a subagent, read that `SKILL.md` and `patterns.md`. Apply the general points (AI-slop and stale comments, duplication, names and files, braces on every loop and condition, default parameters in virtual functions, performance); skip the MEF-specific ones. Where it disagrees with the `CLAUDE.md` files, the repository wins.

### Game (`<R>` `.`)

- **Includes, types, pool strings and log calls:** the rows "Includes check", "Types check", "Pool strings check" and "Log calls check" of `build-project.md` "Includes" (from the root). They are run as scripts: their ctests `MahjongIncludesCheck`, `MahjongTypesCheck`, `MahjongPoolStringsCheck` and `MahjongLogCalls` are `extended`. A new hit is fixed or marked the way that row allows (types: `//-NoStd: <why>`; pool strings: an allowlist row with a reason), never added to `CI/types_baseline.txt`, which only shrinks; a baseline line the run made obsolete is removed with `--update-baseline` once no new hit is left. For the reviewer a new hit, or a baseline diff that adds a line or raises a count, is blocking; a new `//-NoStd:` or allowlist row without a real reason is a finding.
- **Code points** of the self-review and the review: `CLAUDE.md` "Rules for the code" and the code points of the engine (`engine/.claude/rules/todo-project.md`, "Checks of a change").
- **Content formats** (`config/CLAUDE.md`, "Content version"): an engine format change reaches the game's content only through `python3 engine/tools/migrate/migrate.py .`, never by hand. The game has no migration track of its own: a game entry that renames or removes a reflected game class or field that a config file names changes those files in the same commit.

### Engine (`<R>` `engine`)

- The checks of `engine/.claude/rules/todo-project.md`, "Checks of a change" (types, code points and content formats among them), their scripts run from `engine/`. The engine's types, includes and pool strings ctests are not in its default preset, so the scripts are run: the rows `Check`, `Types check` and `Pool strings check` of `engine/.claude/rules/build-project.md`, "Includes".
- An engine entry never edits the game's content files. After a content version bump the game's `MahjongSceneFilesTest.TheContentFilesAreAtTheVersionOfTheEngine` fails until the tool has run here, and the plan says in "Left for the owner" that the game runs `python3 engine/tools/migrate/migrate.py .` after `Update engine`.

## Shots

On, for both areas, with the game's set: `.claude/rules/qa-project.md`, `## Screenshots` ("Which scenes a node file changes" there). Scene names only from `python3 engine/tools/shots/shots.py scenes` at the checkout root (no output or exit 77: no scene). A change seen only in the engine's editor has no scene here, so no `**Shots:**` line.

- Before: `python3 engine/tools/shots/shots.py capture --label before --out ~/.claude/plans/todo-loop-<plan id>-shots --scenes "<list>"` from the root the loop runs in; after: the same with `--label after`.
- The comparison: `python3 engine/tools/shots/shots.py diff <folder>` writes `<folder>/diff.txt` (a `summary:` line and a line per pair; a pair that is not `unchanged` is changed).
- Exit 0: the folder; exit 1 or 77: unavailable (`shots unavailable: <reason>`, never a stop). Everything is written only into the shots folder outside the repository. The pictures inform, they never gate.

## Changelog and version

On for an entry of the area `engine` (`<R>` `engine`) when `engine/tools/changelog/changelog.py` exists on `games/mahjong` (`todo-merge` looks once); none for `mahjong`. `<changelog>` is `python3 engine/tools/changelog/changelog.py` (`engine/tools/changelog/CLAUDE.md`). A developer never writes a fragment. What `todo-merge` does (the dry check of the generated files, the draft and the forecast, the question, the merge, the commit on `games/mahjong`) is the bullets of the section of the same name in `engine/.claude/rules/todo-project.md`, read with `<engine>` = `<R>` = `engine`; its other paths are under `engine/`.

## Shared submodule

`engine/` is the area `engine` (`<R>` and `<S>` `engine`, base `games/mahjong`).

- The game's clean checks use `--ignore-submodules=all`: `engine` shows as modified while an engine branch is checked out (expected).
- In a worker `engine/` is a worktree of the main checkout's engine module, and `git submodule update` is never run in the game repository.
- A game entry built on an engine entry is paired (`todo-loop`, "Paired"). A game entry whose premise is missing in the engine is `skip: needs engine change`.
- **The pointer:** after the merge of an engine entry `todo-merge` commits it: `<old>` = `git rev-parse HEAD:engine` before `git add engine`, one commit `Update engine: <title> (<version>)` (no version with the changelog off), then `python3 engine/tools/changelog/changelog.py breaking --since <old> --repo engine` into the report. Nothing else but the owner moves the pointer.

## Workers

Parallel loops run in worker folders (`engine/.claude/skills/todo-loop/SKILL.md`, "Parallel workers"; `engine/tools/todo/CLAUDE.md`, "Workers"): `python3 engine/tools/todo/worker.py create 3` in the main checkout makes `../BagiEngine-Madjong.workers/w1` ... `w3`, each with its own `engine/` (a worktree of the main checkout's engine module, so engine branches are shared too) and its own `build/`; `/todo-loop-parallel` (or `python3 engine/tools/todo/worker.py start`) runs `/todo-loop` in all of them as background sessions a minute apart (`worker.py list` shows their state, `worker.py attach <k>` opens one that waits for a permission, `worker.py run <k>` starts a session in a terminal). The main checkout stays the owner's: trying branches and `/todo-merge`. Three suit the owner's machine (14 cores; a full build takes about 17 s there, and `worker.py run` gives each session a share of the cores).

- **Shared files**, which do not count alone when the loop compares busy files: every `CLAUDE.md` (the root one and the nested ones of `src/Mahjong/*/`, `config/`, `tests/`, `tools/`) and `README.md` (the developer keeps its edits to its own lines and within the docs budget of the root `CLAUDE.md`).
- Everything else counts as it is. `src/Mahjong/Components/MahjongTableComponent.cpp`, `src/Mahjong/Components/MahjongHudComponent.cpp` and `tests/MahjongTableTestSupport.h` are where most UI entries meet. The scene is split: `config/SceneConfig.xml` holds the scene attributes and the node references only (it changes only when a node is added, removed or reordered) and each node is a file `config/nodes/Mahjong<Name>.xml`, so two UI entries conflict only when they change the same node file or one of those meeting points; an entry that adds a node also touches `config/SceneConfig.xml` and `tests/MahjongSceneFilesTest.cpp`. A plan's Files section names the node files (`config/nodes/MahjongHud.xml`), not the folder, when the node is known. An entry of `src/Mahjong/Game/` only or of the engine area runs beside them.

## Automatic picking

**Off in this file.** `/todo-loop 1 auto` (`todo-loop`, "Automatic picking") lets a worker whose queue is empty choose its next entry by the classifier, only from the owner's allowlist. It is on only when this section has at least one allowlist line **and** a `Daily cap` line; without either it is off. This file holds no live line (the examples below are code spans), and adding one is the owner's step.

- An allowlist line is `- <area>: <id prefix>, <id prefix>` (`*` = every id of the area); an entry is allowed when its area has a line and its id starts with one of the prefixes. Examples: `- engine: *`, `- mahjong: mahjong-`.
- `Daily cap` (dollars) is mandatory. `Review limit` is optional and only lowers the number of branches waiting in `review` over every area (at most 3, the default). Examples: `- Daily cap: $20`, `- Review limit: 2`.
- Two entries in a row parked by the loop stop the picking until the owner clears the ledger (`~/.claude/todo/auto-pick.json`).
- Before switching it on, the classifier must get the known cases right; none is recorded for this repository yet.

**Stays the owner's, never automatic:** the merge into a base branch, `git push`, licences, product decisions, a change of a public format or protocol the entry does not ask for, anything that goes against the text of an entry.

## Zones nobody edits

The vendored code of the engine: `engine/src/Modules/EABase/`, `dr_libs/`, `fmt/`, `imgui/`, `pugixml/`, `RmlUi/`, `stb/`, `tracy/` (all under `engine/src/Modules/`), and `engine/external/`. Also `.env`. The rest of `engine/` is editable only through an entry of the engine area, in its own branch.

## Classifier

`eligible` is a concrete, bounded piece of game or engine work that can be done and checked without the owner. Extra reasons:

- `owner decision`: the entry names a decision, an open design question, a license or a product choice.
- `owner step`: the work is hosting (`docs/web.md`), a phone, a check on production or a deploy. When an open entry of the area `owner` is that step, name it: `owner step: <owner id>` (the conductor links the entry to it).
- `needs platform`: the work can be checked only on a platform, a device or a browser this machine lacks.
- `needs engine change`: an entry of the **game** area whose work needs a change in `engine/` that no merged or eligible engine entry covers. (An entry of the engine area is never skipped for being in `engine/`.)
- A `deep` level: scoring, the hand model, the computer player, the control protocol, an engine core change.
- Example answer lines: `{"area": "mahjong", "id": "mahjong-layouts", "verdict": "eligible", "size": "M", "level": "normal", "touches": ["config/nodes/MahjongHud.xml", "src/Mahjong/Components/MahjongHudComponent.cpp"], "reason": "one line"}`, `{"area": "mahjong", "id": "mahjong-hints", "verdict": "skip", "size": null, "reason": "needs engine change: it waits for the in-game UI of the engine"}`.

## Build targets

What BagiTodo's page Builds may build on the owner's Mac (the BagiTodo docs, `machines.md`, "Builds": a clean worktree of its own, the first code span of each cell). `Publish` is the command its Publish button runs on a finished build, in a clean worktree at the build's commit with the built file in `TODO_PUBLISH_FILE`: the tested file goes out, never rebuilt. An Artifact `keep:<path>` is a file the machine keeps instead of the store (a web package). Publish refuses a `todo/` branch, another commit than the build's and a commit without a green full test run (it runs or waits for one); a web Publish also refuses a tar that is not the target's build of that commit.

A web row is named as its target of `web/targets.json` (`engine/tools/web/DEPLOY.md`, "A build that is kept", "Publish of a kept build"). Its Build makes the page of the chosen branch's commit, keeps it on the Mac and uploads nothing. Publish sends that tar: `mahjong-editor` to the closed editor page `engine.bagiz.dev/mahjong`, for approved accounts (`ENGINE_SITE_UPLOAD_TOKEN` of the main checkout's `.env`); `mahjong-web` to the public `mahjong.bagiz.dev`, the Railway service `bagi-mahjong` (`railway login` or `RAILWAY_TOKEN`, and a project: `docs/web.md`, "Deploy to Railway"). A web Publish is a deploy: the loop never runs it.

| Target | Repository | Command | Artifact | Publish |
|--------|------------|---------|----------|---------|
| `mahjong-editor` | `.` | `python3.14 engine/tools/web/web_target.py --target mahjong-editor` | `keep:build/web-target/mahjong-editor.tar` | `python3.14 engine/tools/web/web_target.py --target mahjong-editor --publish-file` |
| `mahjong-web` | `.` | `python3.14 engine/tools/web/web_target.py --target mahjong-web` | `keep:build/web-target/mahjong-web.tar` | `python3.14 engine/tools/web/web_target.py --target mahjong-web --publish-file` |
| `mahjong-apk` | `.` | `python3 engine/tools/mobile/apk_target.py --target BagiMahjong --area mahjong --label Mahjong --orientation all` | `build/android-release/apk/BagiMahjong.apk` | `python3 engine/tools/mobile/apk_target.py --target BagiMahjong --publish mahjong-android --publish-file --area mahjong` |

`mahjong-apk` builds the Release APK signed with Mahjong's key and leaves it with BagiTodo. Its Publish button sends that same file, never rebuilt, to the app page `engine.bagiz.dev/mahjong-android` for approved accounts, behind a green full test run. The key (`BAGI_APK_*`) and `ENGINE_SITE_UPLOAD_TOKEN` come from the `.env` of the main checkout. The loop never runs the Publish (`engine/tools/mobile/CLAUDE.md`, "Build targets").
