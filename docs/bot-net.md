# The trained network

The entry `mahjong-bot-neural-net`: a small neural network trained on the owner's graphics card, first to repeat the choices of level 8, then by
playing. The network that came out is level 8 of the game under the classic rules ("Level 8 in the game"); any network file is also an
arena player (`net:FILE`).

## The rule (written before any judged hand)

The teacher and the ruler is **level 8** as it played then, the strongest level (owner, 2026-12-04): level 7 that decides once, which the
arena now names `8:classicNet=0`; **where this page speaks of training, judging or timing against level 8, it is that player.** The player that is judged is the file the last round of the
training wrote, never the best of the checks on the way. Each range is played once:

| Range | First seed | Seeds | The three others |
|-------|-----------|-------|------------------|
| decision | 900 000 000 | 100 000 | level 8 |
| confirmation | 910 000 000 | 100 000 | level 8 |
| normal | 920 000 000 | 50 000 | Normal |
| random | 930 000 000 | 50 000 | random |

- **Stronger than level 8:** the paired points a hand against level 8 (`--focus=8:classicNet=0,net:FILE`) are above 0 and significant on *decision* and on
  *confirmation*, and not significantly below 0 on *normal* and on *random*.
- **As strong:** not that, and not significantly below 0 on any of the four.
- **Weaker:** the rest.

The wins % is reported and decides nothing: the match is scored by points. The seeds from 600 000 000 (the rows of step 1) and from 700 000 000
(the rounds of step 2) are trained on; the checks while training play the explored seeds from 4000.

## The verdict (2026-12-05): stronger than level 8

`final.bin` of round 500 of step 2, each range played once. The paired points a hand against level 8, with the half of the 95 % interval:

| Range | Hands of each | Points a hand | Significant | Wins %, paired |
|-------|---------------|---------------|-------------|----------------|
| decision | 400 000 | +4.42 +- 0.60 | yes | -1.8 |
| confirmation | 400 000 | +3.69 +- 0.60 | yes | -1.9 |
| normal | 200 000 | +2.90 +- 0.90 | yes | -1.7 |
| random | 200 000 | +17.5 +- 1.7 | yes | -5.1 |

The network wins less often than level 8 and wins bigger hands: 55.3 points a won hand against 50.9 on *decision*, and it gives a win 1.5 %
of the hands more often. The match is scored by points, so the rule decides: **stronger than level 8.**

## Eight bits (the rule written before any judged hand)

The judged file is 6.3 MB; its packed form (`BMN8`, "What there is") is about half. Before a form is shipped anywhere, the packed file is judged
against the 16-bit one. Both players are `final.bin` of the night, as it is and packed by `--pack`, against three level 8. Each range is played once:

| Range | First seed | Seeds | The three others |
|-------|-----------|-------|------------------|
| packed decision | 940 000 000 | 200 000 | level 8 |
| packed confirmation | 950 000 000 | 200 000 | level 8 |

**8 bits keep the strength** when on both ranges the lower end of the 95 % interval of the paired points a hand, packed minus 16-bit
(`--focus=net:16,net:packed`), is above -0.5. Then the packed form is the one shipped; else the 16-bit one. Each range is played once, with this one
packing: no other scheme is tried after the numbers are seen. The wins % is reported and decides nothing.

```bash
cmake --build --preset windows-clang-release --target BagiMahjongNet BagiMahjongArena
B=build/windows-clang-release/bin
N=path/to/final.bin                                    # the judged 16-bit file, kept outside the repository
$B/BagiMahjongNet --player=net:$N --pack --out=build/net/final-packed.bin
$B/BagiMahjongArena --focus=net:$N,net:build/net/final-packed.bin --others=8:classicNet=0 --first=940000000 --seeds=200000 --jobs=12 --json
$B/BagiMahjongArena --focus=net:$N,net:build/net/final-packed.bin --others=8:classicNet=0 --first=950000000 --seeds=200000 --jobs=12 --json
```

### The verdict (2026-12-05): 8 bits keep the strength

