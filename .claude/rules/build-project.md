---
paths:
  - "CMakeLists.txt"
  - "CMakePresets.json"
  - "CMakeUserPresets.json"
  - "**/*.cmake"
---

# Build, format and include facts of this repository

Read by path by the skills `build`, `clang-format`, `strip-pch-includes`, `alltests`, `artgen` (and "Presets by purpose" by `qa`, `perf`); same headings and fields as its template `engine/.claude/rules/build-project.md`.

## Terms

| Term | Meaning |
|------|---------|
| `<engine>` | `engine`: the submodule with `CI/`, `cmake/` and `.venv`. |
| `<R>` | the repository to build or format: `.` by default; `engine` only for engine work from this checkout, then run from `engine/` with `engine/.claude/rules/build-project.md` (there `<engine>` is `.`). Paths below are relative to `<R>`. |
| `<product>`, `<tests>`, `<py>` | the fields `Product`, `Tests` and `Python` below. |
| `<p>` | the preset the skill picked. |

## Build

The presets are the engine's (`CMakePresets.json` includes `engine/CMakePresets.json`); each builds into its own `build/<p>/`.

| Field | Meaning | Value here |
|-------|---------|------------|
| Product | the executable | `BagiMahjong` |
| Tests | the gtest targets (`--target <tests>`) | `MahjongTests`, `MahjongToolsTests` |
| Default build | no `--target` | every target, the tools included, but the two of the compiled arena (`docs/arena-native.md`) |
| Source paths | configure-trigger and reflection search paths | `src tests` |
| Extra configure triggers | besides the skill's common ones | the submodule pointer `engine` moved (`git status --porcelain -- engine`, or `git diff HEAD -- engine`) |
| Extra failure hints | | see "Failure hints" |
| Extra gotchas | | see "Gotchas" |
| Test run | | see "Tests" |

### Failure hints

- Missing `engine/external/*`: `git -C engine submodule update --init`.
- Missing `jinja2`: run `CI/setup_venv.*` ("Setup"), configure again.
- `glslc not found`: install the Vulkan SDK or set `VULKAN_SDK` in `CMakeUserPresets.json` ("Local overrides").

### Gotchas

- A build never edits `engine/` (another repository): a missing engine feature is `needs engine change`, not a patch here.
- The web presets (`web-release`, `web-release-single-thread`; a worker folder uses the same ones: the SDK is the machine's) and the Android presets (`android-debug`, `android-release`, `android-release-stats`; output `libBagiMahjong.so`) build `BagiMahjong` only: no tests, tools, arena or server. Web: `docs/web.md`; APK: `README.md`, "Android".
- `BagiMahjong` opens a window: never start it to check a build (the `run` skill launches it). The test executables open none.

### Tests

Each gtest executable runs as shards `<exe>.Shard<k>`; `MahjongTests` tests what ships, `MahjongToolsTests` the rest (`tests/CLAUDE.md`). A `ctest` run needs **both** built, else the missing one's shards fail as "Not Run". Test presets (by label; `<p>-apk` is this repository's):

