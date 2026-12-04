# The arena with compiled formulas

## What it is for

The rules score, pay and allow a win or a claim by formulas of the preset files (`src/Mahjong/Rules/CLAUDE.md`). The formulas stay data: a preset is edited and tried with no build, and the game, the tests and `BagiMahjongArena` run them in the engine's interpreter. A run of hours spends a part of its time there, so `BagiMahjongArenaNative` is the same arena (the same sources, options and reports) with the formulas of the run as generated C++ (`engine/src/Modules/BECore/Values/Programs/Native/CLAUDE.md`). Neither it nor its generator is in a default build.

## Preparing it for a run

One command before the run, from any folder, with the arena options of the run as typed:

```bash
PY=engine/.venv/Scripts/python        # Windows; elsewhere python3
$PY tools/arena_native/prepare.py --rules=hong-kong --focus=7,8 --others=normal
```

It configures a release preset, builds `BagiMahjongArena` and `BagiMahjongArenaNative` with the formulas of every shipped preset, of the preset files the run names and of the bot profile files of its players, plays a short check with both programs and prints where the program is. Then run it as the arena:

```bash
build/windows-clang-release/bin/BagiMahjongArenaNative --rules=hong-kong --focus=7,8 --others=normal --seeds=100000 --jobs=12
```

| Option | Meaning |
|--------|---------|
| `--preset=NAME` | the build preset; `windows-clang-release` on Windows, `macos-release` on macOS, required elsewhere |
| `--check-seeds=N` | the seeds of the check, from 4000 (default 2000) |
| `--jobs=N` | the threads of the build and of the check: half of the hardware threads by default, all of them with 0 |
| `--rules`, `--compare-rules`, `--matrix`, `--focus`, `--others`, `--table-stats`, `--plan-study`, `--plan-failures`, `--classes-at` | the run's, as the arena takes them (`docs/bot-arena.md`) |
| `--first`, `--seeds`, `--json`, `--time`, `--trace` | accepted and left out of the check, so the whole line of the run can be pasted |

The log mode (`--logs`, `--check`, `--differences`), an unknown option, a repeated one and a path with `;` are refused. Exit code 0: the program is ready; 1: **the run is refused** (the build or an arena failed, the reports differ, a formula has no function); 2: a refused command line.

## What the check holds, and what it does not

It plays the run's players and rules over `--check-seeds` seeds from 4000 with both programs and asks for exit code 0 of both, a report that is not empty and **the same byte for byte** (the JSON document; the text with `--table-stats`, `--plan-study` and `--plan-failures`), and a `formulas:` line of the native program with at least one formula bound and none missed.

- It never plays the run's own `--first` / `--seeds`: a judged range is not played before its judged run. It therefore compares the two programs on the checked seeds only; that they agree in general is the engine's contract (a generated function calls the interpreter's kernels).
- A preset or profile edited after preparing is not what the program holds: its changed formulas run in the interpreter, **with the same answers**, and the `formulas:` line of the run shows them as missed. Prepare again. A change of numbers only changes no formula.
- A search player's check is slow: give fewer `--check-seeds`.
- After a refusal the built program stays on disk; do not use it for that run.

## The line that says which way a run went

`BagiMahjongArenaNative` ends with one line on **stderr**, so that its report stays byte for byte the arena's:

- `formulas: compiled, N bound, M missed`: N formulas ran as C++, M had no function and ran in the interpreter;
- `formulas: interpreted (--interpreted)`: with `--interpreted` every formula ran in the interpreter.

`BagiMahjongArena` writes no such line.

## What it costs and when it pays

**Not measured on an idle machine yet.** The only preparations timed on the owner's PC (24 threads, `--jobs=12`, below-normal priority) ran beside other builds, at 73 to 100 % load, with ccache off, from a folder where `BagiMahjongArena` was already built:

| Preparation (`--focus=7,8 --others=normal`) | Configure and build | Check, 2000 seeds |
|----------------------------------------------|---------------------|-------------------|
| first, the classic | 91 s | 8 s |
| again for `hong-kong` (nothing to compile) | 116 s | 17 s |
| a preset file that changes numbers only (nothing compiles) | 107 s | 10 s |
| a preset file with a changed formula | 258 s | 8 s |

They follow the load more than the work, so they are no figure to plan with. The speed of the two programs and the length of a run from which preparing it pays are still to be measured. The rule for the latter: with S the seconds of the command and r the time of the native program over that of `BagiMahjongArena` on the same run, preparing pays when the run takes `BagiMahjongArena` more than S / (1 - r) seconds.

## For a tool that calls it

- Command: `<python> tools/arena_native/prepare.py [--preset=P] [--check-seeds=N] [--jobs=N] <the run's arena options>`, run in the folder the run's relative paths start from.
- Exit codes: 0 ready, 1 refused, 2 a refused command line. Only after 0 is the program used.
- The program: `build/<preset>/bin/BagiMahjongArenaNative` (`.exe` on Windows) under the repository; the line `ready: <path>` of the output names it.
- Every run of it writes the `formulas:` line to stderr; a report without that line did not come from this program.
- The formulas of a run come from: the shipped presets (`config/rules/`, in every build), every value of `--rules`, `--compare-rules` and `--matrix` that is a `.xml` file, and the file of every `<level>@<path>` player of `--focus` and `--others`. A `net:` player holds none. The run reads those files again itself, so a tool that runs from copies of them prepares with the copies.

## The parts

`tools/arena_native/arena_native.cmake` adds the two targets. The generator `BagiMahjongArenaNativeTool` (`generator.cpp`) runs during the build, so the run's files reach it through the cache lists `MAHJONG_ARENA_NATIVE_RULES` (absolute preset files) and `MAHJONG_ARENA_NATIVE_PLAYERS` (`<level>@<absolute path>`), which the command sets at every configure; by hand:

```bash
cmake --preset windows-clang-release -DMAHJONG_ARENA_NATIVE_RULES=D:/rules/mine.xml -DMAHJONG_ARENA_NATIVE_PLAYERS=
cmake --build --preset windows-clang-release --target BagiMahjongArena BagiMahjongArenaNative
```

A generated file that comes out the same is not written, so nothing of it compiles again.