Each range played once, 800 000 hands of each player against three level 8, with the halves of the 95 % intervals:

| Range | Points a hand, packed minus 16-bit | Lower end | Wins %, paired | Own points a hand (+- 0.4), 16-bit / packed | Wins %, 16-bit / packed |
|-------|------------------------------------|-----------|----------------|---------------------------------------------|-------------------------|
| packed decision | -0.09 +- 0.16 | -0.25 | -0.02 +- 0.03 | +4.32 / +4.23 | 23.04 / 23.02 |
| packed confirmation | -0.10 +- 0.16 | -0.26 | -0.01 +- 0.03 | +4.54 / +4.44 | 23.10 / 23.09 |

Both lower ends are above -0.5, so by the rule **the packed form is the one shipped**: 3 185 154 bytes against 6 315 020. The two ranges took 22 minutes
each on 12 threads at a low priority.

## What there is

| Part | Where |
|------|-------|
| the input and the network | `src/Mahjong/Game/ComputerNet*` (compiled into the game and the room server) |
| the knob that gives a computer player the network | `LevelProfile::classicNet`, on in level 8 ("Level 8 in the game") |
| the network the programs carry | `data/level8-classic.bin`, `tools/embed_file.py`, `src/Mahjong/Game/ComputerNetShipped*` |
| the rows, the program `BagiMahjongNet`, the arena player | `src/Mahjong/Arena/ArenaNet*`, `ArenaPlayer` (tools library only) |
| the network's other use in the arena: the rollouts of a search | the player `netsearch:` (`ArenaNetSearch`, `docs/bot-arena.md`, "The search with the network's rollouts"); `RankByNet` and `SearchRun::UseRolloutNet` in `Game/`, set by the arena only; the record (weaker than the network alone, 2026-12-06): `docs/bot-search.md`, "The network in the rollouts" |
| the training | `tools/net/` (Python, PyTorch with CUDA); nothing of it is needed to build or play the game |
| the proof that both compute the same | `tests/ComputerNetTest.cpp` over `tests/golden/net/` |

**The input** is a pure function of the `TableView`: 25 numbers for each of the 34 kinds and 33 for the table (`NetPlane` and `NetScalar` name each).
Besides what lies on the table they hold what the computer players already compute from it: the shanten and the copies after each discard and claim,
the danger of a tile, how far a one-suit hand is. Each number becomes yes/no features "at least t", 4971 in all.

**The network** has one part for every decision, not one a kind of decision: 512 neurons, two blocks that add to them through 256 inner ones, and 144
outputs, one per possible action (a discard, a discard that declares, the kongs, the claims, pass, win). The unlisted ones are left out and the best
of the rest is played. 3.1 million weights, 6.3 MB.

**In the game it is whole numbers only**, so a seed gives one hand on every platform: a weight is `round(w * 4096)` in 16 bits, a neuron is in
units of 1/128 cut to 0..2047, the sums are 32 bits and a file whose weights could overflow one is refused. The file: `BMNN`, seven `uint32` (input
version, numbers, actions, features, neurons, inner ones, blocks), the features as pairs of `uint16` (number, threshold), the first layer's 16-bit
weights feature by feature with its 32-bit biases, then each layer's weights output by output with its biases. Little endian.

**The packed form** `BMN8` (`BagiMahjongNet --pack`) is the same network in about half the bytes: the magic, the same seven numbers and features,
then every weight row (of the first layer the weights of one feature, of each later layer the weights of one output) as a `uint16` step and `int8`
weights; the biases stay 32-bit, in their places. The step of a row is `max(1, ceil(largest magnitude of the row / 127))`; a stored weight is
`w / step` rounded half away from zero in whole numbers, its magnitude held to `min(127, 32767 / step)` so that times the step it fits 16 bits.
The reader multiplies back to 16-bit weights, so the arithmetic and its bounds are those above; a step of 0 and a product outside 16 bits are
refused. The weights are rounded, so it is another player ("Eight bits"). `tools/net/model.py` reads and writes `BMNN` only; `golden.py` packs the
golden network with a packer of its own, which the game's is held to.