| Preset | Entries |
|--------|---------|
| `<p>` | all but `extended`: `unit` and `smoke`; what does not ship also carries `tools` |
| `<p>-apk` | `<p>` without `tools` and `scenario` (desktop debug). With `ENGINE_TESTS_PER_CASE=ON` tool cases carry no label and run too |
| `<p>-all` | every entry, `extended` too (the four checks of "Includes", the engine's room server tests) |
| `<p>-fast` | the `unit` entries |
| `<p>-smoke` | label `smoke` only |
| `<p>-scenarios` | label `scenario` only; fails when the QA entries are off (`MAHJONG_QA_TESTS`, which also adds `MahjongQaChecks`) |

One case, from `build/<p>` (test data paths are relative): `bin/MahjongTests --gtest_filter=Suite.Case` (or `bin/MahjongToolsTests`; the one without the case passes empty). A leak between cases: `bin/<exe> --gtest_shuffle --gtest_repeat=3` (slow in Debug: background).

`BagiMahjongControlSmoke` (`tests/control_smoke.py`) plays `BagiMahjong --headless --control`, briefly on the real clock, the rest on `--manual-clock`: a check added to the real-clock run is paid in frames (its `TIMEOUT` is already raised for parallel workers). `BagiMahjongTutorialSmoke` (`tests/tutorial_smoke.py`) plays the tutorial through the same API. `BagiMahjongCookVerify` runs `--cook-verify` (`config/CLAUDE.md`, "The release cook"). None builds the executable: build `--target BagiMahjong MahjongTests MahjongToolsTests` first (missing: skip, exit 77). By hand: `BAGI_ENGINE_DIR=engine python3 tests/control_smoke.py --exe build/macos-debug/bin/BagiMahjong`.

**Sanitizers** (`engine/cmake/CLAUDE.md`, "Sanitizers and fuzzing"). `macos-asan`: ASan + UBSan; a report fails the test. By explicit name or for a QA request only; a full build of its own:

```bash
cmake --preset macos-asan
cmake --build --preset macos-asan --target BagiMahjong MahjongTests MahjongToolsTests
ctest --preset macos-asan-fast                                           # macos-asan adds the smoke tests
```

Windows: `windows-clang-asan`. By hand: the runtime options of the engine's `.claude/rules/build-project.md`, "Tests", paragraph "Sanitizers".

**Thread sanitizer** (same engine section). `macos-tsan`. A report does not stop the process, so a test can fail with every case passed: grep `WARNING: ThreadSanitizer` in `build/macos-tsan/Testing/Temporary/LastTest.log`. By explicit name or for a QA request only:

```bash
cmake --preset macos-tsan
cmake --build --preset macos-tsan       # every target, a full build of its own
ctest --preset macos-tsan-fast          # macos-tsan adds the smoke tests
# one case by hand; MahjongToolsTests, BagiMahjongArena and BagiMahjongCharts take the same variable
cd build/macos-tsan && TSAN_OPTIONS="suppressions='$(cd ../.. && pwd)/engine/cmake/sanitizers/tsan.supp'" bin/MahjongTests --gtest_filter=Suite.Case
```

The only suppressions are the engine's `tsan.supp` (a new line is engine work); the game has none.

**Coverage** (`engine/cmake/CLAUDE.md`, "Coverage"). `macos-coverage`. By explicit name or for a coverage request only:

```bash
cmake --preset macos-coverage
cmake --build --preset macos-coverage --target MahjongTests MahjongToolsTests   # a full build of its own
python3 engine/CI/scripts/coverage_report.py --root . --reset                # delete the profiles of earlier runs
ctest --preset macos-coverage-fast                                           # macos-coverage adds the smoke tests: build their executables too
python3 engine/CI/scripts/coverage_report.py --root . --ignore '/engine/'    # the game's own sources
```

It counts every instrumented process that exited since `--reset`; `--out` must be outside every git work tree. Limits: the engine's `.claude/rules/build-project.md`, "Tests", paragraph "Coverage".

### Local overrides

`CMakeUserPresets.json` (git-ignored) holds per-machine settings; a preset there needs its own build preset to appear in CMake Tools:

```json
{
    "version": 6,
    "configurePresets": [
        { "name": "macos-debug-local", "inherits": "macos-debug",
          "cacheVariables": { "VULKAN_SDK": "/Users/me/VulkanSDK/1.4.363.0/macOS" } }
    ],
    "buildPresets": [
        { "name": "macos-debug-local", "inherits": "macos-debug", "configurePreset": "macos-debug-local" }
    ]
}
```

`VULKAN_SDK` only when `glslc` is not on PATH. ccache is used when installed (`ENGINE_CCACHE`, `engine/cmake/BagiCompilerCache.cmake`); `ENGINE_CCACHE_BASE_DIR` on a folder holding all checkouts shares hits with the workers.

### VS Code

`CI/BagiMahjong.code-workspace`: CMake Tools on the presets; its Configure is the skill's configure step, F7 builds, F5 debugs.

## Presets by purpose

For a request that names a purpose, not a preset. `none`: no preset for this OS. Commands of the last three rows: "Tests", paragraphs "Sanitizers", "Thread sanitizer", "Coverage".

| Row | Purpose | When it is used | Value here, macOS | Value here, Windows |
|-----|---------|-----------------|-------------------|---------------------|
| everyday | build, test and play a change | no purpose named: the `build` default, the loop, the reviewer, `/qa` (`/qa-loop` takes `Loop preset` of `qa-project.md`) | `macos-debug` | `windows-clang-debug` |
| release measure | numbers kept and compared | `/perf` (field `preset` of `perf-project.md`), arena numbers | `macos-release` | `windows-clang-release` |
| profile | where time and allocations go | a profile build, `/perf-investigate` (`profilePreset`); the allocation test only on the owner's word | `macos-profile` | `windows-clang-profile-editor` |
| sanitizer | memory errors, undefined behaviour | "under the sanitizers", ASan, UBSan | `macos-asan` | `windows-clang-asan` |
| threads | data races | "under the thread sanitizer", a race | `macos-tsan` | none |
| coverage | which code ran | "coverage" | `macos-coverage` | none |

## Full test run (`alltests`)

Run **only on the owner's command**. Preset `macos-debug` (tests through `macos-debug-all`), area `mahjong`, base `main`:

```bash
python3 engine/tools/alltests/alltests.py --repo . --base main --preset macos-debug --area mahjong
```

`--dry-run` still builds and runs everything, it only writes nothing back. On macOS a full run also builds and tests `macos-profile` (`macos-profile-all`), so `MahjongTableAllocTest` runs in it, and is green only when both are; a result recorded before engine 1.42.7 has no profile part and does not count for a deploy. The QA entries stay off (no `-DMAHJONG_QA_TESTS=ON`). More: `engine/tools/alltests/CLAUDE.md`.

## Art generation (`artgen`)

| Field | Value here |
|-------|------------|
| Preset | `macos-debug` (a Debug build has the editor) |
| Executable | `build/macos-debug/bin/BagiMahjong`, started with `BAGI_MAHJONG_SAVE_DIR=` set empty |
| Game root | the repository root |
| Presets | `artgen/presets/<name>.json`: sounds only (`mahjong_tile`, `mahjong_knock`, `mahjong_chime`); the engine's starters apply beside them |
| Variants and sets | `artgen/out/` (git-ignored) |

- **No image Accept in this game** (`artgen_accept` of an image, `artgen_accept_set`): show the variants and say why. `tools/make_tiles.py` generates `config/TextureLibrary.xml` whole: an added sprite fails its `--check` (and `make_icons.py --check`) and is dropped on the next run.
- **Sounds** are accepted over the game's clips, `clip: "assets/sounds/<cue>.wav"` (`src/Mahjong/Components/CLAUDE.md`, "The sound"), with a row in `THIRD_PARTY_NOTICES.md`; a name of its own under `assets/artgen/` is played by nothing.
- `engine/tools/artgen/headless_check.py` needs `--app-root .` here.

## Format

| Field | Meaning | Value here |
|-------|---------|------------|
| Python | `<py>` (standard library only) | `python3` (Windows: `engine\.venv\Scripts\python`) |
| `<engine>` and `<R>` | for the default run | `engine` and `.` |
| Format scope | what `--all` covers (also for `strip-pch-includes`) | `src/`, `config/`, `tests/` |
| Ignore file | `.clang-format-ignore` in the root of `<R>`, not merged with a default | the game's own: `engine/`, `build/`, `.venv/` |
| `--root` | | **required**: without `--root .` the scripts format the engine |
| Setup | | `CI/setup_venv.*` ("Setup") |

```bash
python3 engine/CI/scripts/format_sources.py --changed --root .
python3 engine/CI/scripts/format_sources.py --all --root .
```

`--changed` reads `git diff --name-only HEAD`, so it skips untracked files: format a new file by a direct `clang-format --style=file` call (the `clang-format` skill). Homebrew LLVM (keg-only) goes on `PATH` for that one command only, **never** for `cmake --preset`. Engine work (`<R>` = `engine`): the engine's commands from `engine/`.

## Strip PCH includes

| Field | Meaning | Value here |
|-------|---------|------------|
| PCH | always the engine's | `engine/src/Modules/BECore/pch.h` (the script's default) |
| Strip example dir | bounded folder for the first passes | `src/Mahjong/Game` |
| After a pass | | `cmake --build --preset <p>`, then `ctest --preset <p>` |

