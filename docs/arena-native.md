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

With S the seconds of the command and r the time of the native program over that of `BagiMahjongArena` on the same run, preparing pays when the run takes `BagiMahjongArena` more than **S / (1 - r)** seconds.

| Rules | S | r | The run pays above | At `--jobs=12`, about |
|-------|---|---|--------------------|-----------------------|
| `classic` | 35 s | 0.70 | 2 minutes of `BagiMahjongArena` | 160 000 seeds |
| `hong-kong` | 38 s | 0.56 | 1.5 minutes of `BagiMahjongArena` | 50 000 seeds |

The seeds are those of one focus player, level 8 against Normal; another player or other rules have another r. On a busy PC S grows far more than the table says: at 73 to 100 % load of other builds the command took 100 to 270 s (approximate), so there take a run of 15 minutes and more as one that pays.

The figures are of the owner's Windows PC (24 hardware threads), `windows-clang-release`, below-normal priority, December 2026. The
"level 8" of this section is the player `8:classicNet=0` under the classic rules, measured before level 8 took the trained network
there (`docs/bot-net.md`); the network's player was not measured here.

**The command** (`--focus=7,8 --others=normal`, 12 jobs, 2000 seeds of check, ccache off, a PC that is nearly idle). `BagiMahjongArena` was already built in the folder: a fresh folder builds the engine in Release first, which is not counted here.

| Preparation | Configure and build | Check | Whole command |
|-------------|---------------------|-------|---------------|
| the first, `classic` | 30 s | 5 s | 35 s |
| again for `hong-kong` (nothing compiles) | 27 s | 11 s | 38 s |
| a preset file that changes numbers only (nothing compiles) | 27 s | 5 s | 32 s |
| a preset file with a changed formula | 34 s | 5 s | 38 s |
| a profile player (`7,normal@config/bots/MahjongBotNormal.xml`) | 30 s | 3 s | 33 s |

**The two programs** (`--focus=8 --others=normal --first=4000`, the lowest of the repeats; both programs wrote the same bytes in the `--json` runs). Other processes loaded the PC by 3 to 80 % during the repeats, so take the figures as approximate.

| What | Rules | `BagiMahjongArena` | `BagiMahjongArenaNative` | r |
|------|-------|--------------------|--------------------------|---|
| 8000 seeds, `--jobs=12 --json`, 8 repeats | `classic` | 5.7 s | 4.0 s | 0.70 |
| | `hong-kong` | 13.3 s | 7.5 s | 0.56 |
| a decision of level 8, 1000 seeds, `--jobs=1 --time`, 5 repeats | `classic` | 102 us | 74 us | 0.73 |
| | `hong-kong` | 110 us | 64 us | 0.58 |
| a decision of the other seats (Normal), the same runs | `classic` | 3.6 us | 2.6 us | 0.71 |
| | `hong-kong` | 11.8 us | 5.7 us | 0.48 |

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