**The shipped file** is `data/level8-classic.bin`, the only network file ever committed: the judged `final.bin` of round 500 in the packed form
("Eight bits"), made by

```bash
build/windows-clang-release/bin/BagiMahjongNet --player=net:path/to/final.bin --pack --out=data/level8-classic.bin
```

**It reaches the programs as bytes of `MahjongModule`**, so a page, an APK, a tool and the room server need no content root and no download: the
build runs `tools/embed_file.py`, which writes them into a source of the build folder (a change of the file or the script is enough, no configure).
`ShippedNet()` parses them at the first ask and keeps that network for the whole run (the profiler zone `ComputerNet::LoadShipped`); bytes that do
not parse are one error in the log and no network.

It was trained under the classic rules on single hands. Under other rules it plays legally and means nothing, so a player with the knob
`classicNet` plays it under the classic rules only (`ComputerPlayer`; a decision is the profiler zone `ComputerNet::Decide`).

## Level 8 in the game

The owner's decision of 2026-12-05: **under the classic rules level 8 is the shipped network.** `kLevel8Profile` has the knob
`LevelProfile::classicNet`, so the table of one machine, an online room, the arena and every tool that names level 8 play it. No other
level does, and no hint, coach or review: their advice is Normal's (`kNormalProfile`, no level of the scale), which keeps the knob off
(`ComputerExplain.h`). **Level 8 is the anchor of the scale of even steps** (`docs/bot-levels.md`): the levels 1..7 were tuned and judged
as points a hand against three of these networks (`--others=8`), 8 points a hand each step.

- **When:** the rules of the view equal `ClassicRules()`, the whole rule set. Every shipped preset but `classic` differs in a rule,
  `classic-flowers` too, and there level 8 is the old level 7 (`kLevel7Profile`: the chooser plus the self-play weights) that decides once (`docs/bot-search.md`, "Level 8"). A change of the classic
  preset itself keeps the network on rules it was not trained on: judge it again then.
- **Flowers over the classic:** the tile set alone (`MahjongSettings::flowers`, as the control `reset` can turn it on) leaves the rules
  the classic's, so the network plays there, with tiles its training never saw: legally, and nothing was measured.
- **What it reads** is the `TableView` alone: it draws nothing from the seat's rng and remembers nothing of the hand, so a match resumed
  under the classic goes on with the level 8 it began with, and a seat of a room that turns computer in the middle of a hand too.
- **A broken file** (`ShippedNet()` null) leaves level 8 its knobs under the classic too, with one error in the log.
- **Profiler zones:** `ComputerNet::LoadShipped` is the one parse of the run, at the first decision that asks; `ComputerNet::Decide`
  is one decision.
- **Its rating** as a computer of an online room is 2000 by definition: the anchor of the rating by points, level N is worth 1300 + 100 (N - 1)
  (`docs/online-rating.md`, "The computers").

The tools that mean the teacher or the old ruler say `8:classicNet=0`: the default player of `BagiMahjongNet`, `tools/net/` and the
kind `sieve` of the arena runner.

### The shipped player, checked (2026-12-05)

Explored seeds, no verdict: the strength was judged on the ranges of "Eight bits". The runs, on an i7-13700K under Windows at a low priority:

```bash
B=build/windows-clang-release/bin
N=path/to/final.bin
$B/BagiMahjongNet --player=net:$N --pack --out=build/net/final-packed.bin       # byte for byte data/level8-classic.bin
# 1. the shipped level 8 against the judged packed file
$B/BagiMahjongArena --focus=net:build/net/final-packed.bin,8 --others=8:classicNet=0 --first=4000 --seeds=2000 --jobs=12 --json
# 2. its lead over the old level 8
$B/BagiMahjongArena --focus=8:classicNet=0,8 --others=8:classicNet=0 --first=4000 --seeds=20000 --jobs=12 --json
# 3. outside the classic, with --rules=hong-kong and with --rules=classic-flowers
$B/BagiMahjongArena --rules=hong-kong --focus=8:classicNet=0,8 --others=8:classicNet=0 --first=4000 --seeds=2000 --jobs=12 --json
# 4. the time of a decision
$B/BagiMahjongArena --focus=8,8:classicNet=0 --others=8:classicNet=0 --first=4000 --seeds=1000 --jobs=1 --time
```