```bash
python3 engine/CI/scripts/strip_pch_includes.py --dry-run --changed --root .
python3 engine/CI/scripts/strip_pch_includes.py --dry-run --all --root . --dir src/Mahjong/Game
python3 engine/CI/scripts/strip_pch_includes.py --all --root . --dir src/Mahjong/Game
```

Never without `--root .` (it would strip the engine). Order: dry run, bounded folder, build and tests, wider scope.

## Includes

`#include "..."` only for a `.cpp` / `.mm` including its own header; everything else `<...>` from an include root (`<Mahjong/...>`, `<tests/HandTestSupport.h>`). The four ctests are `extended`, so everyday work runs the scripts:

| Field | Value here |
|-------|------------|
| Includes check | `python3 engine/CI/scripts/check_includes.py --root .`; ctest `MahjongIncludesCheck` |
| Types check | `python3 engine/CI/scripts/check_types.py --root . --baseline CI/types_baseline.txt`; ctest `MahjongTypesCheck`. A real boundary says `//-NoStd: <why>`. The baseline lists hits other entries own and only shrinks: a new hit is fixed or marked, never added with `--update-baseline`; `--allow <folder>:<rule>[,<rule>]` allows rules in a folder |
| Pool strings check | `python3 engine/CI/scripts/check_pool_strings.py --root . --allowlist CI/pool_strings_allowlist.txt`; ctest `MahjongPoolStringsCheck`. A text known in code is a named `_intern` constant; an allowlist row needs a reason, and a row that matches nothing fails |
| Log calls check | `cmake -P CI/check_log_calls.cmake`; ctest `MahjongLogCalls`. `LOG_X("... {}", args)`, never `LOG_X(Format(...))` or a `_format` literal. Fix: `python3 engine/tools/codemod/codemod.py --root <folder> --family log`, blocking lines by hand, then a build |

## Setup

`CI/setup_venv.sh` (macOS, Linux), `.ps1` / `.bat` (Windows): fetch `engine/` if its script is missing (`git submodule update --init --recursive engine`), run `engine/CI/setup_venv.*` with the same arguments (`engine/.claude/rules/build-project.md`, "Setup"), then install the game's `requirements.txt` (none today) into `engine/.venv`. `--no-login` (`-NoLogin`) skips the todo sign-in offer; a `TODO_API_URL` line in `.env` counts as signed in.
