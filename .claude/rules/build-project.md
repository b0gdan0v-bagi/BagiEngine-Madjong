---
paths:
  - "CMakeLists.txt"
  - "CMakePresets.json"
  - "CMakeUserPresets.json"
  - "**/*.cmake"
---

# Build, format and include facts of this repository

Read by the skills `build`, `clang-format`, `strip-pch-includes`, `alltests` and `artgen`, and for its section "Presets by purpose" by `qa` and `perf` (they read it by path: it is not loaded into every session). The skills are symlinks into `engine/.claude/skills/` (the same text as in the engine repository); what differs between the repositories is here. This file has the same headings and fields as `engine/.claude/rules/build-project.md`, its template. The todo areas are in `todo-project.md`, not here.

## Terms

| Term | Meaning |
|------|---------|
| `<engine>` | `engine`: the folder with `CI/`, `cmake/` and `.venv`, the git submodule of this game. The same term as in `todo-loop` ("Areas and the repository rules"). |
| `<R>` | the repository to build or format. `.` by default (this repository). `engine` only for engine work done from this checkout; then the skills run from `engine/` and read `engine/.claude/rules/build-project.md`, so `<engine>` is `.` there. Every path below is relative to `<R>`. |
| `<product>` | the game executable of `<R>`, from the field `Product`. |
| `<tests>` | the test targets of `<R>`, from the field `Tests`. |
| `<py>` | the Python interpreter that runs `engine/CI/scripts/*.py`, from the field `Python` (below). |
| `<p>` | the preset the skill picked. |

## Build

Fields the `build` skill reads. The presets are the engine's (`CMakePresets.json` includes `engine/CMakePresets.json`); each builds into its own `build/<p>/`.

| Field | Meaning | Value here |
|-------|---------|------------|
| Product | the executable (target name; the file is `build/{Clang\|MSVC}{macOS\|Windows}/<name>[.exe]`) | `BagiMahjong` |
| Tests | the gtest targets; the argument `tests` builds exactly these (`--target <tests>`) | `MahjongTests`, `MahjongToolsTests` |
| Default build | what `cmake --build --preset <p>` with no `--target` builds | every target: `BagiMahjong`, `MahjongTests`, `MahjongToolsTests` and the tools |
| Source paths | the paths of `git status --porcelain -- <paths>` (a configure trigger) and of the `BE_CLASS` / `BE_EVENT` / `BE_REFLECT_FIELD` search | `src tests` |
| Extra configure triggers | cases besides the common ones (below) that need `cmake --preset <p>` | the submodule pointer `engine` moved (`git status --porcelain -- engine`, or `git diff HEAD -- engine`) |
| Extra failure hints | cause and fix for a configure, compile or link failure that is specific to this repository | see "Failure hints" |
| Extra gotchas | facts about the output, the tests or the run that hold only here | see "Gotchas" |
| Test run | what `ctest --preset <p>` runs here and what it needs | see "Tests" |
| Local overrides, editor | where per-machine settings and the IDE setup are described | below, "Local overrides" and "VS Code" |

The common configure triggers (the skill states them; this repository adds the one above): no `build/<p>/CMakeCache.txt`, the argument `configure`, added, deleted, renamed or untracked files under the source paths (sources are globbed without `CONFIGURE_DEPENDS`), a change in `CMakePresets.json`, `CMakeUserPresets.json` or any `*.cmake`, and a changed or new file under the source paths that contains `BE_CLASS`, `BE_EVENT` or `BE_REFLECT_FIELD` (reflection code is generated only at configure time).

### Failure hints

- A missing `engine/external/*` (the submodule is not initialised): `git -C engine submodule update --init`.
- A missing `jinja2` (the reflection generator): run `CI/setup_venv.*` (see "Setup") and configure again; configure takes `engine/.venv` by itself when it exists.
- `glslc not found`: install the Vulkan SDK or set `VULKAN_SDK` in `CMakeUserPresets.json` (see "Local overrides").

### Gotchas

- The engine is another repository: a build never edits `engine/`. A missing engine feature is `needs engine change`, not a patch here.
- Executables land in `build/<preset>/bin/` (`BagiMahjong[.exe]`, `MahjongTests`, `MahjongToolsTests`, `BagiMahjongArena`, `BagiMahjongServer`): every preset has its own, so Debug and Release do not overwrite each other.
- The web presets (`web-release`, `web-release-single-thread`, `-local` ones in worker folders) build `BagiMahjong` only, into `build/<preset>/bin/`; there are no tests, no arena and no control server there. `package.py ... --game BagiMahjong` writes `dist/` (git-ignored). The web-like desktop build and the commands: `docs/web.md`.
- The Android presets (`android-debug`, `android-release`, `android-release-stats`) build `BagiMahjong` only, as `build/<preset>/bin/libBagiMahjong.so`; there are no tests, tools or server there. `engine/tools/mobile/android_apk.py` packs the APK from `build/<preset>/android/BagiMahjong.json`; the steps: `README.md`, "Android".
- `BagiMahjong` opens a window, so it is never started to check a build (to launch it use the `run` skill). The test executables open none.