| Run | Hands of each | Result, paired |
|-----|---------------|----------------|
| 1 | 8 000 | 0.00 +- 0.00 in points a hand and in wins %: the same player |
| 2 | 80 000 | +3.49 +- 1.34 points a hand, wins -2.11 +- 0.26 %, wins of others on its discard +1.37 +- 0.30 %, all significant; 54.8 points a won hand against 50.7. It agrees with the packed file's own points on the judged ranges (+4.23 and +4.44) |
| 3 | 8 000 | 0.00 +- 0.00 in points a hand and in wins % under `hong-kong` and under `classic-flowers` |

### The time of a decision (2026-12-05)

One i7-13700K under Windows:

| Where | A decision of the network | The one load |
|-------|---------------------------|--------------|
| the arena, native Release, one thread (run 4: 47 000 decisions) | mean 79 us; `8:classicNet=0` 104 us | about 12 ms |
| a page of `web-release-stats` in headless Chromium 159, a table of four level 8 computers under the classic rules (118 decisions) | median 0.32 ms, mean 0.35, p95 0.63, largest 0.86; the first one after the load of a fresh page 0.8 to 1.7 ms | 13 to 19 ms (6 fresh pages) |
| a phone | not measured | not measured |

- **The load on the PC** is the slowest decision of level 8 in a short `--time` run in which it is the second focus player (the run's first
  decision, whoever takes it, costs some 50 ms more once).
- **The browser's numbers** are the durations of the two profiler zones in the traces the page saved (`docs/web.md`, "Profiling in the
  browser"). The page has no control API, so the table was chosen by clicks on `Setup`. A saved trace holds the zones of its last few seconds
  only: the load is in one saved right after `Start`.