### Tests

`be_add_game_tests` registers each of the two gtest executables as the entries `<exe>.Shard<k>`: each shard runs many cases in one process (`engine/.claude/rules/tests-module.md`, "Rules"). `MahjongTests` tests what ships, `MahjongToolsTests` the rest (`tests/CLAUDE.md` says what goes where); a `ctest` run needs both built, else the shards of the missing one fail as "Not Run". The test presets are the engine's (`<p>-apk` is this repository's, in `CMakePresets.json`) and pick the entries by label:

| Preset | Entries |
|--------|---------|
| `<p>` | all but label `extended`: `unit` (the shards of both, `MahjongCollectLogs`, `MahjongTune`) and `smoke` (`BagiMahjongControlSmoke`, `BagiMahjongCookVerify`, `BagiMahjongRoomSmoke`, `BagiMahjongThirdPartyNotices`). Some carry the second label `tools` (what does not ship is tested there): the shards of `MahjongToolsTests`, `MahjongCollectLogs`, `MahjongTune`, `BagiMahjongControlSmoke` |
| `<p>-apk` | the tests of what ships, for the desktop debug presets: `<p>` without `tools` and `scenario`. `alltests` and the APK publish gate take it only with the engine entry `alltests-apk-suite`. With `ENGINE_TESTS_PER_CASE=ON` the tool cases carry no label, so they run too |
| `<p>-all` | every entry: also `extended` (`MahjongTypesCheck`, `MahjongIncludesCheck`, `MahjongPoolStringsCheck`, `MahjongLogCalls`, the engine's room server tests) |
| `<p>-fast` | `<p>` without `smoke` and `scenario`: the `unit` entries |
| `<p>-smoke` | label `smoke` only, the `extended` one included (the engine's `BagiRoomServerSmoke`) |
| `<p>-scenarios` | label `scenario` only; with the QA entries off there is none and the preset fails |

`MahjongQaChecks` (`unit`, `tools`) and the scenario entries exist only with `MAHJONG_QA_TESTS`.

One case alone, from `build/<p>` (the data paths of the tests are relative to it), in the executable that holds its file: `bin/MahjongTests --gtest_filter=Suite.Case` or `bin/MahjongToolsTests --gtest_filter=Suite.Case` (the other one runs no case and passes). A leak between cases shows in the whole binary in one process, `bin/<exe> --gtest_shuffle --gtest_repeat=3` (long in Debug: run it in the background).

`BagiMahjongControlSmoke` (`be_add_game_control_tests(BagiMahjong SCRIPT tests/control_smoke.py)` in `CMakeLists.txt`) starts `BagiMahjong --headless --control` (no window) on a free port, once on the real clock and once with `--manual-clock`, and plays over WebSocket. On the real clock every request takes a frame (slow in Debug in the headless software renderer), so that run plays a short scenario (the state push, a `step`, the pages of the rules opened and closed by clicks, a screenshot); everything else, a whole hand and the turning of those pages included, runs on the manual clock, where a request without a `step` draws nothing. In the parallel `ctest --preset <p>` it takes about 90 to 95 s in Debug on a loaded Mac (about 60 s by hand). `CMakeLists.txt` gives it a `TIMEOUT` of its own, 150 s instead of the engine's 120 s, since several worker folders building and testing at once slow every frame: a check added to the real clock is paid in frames. It does not build the executable: `cmake --build --preset <p> --target BagiMahjong MahjongTests MahjongToolsTests` first (a missing `BagiMahjong` is a skip, exit code 77). It runs by hand as `BAGI_ENGINE_DIR=engine python3 tests/control_smoke.py --exe build/macos-debug/bin/BagiMahjong`.

`BagiMahjongCookVerify` (`be_add_game_cook_test(BagiMahjong)` in `CMakeLists.txt`) runs `BagiMahjong` with `--cook-verify` and no window, cooking into `build/<p>/cook-verify/BagiMahjong` (`config/CLAUDE.md`, "The release cook"); it does not build the executable either, and a missing one is a skip.

**Sanitizers** (`engine/cmake/CLAUDE.md`, "Sanitizers and fuzzing"). `macos-asan` builds the game and the engine with AddressSanitizer and UBSan; a report stops the process, so it fails its test. By explicit name or for a QA request only:

```bash
cmake --preset macos-asan
cmake --build --preset macos-asan --target BagiMahjong MahjongTests MahjongToolsTests   # a full build of its own
ctest --preset macos-asan-fast                                           # macos-asan adds the smoke tests
```

On Windows the preset is `windows-clang-asan`, configured and built through `python engine/CI/scripts/vs_env.py cmake ...`. The test presets set the runtime options; an executable started by hand needs the same ones (the engine's `.claude/rules/build-project.md`, "Tests", paragraph "Sanitizers").

**Thread sanitizer** (`engine/cmake/CLAUDE.md`, "Sanitizers and fuzzing"). `macos-tsan` builds the game, the tools and the engine with ThreadSanitizer. A report does not stop the process, which ends with an error, so a test fails even when every case passes: look for `WARNING: ThreadSanitizer` in `build/macos-tsan/Testing/Temporary/LastTest.log`. By explicit name or for a QA request only:

```bash
cmake --preset macos-tsan
cmake --build --preset macos-tsan       # every target, a full build of its own
ctest --preset macos-tsan-fast          # macos-tsan adds the smoke tests
# one case by hand; MahjongToolsTests, BagiMahjongArena and BagiMahjongCharts take the same variable
cd build/macos-tsan && TSAN_OPTIONS="suppressions='$(cd ../.. && pwd)/engine/cmake/sanitizers/tsan.supp'" bin/MahjongTests --gtest_filter=Suite.Case
```

The test presets set `TSAN_OPTIONS` themselves. The only suppressions are the engine's `tsan.supp`, under the rules in its header (a new line is engine work); the game has none of its own.

**Coverage** (`engine/cmake/CLAUDE.md`, "Coverage"). `macos-coverage` builds the game and the engine with Clang's source-based coverage. By explicit name or for a coverage request only:

```bash
cmake --preset macos-coverage
cmake --build --preset macos-coverage --target MahjongTests MahjongToolsTests   # a full build of its own
python3 engine/CI/scripts/coverage_report.py --root . --reset                # delete the profiles of earlier runs
ctest --preset macos-coverage-fast                                           # macos-coverage adds the smoke tests: build their executables too
python3 engine/CI/scripts/coverage_report.py --root . --ignore '/engine/'    # the game's own sources
```

The script prints where it wrote `summary.txt` and `html/index.html` (under the system temp folder; `--out` names another folder, outside every git work tree). The report takes every instrumented process that ran and exited since the reset, one started by hand too. Its limits (a crashed or killed process leaves no profile among them): the engine's `.claude/rules/build-project.md`, "Tests", paragraph "Coverage".

### Local overrides

`CMakeUserPresets.json` (git-ignored) holds per-machine settings. It may inherit from the shared presets, but it needs its own build preset to appear in CMake Tools:

```json
{
    "version": 6,
    "configurePresets": [
        {
            "name": "macos-debug-local",
            "inherits": "macos-debug",
            "cacheVariables": {
                "VULKAN_SDK": "/Users/me/VulkanSDK/1.4.363.0/macOS"
            }
        }
    ],
    "buildPresets": [
        {
            "name": "macos-debug-local",
            "inherits": "macos-debug",
            "configurePreset": "macos-debug-local"
        }
    ]
}
```

`VULKAN_SDK` is only needed when `glslc` is not on PATH. ccache needs no preset: the build uses it by itself when it is installed (`ENGINE_CCACHE`, `engine/cmake/BagiCompilerCache.cmake`; `-DENGINE_CCACHE=OFF` switches it off). To share hits between checkouts (the main one and the worker folders), set `ENGINE_CCACHE_BASE_DIR` to a folder that holds all of them; paths in `__FILE__`, diagnostics and debug info then become relative to the build folder. `.claude/settings.local.json` is git-ignored and per machine too.

### VS Code

For explaining to the user. The workspace is `CI/BagiMahjong.code-workspace`: CMake Tools on the engine's presets (`cmake.useCMakePresets: always`), CodeLLDB / MSVC launch configurations and build tasks.

- **CMake: Select Configure Preset** and **CMake: Select Build Preset** pick the preset (also in the status bar).
- **CMake: Configure** / **CMake: Delete Cache and Reconfigure** are the configure step of the `build` skill. **Build** (F7) is the build step.
- F5 runs a debug configuration and builds first.

## Presets by purpose

Read by the skills `build`, `qa` and `perf` when a request names what the build is for and not a preset. `none`: no preset for this OS. The commands of the three diagnostic rows are in "Tests", the paragraphs "Sanitizers", "Thread sanitizer" and "Coverage".

| Row | Purpose | When it is used | Value here, macOS | Value here, Windows |
|-----|---------|-----------------|-------------------|---------------------|
| everyday | build, test and play a change | no purpose is named: the `build` skill's default, the loop, the reviewer, `/qa` (the unattended `/qa-loop` takes the `Loop preset` of `qa-project.md`) | `macos-debug` | `windows-clang-debug` |
| release measure | numbers that are kept and compared | `/perf` (the field `preset` of `perf-project.md`), arena numbers | `macos-release` | `windows-clang-release` |
| profile | where the time and the allocations go (a trace, the profiler) | a profile build, `/perf-investigate` (the field `profilePreset`); the allocation test only when the owner asks | `macos-profile` | `windows-clang-profile-editor` |
| sanitizer | memory errors and undefined behaviour | "under the sanitizers", AddressSanitizer, UBSan | `macos-asan` | `windows-clang-asan` |
| threads | data races | "under the thread sanitizer", a race | `macos-tsan` | none |
| coverage | which code the tests or a session ran | "coverage" | `macos-coverage` | none |

## Full test run (`alltests`)

Run **only on the owner's command**. For the `alltests` skill: preset `macos-debug` (the tests run with `macos-debug-all`, a test preset of the included engine presets), area `mahjong`, base `main`.

```bash
python3 engine/tools/alltests/alltests.py --repo . --base main --preset macos-debug --area mahjong
```

- `--dry-run` still builds and runs every test; it only writes neither the todo store nor the results file.
- `macos-debug-all` adds to the default run the label `extended`: the game's `MahjongTypesCheck`, `MahjongIncludesCheck`, `MahjongPoolStringsCheck` and `MahjongLogCalls`, and the engine's room server tests `BagiRoomServerSmoke` and `BagiRoomServerHostile`.
- The QA entries stay off: the script configures without `-DMAHJONG_QA_TESTS=ON`.
- The work folder, the exit codes and the entries it files: `engine/tools/alltests/CLAUDE.md`.

## Art generation (`artgen`)

For the `artgen` skill:

| Field | Value here |
|-------|------------|
| Preset | `macos-debug` (a Debug build has the editor) |
| Executable | `build/macos-debug/bin/BagiMahjong`, started with `BAGI_MAHJONG_SAVE_DIR=` set empty |
| Game root | the repository root |
| Presets | `artgen/presets/<name>.json`; none yet, so the engine's starters apply |
| Variants and sets | `artgen/out/` (git-ignored) |

- **No image Accept in this game** (`artgen_accept` of an image, `artgen_accept_set` of an image set): show the variants and say why. The engine would write `assets/artgen/<sprite>.png`, its `.artgen.json` and a sprite into `config/TextureLibrary.xml`, but here `tools/make_tiles.py` generates that file whole: an added sprite makes `make_tiles.py --check` and `make_icons.py --check` fail, and the next run of `make_tiles.py` drops it. This holds until the generator keeps such sprites.
- **Sounds** are accepted as `assets/artgen/<name>.wav`. The game plays no sound yet (entry `mahjong-sounds`), so only when the person asks.
- `engine/tools/artgen/headless_check.py` needs `--game-root .` here.

## Format

Fields the `clang-format` skill reads (the `strip-pch-includes` skill uses `Python` and `Format scope` too).

| Field | Meaning | Value here |
|-------|---------|------------|
| Python | the interpreter `<py>`. The two scripts use only the standard library, so no venv is needed; `uv run python` also works. A repository may name its venv interpreter instead | `python3` (Windows: `engine\.venv\Scripts\python`) |
| `<engine>` and `<R>` | the values of the two terms for the default run | `engine` and `.` (so `engine/CI/scripts/...` and `--root .`) |
| Format scope | the folders `--all` covers (also for `strip-pch-includes`) | `src/`, `config/`, `tests/` (`--all` covers `tests/` here) |
| Ignore file | the `.clang-format-ignore` in the root of `<R>`: required, one path or prefix per line, `#` comments, not merged with a default | the game's own: `engine/`, `build/`, `.venv/` |
| `--root` | never left out where it matters | **required**: without `--root .` the scripts format the engine |
| Setup | the script that makes a checkout ready | `CI/setup_venv.sh`, `.ps1`, `.bat`, see "Setup" |

The commands, written with the values of this game (run from the repository root):

```bash
python3 engine/CI/scripts/format_sources.py --changed --root .
python3 engine/CI/scripts/format_sources.py --all --root .
```

For engine work done from this checkout (`<R>` = `engine`), run the engine's commands from `engine/` with the rules file of `engine/`.

`clang-format` lookup (the script prints the binary and the version it chose): `PATH`, `LIBCLANG_PATH`, `.venv` of `<R>` and of the engine, then on macOS Homebrew LLVM (keg-only, not on `PATH`) and Xcode. `--changed` skips untracked files (it reads `git diff --name-only HEAD`), so a new file is formatted by a direct call with `--style=file` (the `clang-format` skill shows the line). Homebrew LLVM goes on `PATH` for that one command only, never for `cmake --preset`. The todo-developer agent (step 5) uses the same commands.

## Strip PCH includes

Fields the `strip-pch-includes` skill reads (it shares `Python`, `Format scope` and the ignore file with "Format").

| Field | Meaning | Value here |
|-------|---------|------------|
| PCH | the header whose includes are dropped from sources; always the engine's, relative to `<engine>` | `engine/src/Modules/BECore/pch.h` (the script's default) |
| Strip example dir | a bounded folder of `<R>` for the dry run and the first real pass | `src/Mahjong/Game` |
| After a pass | what to build and run to validate the scope | `cmake --build --preset <p>` (the `build` skill), then build and run `MahjongTests` and `MahjongToolsTests` (`ctest --preset <p>`) |

The commands, written with the values of this game:

```bash
python3 engine/CI/scripts/strip_pch_includes.py --dry-run --changed --root .
python3 engine/CI/scripts/strip_pch_includes.py --dry-run --all --root . --dir src/Mahjong/Game
python3 engine/CI/scripts/strip_pch_includes.py --all --root . --dir src/Mahjong/Game
```

`--root .` is never left out: without it the script strips the engine's sources. The order stays: dry run, a bounded folder, the build and the tests, then a wider scope.

## Includes

The engine's rules for includes and types hold here. The four ctests below are `extended` ("Tests"), so everyday work runs the scripts. `#include "..."` only for a `.cpp` / `.mm` including its own header; everything else is `<...>` from an include root: `<Mahjong/...>` from `src/`, a test helper as `<tests/HandTestSupport.h>`. The checks this game runs:

| Field | Value here |
|-------|------------|
| Includes check | `python3 engine/CI/scripts/check_includes.py --root .`; ctest `MahjongIncludesCheck` |
| Types check | `python3 engine/CI/scripts/check_types.py --root . --baseline CI/types_baseline.txt`; ctest `MahjongTypesCheck`. Raw `std::` / `eastl::` types and allocating calls (the rule table is at the head of the script); a real boundary says `//-NoStd: <why>`. The baseline lists the hits other entries own and only shrinks: a new hit is fixed or marked, never added with `--update-baseline`; `--allow <folder>:<rule>[,<rule>]` allows rules in a folder |
| Pool strings check | `python3 engine/CI/scripts/check_pool_strings.py --root . --allowlist CI/pool_strings_allowlist.txt`; ctest `MahjongPoolStringsCheck`. A text known in code is a named `_intern` constant (`struct Ids` of the `.cpp`, a shared header for a text of two files); an allowlist row carries a reason and a row that matches nothing fails |
| Log calls check | `cmake -P CI/check_log_calls.cmake`; ctest `MahjongLogCalls`. Log with `LOG_X("... {}", args)`, never `LOG_X(Format(...))` or a `_format` literal (`src`, `tests`, `tools`). The fix: `python3 engine/tools/codemod/codemod.py --root <folder> --family log` on the named folder (a blocking line it lists is edited by hand), then a build |

## Setup

`CI/setup_venv.sh` (macOS, Linux), `CI/setup_venv.ps1` and `CI/setup_venv.bat` (Windows) make a checkout ready, in this order:

1. `engine/` is fetched (`git submodule update --init --recursive engine`) when the engine's script is missing.
2. `engine/CI/setup_venv.*` runs with the same arguments (its steps: `engine/.claude/rules/build-project.md`, "Setup").
3. The game's `requirements.txt` (none today) goes into `engine/.venv`, with `uv pip` when `uv` is installed, else with the venv's `pip`.

`--no-login` (the `.ps1` also takes `-NoLogin`) skips the todo sign-in offer; a `TODO_API_URL` line in the game root's `.env` counts as signed in. The game has no double-click entry of its own: `!start.command` and `!start.cmd` in `engine/` wrap the engine repository's own script.