- **On a phone** (the owner's): the build `android-release-stats`, the same table, the overlay by three fingers, `Save trace` right after
  `Start` for `ComputerNet::LoadShipped` and during play for `ComputerNet::Decide` (`engine/src/Modules/BECore/Profiler/HowToProfile.md`,
  "The stats build: Release and the browser").

## How to run

```bash
uv venv --python 3.10 build/net-venv
VIRTUAL_ENV=build/net-venv uv pip install -r tools/net/requirements.txt       # about 2.5 GB
cmake --build --preset windows-clang-release --target BagiMahjongNet BagiMahjongArena
P=build/net-venv/Scripts/python

$P tools/net/imitate.py data --out build/net/data --seeds 300000              # 5 minutes, 13 GB
$P tools/net/imitate.py train --data build/net/data --out build/net/imitation --epochs 8 --batch 8192
$P tools/net/play.py --start build/net/imitation/net.pt --out build/net/play --rounds 500 \
   --rate 2e-4 --epochs 4 --value-epochs 4 --trace 0.9 --check-seeds 20000
```

`play.py` can be stopped at any time and goes on from its last round when it is started again with the same `--out`. `--jobs=12` leaves half of the
processor free. `progress.html` in its folder shows the run and loads itself again. The run of 2026-12-04 used `--seed-offset 10000000`, which a
continuation repeats.

The arena plays the result as `net:build/net/play/net.bin`; `BagiMahjongNet --pack` makes its 8-bit form ("Eight bits").

## Step 1: level 8 as the teacher

Level 8 (`8:classicNet=0`) sits on all four seats, its choices of 14.2 million decisions (1.2 million hands) are learned in 8 rounds over them. On hands it never saw the
network picks level 8's action in 90.1 % of the decisions (88.1 % on its own turn, 97.9 % in a claim window). Level 8 draws lots between equal
discards and remembers one decision of the hand, so 100 % cannot be reached.

## Step 2: learning by playing

A round is 80 000 hands of the network against three `8:classicNet=0` on the CPU, with the network drawing its actions by their chances; then the GPU makes
the actions more likely that brought more points than a second network expected (PPO; the points of the hand are the reward). Entropy term 0.003, clip
0.2, the first three rounds teach only the second network.

## Numbers so far (explored seeds 4000 .., no verdict)

Points a hand against three `8:classicNet=0`, 20 000 seeds, 80 000 hands; that player itself is 0 there:

| Player | Points a hand |
|--------|---------------|
| Normal (12 000 hands) | -10.6 +- 2.5 |
| step 1, 1.9 million decisions, 15 s of training | -1.6 +- 1.1 |
| step 1, 14.2 million decisions | -0.7 +- 1.0 |
| step 2, round 10 | +0.3 +- 1.0 |
| step 2, round 20 | +2.6 +- 1.1 |
| step 2, round 30 | +2.8 +- 1.1 |
| step 2, round 100 | +5.4 +- 1.3 |
| step 2, round 200 | +5.5 +- 1.3 |
| step 2, round 300 | +4.5 +- 1.3 |
| step 2, round 400 | +4.0 +- 1.3 |
| step 2, round 500 (the judged file) | +3.6 +- 1.3 |

The checks peaked near round 200 and fell slowly after; the length was fixed before the run, so round 500 is judged.

**The night of 2026-12-05:** rounds 32 to 500 on all 24 threads with the card, 6 h 14 min (about 48 s a round with a check every 10th), no stop;
the four judged ranges after it took 13 min. The training before round 32 was the run of 2026-12-04.

## Where the time goes (RTX 3070, i7-13700K)

- **Imitation is the graphics card's work:** 14.2 million decisions take about 27 s a round over them. A short
  measurement gave about 800 000 decisions a second on the card and 7 700 on 12 threads of the processor, about a hundred times less.
- **Playing is the processor's:** a round of step 2 is 35 to 40 s of hands on all 24 threads and 8 to 10 s on the card; with half of the threads, at a low
  priority and beside other work it was about 125 s and 70 s. Three of the four seats are level 8, so most of that time is level 8 thinking.
- **A decision** takes about as long as one of level 8 or less (82 us against 131 us, one thread, beside other work; the shipped player:
  "The time of a decision").
- **The rules stay on the processor.** Hands as CUDA kernels would mean the rules written twice, and the engine is branches, which a graphics card is
  bad at.

## Self-play (2026-12-05, research, no verdict)

The entry `mahjong-bot-net-self-play`: the judged network went on for rounds 501 to 600 against three copies of itself (`--others
net:<out>/net.bin`, the network as it stands after the last round), with the arguments of the night, 12 threads, 2 h. Explored seeds 4000 ..,
20 000 seeds, 80 000 hands each:

| | Hands nobody wins | Declared % | Won hand | Lost hand | Gives a win % |
|---|---|---|---|---|---|
| four level 8 | 0.53 % | 52.9 | 50.7 | -77.0 | 18.7 |
| four networks, round 500 | 1.03 % | 50.1 | 53.2 | -80.7 | 19.1 |
| four networks, round 600 | 0.76 % | 50.5 | 52.0 | -79.3 | 19.3 |

- **Nothing was gained:** the checks against three level 8 stayed between +2.8 and +4.4 (round 500: +3.6), and round 500 against three
  of round 600 is -0.3 +- 1.3.
- **Nothing was lost either:** the known failure of pure self-play, forgetting how to beat a player unlike itself, did not show in 100
  rounds.
- The style moved a little back towards level 8 (fewer hands nobody wins, smaller won hands). The points of the rounds rose from -3.6 to
  about -2.5: the drawing player loses to its own best choices, and less so as the entropy fell from 0.361 to 0.350.

Self-play at this rate is no shortcut; the schedule of the rate and a mix of opponents are the next tries.

## Open

- The time of a decision and of the load on a phone: not measured ("The time of a decision").
- The network as the player of the rollouts of the search (`docs/bot-search.md`): not tried.
- The steps of the scale were set below the level 8 that plays by knobs; under the classic rules the last step is now another player
  (the entry `mahjong-bot-levels-elo`).
