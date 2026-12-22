# The search player

The entry `mahjong-bot-search` built a computer player that looks ahead by playing out sampled hands, and measured it head to head
against Normal with the bot arena (`docs/bot-arena.md`). This page is the record: the design in a page, the budget and how it was
found, the numbers, the decision rule applied to them, and the verdict. The code is `src/Mahjong/Game/ComputerSearch.{h,cpp}` (the
chooser), `ComputerWorld.{h,cpp}` (the sample of a hand) and `HandModel::Capture` / `Restore` (a hand rebuilt from plain data); the
search is a set of knobs of `LevelProfile` (`searchWorlds`, `searchCandidates`, `searchMargin`) that the arena can set
(`normal:searchWorlds=2`); no level of the scale turns it on.

**The level numbers of this page are the old ones.** Since `mahjong-bot-levels-elo` the levels 1..8 of the game and of the arena are in even steps (`docs/bot-levels.md`), and a number below is what the player was called when it was measured. The records keep their numbers; to repeat a command of this page, where it says a level number type `old1`..`old7` (today's 1..7 as they were; `easy` is `old1`), and `normal` and `8:classicNet=0` as before. Level 8 and the game's default (level 3 now) are not changed by this: only the numbers 1..7 moved.

| Old number | Player in the arena now | New level |
|------------|-------------------------|-----------|
| 1 (`easy`) | `old1` | 1 |
| 2 | `old2` | 2 |
| 3 | `old3` | 4 |
| 4 | `old4` | 5 |
| 5 (Normal) | `old5`, `normal` | 7 (Normal itself is no level: the hints, the coach, the analyzer and the tutorial play it) |
| 6 | `old6` | 7 |
| 7 | `old7` | 7 |
| 8 | `8` | 8 |
| 9, 10 (retired, played as 8) | | 8 |

**VERDICT: no switch**

The search player does not beat Normal. At the budget the time rule allowed it is slightly worse (-3 points a hand, -1.5 points of
wins, wins significantly below Normal's on both ranges); with 4 times and 16 times the worlds it is level with Normal, within
intervals that are wide. Section "The rule applied" has the arithmetic, section "What the numbers do and do not show" the limits.

**Verdict of the entry `mahjong-search-levels` (whose scale was 1..10): no level searches.** No search profile inside the time rule is
stronger than Normal, and none is a better ladder for levels 2..4 than the skip knobs. So 1..4 are skip-knob profiles (each step
significantly above the one below on both ranges), 5 is Normal, and 6..10 are Normal placeholders: the scale of strength ends at 5.
Section "Levels" has the measurements; the top of the scale is the owner's decision.

**Since `mahjong-bot-hand-plan-rule` (2026-12-01): level 6 is the chooser of the one-suit plan by the hand**, above Normal by about
+7 points a hand on two fresh ranges, for 4.4 points of wins % (the owner's criterion is the points: "Whole-hand plans: the study",
"The chooser by the hand"); level 7 is that chooser with the self-play weights, +2.2 points a hand above it ("Level 7: level 6
with the self-play weights"). **Since `mahjong-bot-level-8`** level 8 is level 7 that decides once per hand whether to play its
plan, +1.3 points a hand above it on the classic ("Level 8: level 7 that decides once"); under rules where the one-suit line lifts a
hand to the minimum (`hong-kong`), where deciding once lost, it does not decide and is level 7. The scale ends at 8.
**Since 2026-12-05** level 8 is that player outside the classic rules only: under them it is the trained network (`docs/bot-net.md`,
"Level 8 in the game"). **A measurement made before then that names level 8 means the player `8:classicNet=0`**, and a command of
this page that types `8` under the classic rules plays that player only when it is typed so.
**Since `mahjong-bot-net-rollouts` (2026-12-06):** the network's own rollouts in the search (`N`) are weaker than the network alone (-4.8 and -5.3 points a hand on two fresh ranges) and the search with Normal's rollouts at the same time is stronger than `N`; no level, hint or analyzer plays it (section "The network in the rollouts", subsection "What the record says").

## The design

**What is searched.** A decision is "which of a few candidate actions". The candidates are made by the Normal choosers
(`ChooseTurnAction`, `ChooseClaimAction`): Normal's own choice is always one of them (the baseline), plus at most
`searchCandidates - 1` others: the other discards with a shanten at most one above the best, a listed concealed or upgraded kong,
and in a claim window `Pass` and every listed pung, kong and chow. Never searched, answered as Normal does at once: `DeclareWin`, a
mahjong claim, the pass of a waiting hand (claim rule 2), a window with only `Pass`, and any decision with a single candidate. When
Normal declares the calling hand the candidates are the declaring discards only (a declaration is never worse, and a win needs it).

**Sampling (determinisation).** From the `TableView` alone, never from the `HandModel` of the table, so there is no peeking by
construction: the unseen copies of every kind (`UnseenCopies`) are a pool; each other seat gets `13 - 3 * (open melds + concealed
kongs)` concealed tiles drawn from it, and the rest is dealt in random order to the wall (the live count of the view, the loose
reserve, the dead wall). A declared opponent is drawn again, up to `kWorldDeclaredTries` (400) times, until its 13 tiles wait. The
flowers come with the rules of the view; turned on beside rules without them, they are inferred from the open ones or the size of
the pool. The world is a real `HandModel` (`HandModel::Restore`), and the test of the sampler
is that `MakeTableView(world, seat)` equals the view it came from field by field.

The approximations of the sample, from the header of `ComputerWorld.h`: the order and the discarders of the pile are drawn at random;
a declared opponent's hand is any hand that waits, not the one it really holds, and with fewer than three melds the sample often
does not wait at all (about half of the samples with two melds, almost never with fewer); what earlier seats passed in a claim
window is not in the view, so they decide again in the rollout; a declared opponent is taken to have declared on its second
discard, never its first (the double for a declaration on the first discard is never given to it); the move log is empty.

**Rollout and value.** The candidate is applied in the sampled hand, then four Normal players (`kNormalProfile`, seeds derived from
the sample) play the hand to its end, the acting seat too. The value is the **points of the seat** (`deltas[seat]` of `SettleHand`),
not the win rate: points are what the match is scored by, they count the doubles, the limit hands and the double payments of East,
and Normal already maximises the speed to a win, so a win-rate objective would mostly copy Normal. The cost of points is variance,
which is cut by **common random numbers**: every candidate is played on the same worlds with the same rollout seeds, and the choice
uses the paired difference to the baseline. Normal's choice is replaced only when the best candidate's mean advantage is above
`searchMargin` tenths of the standard error of that paired difference.

**Randomness.** A search decision draws exactly one number from the player's own seeded rng; the worlds and the rollouts derive from
it by a fixed mixing, so one seed is one match. A player with the search off draws nothing (Normal and Easy stay byte-identical, the
golden of `ComputerLevelTest`).

## Speed

**The rule (owner, 2026-12-01).** The computer players have no time limit in a Debug build: there they may simply be slower.
Their speed is checked in Release by tests.

**What holds it today: nothing.** No gtest or smoke test bounds the time of a decision in any build. Two things measure it:

- `/perf` (`.claude/rules/perf-project.md`: `arena-decision`, `arena-easy` and `arena-search`, preset `macos-release`) takes the
  mean time of a decision, not the slowest one, and compares it with the stored baseline of the machine. It runs on the owner's
  word, the comparison is relative with no ceiling, and without a baseline it compares nothing.
- The disabled `ComputerSearchCostTest` times a fixed amount of search work and asserts nothing about the time.

The bound is the owner's: none is set.

**The record.** "The time rule" on this page and in `docs/own-draws-ev.md` is the Debug limit (the slowest decision at most
0.3 s) those measurements were judged by. It holds no longer; the verdicts stay as judged.

## The budget

A decision costs at most `searchWorlds` x `searchCandidates` rollouts (a rollout is a whole hand by four Normal players; only the
candidates that exist are played, and many decisions have fewer than `searchCandidates`). The shipped
constants are in `ComputerLevel.h` and used by no level:

```
kSearchWorlds     = 2
kSearchCandidates = 4
kSearchMargin     = 30      (tenths of a standard error)
```

The arena commands of this document are written for the current program; a build that does not take `--name=value` takes
`--name value`.

**Worlds and candidates: the time rule.** The rule of this measurement, fixed before it (it holds no longer, "Speed"): the
slowest decision (the first discard of 14 tiles with the full candidate count) had to take at most 0.3 s in a Debug build. The
table thinks in the background and waits for the answer (the pause is a floor, never a ceiling), and the 0.3 s was the reference
for a pause that is not stretched; `kComputerStepSeconds` is 1.0 s. A budget is a count of rollouts, never a clock, so a seed
stays one match. Measured with a Debug `BagiMahjongArena` at `--jobs=1` (summed thread time over-counts, see
`docs/bot-arena.md`), `--others=normal`, seeds 4000 .. 4015 (margin 0: the cost of a decision is the same at any margin; 727
search decisions for 2 x 4, 724, 710, 706 and 723 for the other shapes of the table, so the means are of slightly different
samples), each decision timed with a temporary stderr print (not committed) in two runs, and the table gives the smaller of the
two times of each decision (the machine was shared with other sessions, so a single run has contention spikes):

| worlds x candidates | worst decision | mean decision |
|---|---|---|
| **2 x 4 (shipped)** | **248 ms** | 67 ms |
| 3 x 3 | 319 ms | 77 ms |
| 4 x 2 | 314 ms | 76 ms |
| 5 x 2 | 335 ms | 96 ms |
| 3 x 2 | 471 ms | 76 ms |

On 4 seeds (one run each) 4 x 4, 6 x 4 and 8 x 4 had worst decisions of 469, 653 and 757 ms, and 2 x 5 one decision of 1.1 s.
The 14-tile turns are the slowest: 2 x 4 has a mean of 108 ms there (275 decisions). The raw single-run worst of 2 x 4 was 686 ms in
the first run (machine loaded) and 298 ms in the second.

So the rule allowed 8 rollouts a decision. **248 ms is the worst observed on this sample, not a bound:** a rollout that runs to the
end of the wall costs about 110 ms in Debug, and eight of them in one decision would be about 0.9 s; the sample of 727 decisions
had none such. The cost of sampling a declared opponent (about 3 ms a world in Debug at 400 tries) is not what dominates, the
rollouts are, so `kWorldDeclaredTries` was not changed.

In Release a search decision of the shipped budget costs **9.87 ms** on average (12 seeds, `--jobs=1`, 555 decisions) against
**74 us** for a decision of a Normal player in the same run, about 130 times; Debug to Release is about 7 times.

**The margin** is not set by time. It was looked at on the exploration range, seeds 4000 .. 4999, 1000 seeds, `--others=normal`,
Release (paired difference to Normal; the range is free to look at, and nothing was tuned on the decision and confirmation
ranges):

| worlds x candidates | margin | points/hand | wins % | declared % |
|---|---|---|---|---|
| 2 x 4 | 0 | -34.73 +- 3.32 | -13.25 +- 0.95 | 29.7 (Normal 55.8) |
| 2 x 4 | 10 | -6.79 +- 3.90 | -3.88 +- 1.07 | 48.4 |
| 2 x 4 | 20 | -3.02 +- 3.37 | -1.95 +- 0.96 | 51.9 |
| **2 x 4** | **30** | **-2.79 +- 3.09** | **-1.68 +- 0.93** | 52.8 |
| 2 x 4 | 50 | -3.15 +- 3.10 | -1.48 +- 0.89 | 53.4 |
| 2 x 4 | 100 | -2.06 +- 2.93 | -1.10 +- 0.87 | 54.6 |
| 3 x 2 | 0 | -15.59 +- 4.19 | -6.28 +- 1.11 | 43.0 |
| 3 x 2 | 10 | -5.80 +- 3.42 | -2.35 +- 1.10 | 50.9 |
| 2 x 3 | 10 | -7.03 +- 3.57 | -2.83 +- 1.04 | 50.0 |

Every row is below Normal. A margin of 0 (the best mean wins) is much worse: two worlds are mostly noise, and following the noise
drops the declarations from 56 to 30 percent. From 20 to 100 the rows are within each other's noise, and the closer the margin
gets to "never override", the closer the player gets to Normal. Margin 30, the first of that plateau, was fixed; it was chosen
before the decision range was played, and a larger margin would only have moved the player towards Normal.

## The head-to-head numbers

Release, `BagiMahjongArena --jobs=14`, `--focus=normal,normal:searchWorlds=<S>,searchCandidates=4,searchMargin=30 --others=normal`,
so the paired row is the search player against Normal on the same walls (4000 hands per player for 1000 seeds, 1000 for 250). Each
run was played once, as it stands, with the knobs and the budget fixed before. The wall time is that of the run on a 14-core
machine that was shared with other sessions. The full reports are the working files of the entry, not committed; every number
below is from them.

| range | worlds | seeds | points/hand (paired) | wins % (paired) | wall time |
|---|---|---|---|---|---|
| decision, `--first=30000` | 2 (1x) | 1000 | -3.07 +- 3.28 | -1.45 +- 0.95, significant | 45 s |
| confirmation, `--first=60000` | 2 (1x) | 1000 | -3.38 +- 3.44 | -1.55 +- 0.99, significant | 51 s |
| decision | 8 (4x) | 1000 | +0.56 +- 3.04 | +0.07 +- 0.86 | 181 s |
| confirmation | 8 (4x) | 1000 | -0.62 +- 2.77 | -0.23 +- 0.85 | 220 s |
| decision | 32 (16x) | 250 | -2.37 +- 6.31 | +0.20 +- 1.78 | 196 s |
| confirmation | 32 (16x) | 250 | +5.15 +- 5.78 | +0.50 +- 1.65 | 175 s |

Wins of the search player in its 4000 hands: 23.52 % (decision) and 23.43 % (confirmation) against Normal's 24.98 % (a fair share is
25); with 8 worlds 25.05 % and 24.75 %; with 32 worlds 25.10 % and 25.40 % (on 1000 hands each, interval about +-1.7). The
declared share of the search player at 1x was 52.75 % and 54.45 % against Normal's 54.50 % and 57.23 %.

**Against three random seats** (`--others=random`, `--first=30000 --seeds=250`, 1x, 11 s), the condition that the search is not
worse than Normal there:

| player | wins % | points/hand |
|---|---|---|
| normal | 81.40 +- 2.51 | 158.38 +- 11.21 |
| search 2 x 4, margin 30 | 79.60 +- 2.57 | 149.16 +- 9.69 |
| paired difference | -1.80 +- 2.51 | -9.22 +- 11.47 |

Neither paired difference is significant.

## The rule applied

The rule was fixed in the plan of the entry before any number was seen. **Switch** needs, on the shipped budget: (1) on both the
decision range and the confirmation range the paired difference of points a hand and of wins % significant and positive; (2) pooled
over the two ranges at least +5 points a hand and +1.5 points of wins; (3) not significantly worse than Normal against three random
seats; (4) the Debug time rule. **Marginal** is significant on both ranges but under the pooled numbers; anything else is no switch.
The 4x and 16x runs are for the record, to say whether compute was the limit; they do not enter the rule.

1. Condition (1) fails. At the shipped worlds the points are not significant on either range (-3.07 +- 3.28 and -3.38 +- 3.44
   include 0) and the wins are significant but **negative** on both (-1.45 +- 0.95 and -1.55 +- 0.99).
2. Condition (2) fails. The pooled difference over the two ranges (the mean of the two, 1000 seeds each) is -3.2 points a hand and
   -1.5 points of wins, far from +5 and +1.5. (Pooled intervals are computed from the two rows, not an arena output:
   about +-2.4 points and +-0.7 wins, so the pooled loss is itself outside 0.)
3. Condition (3) holds: -9.22 +- 11.47 points and -1.80 +- 2.51 wins against three random seats, neither significant.
4. Condition (4) holds on the observed worst of 248 ms (the smaller of two runs of each of 727 decisions), with the caveat above.
5. "Marginal" needs a significant positive result on both ranges; there is none. So the outcome is **no switch**, not marginal.

No range was replayed with other knobs, and no range or budget was chosen after a result.

## What the numbers do and do not show

- At the budget the time rule allowed, search is **a little worse than Normal**, and the wins are significantly so on both ranges.
  This is not noise: the exploration range shows the same sign for every margin and every shape tried.
- **More compute does not show a gain at the intervals reached.** At 4 times the worlds the pooled paired difference is about
  0.0 +- 2.1 points and -0.1 +- 0.6 wins; the +5 points of the rule is far outside it. At 16 times, on 250 seeds a range, the
  two ranges disagree (-2.37 and +5.15 points) and the pooled difference is about +1.4 +- 4.3 points and +0.4 +- 1.2 wins (computed
  from the two rows, not an arena output). That interval **cannot exclude** a gain of up to about +5 points a hand or +1.5 wins, the size the rule asks, nor a
  loss of several points: 500 seeds are too few to tell. Halving that interval takes four times the seeds; at 16 times
  the worlds a run costs about 200 s per 250 seeds on 14 cores, about 13 minutes per 1000 seeds.
- The one trend in the data is the one to expect from the margin: with few worlds the player is Normal plus noise, and more worlds
  bring it back from -3 to about 0. It is not seen above 0.
- Why is not shown by these runs. The probable reasons, which this entry did not test: Normal's lowest-shanten-then-acceptance
  play is already near a local optimum for speed in these rules (the win base is 20 and most wins score 20 to 39, the earlier
  Hard-lever measurements found the same), the rollout policy is Normal itself, so a rollout can only prefer what Normal would
  have done later, and the sample of the opponents is wrong where it matters (the hands of declared opponents, the pile order).
- The cost is real: 9.87 ms against 74 us a decision in Release, and 248 ms worst in Debug at 8 rollouts, which was the whole time
  budget of a step then. A stronger search at a budget a frame can afford is not in sight on this evidence.

**What would make search win** (for the owner, not built): a rollout policy or an evaluation that differs from the policy being
improved (the search over Normal plays Normal against itself); a sample of the opponents' hands that knows the waits of declared
hands exactly; a win-rate objective compared with the points one; and many more rollouts, which is only possible off the frame
(a worker thread) or with a faster rollout; the arena already plays the worlds of one decision on many cores ("One decision on
many cores"); in the game, only one thread plays them. Each of these is a separate entry; none was tried here. The ceiling of a
sample of the opponents' hands that is exact (and of the other kinds of knowledge) is measured in "The oracle ladder: ceilings
above Normal" ("The record"): exact hands give +0.99 points a hand at the shipped budget and +3.73 (+4.91 at margin 10, with fewer
wins) at 8 worlds, a narrow ceiling, not a gain an honest sample would get.

## One decision on many cores

The worlds of a decision do not depend on each other, so the arena can play them on several threads and get the same bytes.
`SearchRun` (`ComputerSearch.h`) has `PlayWorld(i)` (const: world `i` and its rollouts, as one row of points a candidate),
`Finish(worlds)` (the played worlds, summed in world order) and `RunWorlds(loop)` (a loop the tool gives: `body(i)` for every world
in any order on any threads, then `Finish`); `Step()` plays the same code, so the answer is the same whatever the order or the number
of threads. `Game/` starts no thread, and the game stays single-threaded (a thinking seat on several threads is not built, and the
web build has none). The loop of the arena is `WorldThreads` (`Arena/ArenaWorlds.h`: a pool of `threads - 1` threads and the
caller, one `ForEach` at a time). The split: `--jobs=N` is N threads in all; `min(N, seeds)` seed threads each own
`N / seedThreads` threads for the worlds of their search decisions, so the worlds level appears only when there are fewer seeds
than cores (`docs/bot-arena.md`, "Threads").

The same job in Release at each `--jobs`, the wall time of the whole run, the best of 3 (the three runs of a row were within 4 %
of each other), on a machine with 14 logical cores (10 performance and 4 efficiency)
that the other sessions left at 85 to 90 % idle before each run:

```bash
$A --seeds=1 --first=4000 --others=normal --focus=normal:searchWorlds=256,searchCandidates=4,searchMargin=30 --jobs=N
```

| `--jobs` | wall time | speedup | per thread |
|---|---|---|---|
| 1 | 66.6 s | 1.00 | 100 % |
| 2 | 34.5 s | 1.93 | 96 % |
| 4 | 17.7 s | 3.77 | 94 % |
| 8 | 9.2 s | 7.26 | 91 % |
| 10 | 7.8 s | 8.55 | 85 % |
| 14 | 6.8 s | 9.75 | 70 % |

All 33 reports of the runs made for this table (the quiet sets and the loaded one) are byte for byte the same. One seed
is four hands, each decision 256 worlds x up to 4 candidates. The speedup follows the threads while they are performance cores
(91 % of the line at 8) and falls below the 14 cores because four of them are efficiency cores, each world is played whole, so the
end of every decision waits for the slowest thread, and many decisions have fewer than 4 candidates. Time it on a quiet machine: a
first set of these runs, while other sessions ran their tests, gave 15 s at `--jobs=14`, slower than at 8.

## The cost of a rollout

The entry `mahjong-search-arena` asked whether the containers of a rollout should move into a scratch arena
(`engine/src/Modules/BECore/Memory/ScratchArena.h`), and measured first (2026-11-27).

**VERDICT: stop. The rollouts stay on the heap.** The allocator takes **2.6 %** of the rollout time on one thread and **3.7 %** on
14 threads. The rule, fixed before any number was seen: the arena is worth building when the larger share is at least 20 %. Removing
the allocator entirely would make rollouts `1 / (1 - p)` times faster, here at most **1.04** times (1.25 at the threshold), and
4 times the worlds only brought the search player from behind Normal to level with it ("The head-to-head numbers"). That is too
little for a change of the container types across the computer player.

**The setup.** Apple M4 Pro (14 logical cores: 10 performance, 4 efficiency), macOS 26.2, Apple clang 17.0.0; the commit `6bb256c`,
engine `0b8a5b781`; the preset `macos-release` (`-O3`, the engine's profiler off). The work is `tests/ComputerSearchCostTest.cpp`:
12 fixed decisions (8 own turns early, in the middle and late in a hand, and 4 claim windows), at most 4 candidates each,
`BeginSearchOver` and `RunWorlds`; 128 worlds are 5120 rollouts. Other sessions were building and testing on the machine.

```bash
cmake --preset macos-release && cmake --build --preset macos-release --target MahjongTests
cd build/macos-release      # the test binary finds the sources from here
# rollouts per second: 5 runs of this case and 5 of DISABLED_EveryCore
bin/MahjongTests --gtest_also_run_disabled_tests --gtest_filter=ComputerSearchCostTest.DISABLED_OneThread
# allocations: this case and DISABLED_OneThreadTwiceTheWorlds, each with the counting library
DYLD_INSERT_LIBRARIES=<library> bin/MahjongTests --gtest_also_run_disabled_tests --gtest_filter=ComputerSearchCostTest.DISABLED_OneThread
# the share: 3 samples of this case and 3 of DISABLED_EveryCore
bin/MahjongTests --gtest_also_run_disabled_tests --gtest_filter=ComputerSearchCostTest.DISABLED_OneThread --gtest_repeat=1000 &
/usr/bin/sample $! 30 1 -mayDie -file one.txt; kill $!
```

**The allocator share `p`** is read from the call graphs of `sample` (every millisecond for 30 s), three per thread count, the median.
Counted are the samples with a `SearchRun::` frame on the stack, without those waiting on a condition variable (idle threads of the
pool). Of them, the allocator's are those with a frame in `libsystem_malloc.dylib`, an `operator new` / `operator delete`, or
`EngineAllocator::allocate` / `deallocate` anywhere on the stack.

**The counts** come from a library kept outside the repository: it sets the `malloc_logger` hook of libmalloc, counts allocations,
reallocations, frees and requested bytes in atomic counters, and prints them at exit. It counted a scratch program's known work
(`new` and `delete`, over-aligned `new`, `std::vector` growth, `realloc`, on 5 threads) exactly, above that program's empty run. A
number per rollout is the difference between the two one-thread cases over the 5120 rollouts between them, so the setup cancels.
Two runs of each case gave identical counts.

| what | one thread | 14 threads |
|---|---|---|
| rollouts per second, median of 5 (min .. max) | 519 (286 .. 540) | 3355 (2151 .. 4806) |
| allocator share `p`, median of 3 | **2.61 %** | **3.73 %** |
| the three samples | 2.79, 2.61, 2.55 % | 3.41, 3.80, 3.73 % |
| counted samples in each of them | about 25 500 | about 293 000 to 297 000 |
| ceiling speedup `1 / (1 - p)` | 1.027 | 1.039 |

| per rollout | |
|---|---|
| allocations (and as many frees; no `realloc`) | **2659** |
| bytes requested | **19 972** (7.5 an allocation on average) |

The rollouts per second are those of this machine on battery under the load of other sessions (one-minute load average 4.9 to
18.6 before the runs; the two runs of each case at a load near 5 gave 540 and 534, and 4806 and 4330): compare them only with a
run of the same machine in the same state. The counts and the samples were taken earlier on mains power, at a load of 6 to 16. A
later change of the containers must keep the values, which the checksum of a case shows: `046377762b300e77` for 128 worlds at 1 and
at 14 threads, `9a80ef5d7f8b5c65` for 256.

These numbers and the table "Who allocates" are of the commit named in "The setup": since the entry `mahjong-frame-allocs` the set
lists of `VisitSplits` / `IsWinningShape` and the list of `ImprovingTiles` in `AcceptanceOf` allocate no more.

**Who allocates:** the nearest function of `BECore` above each allocator frame, the ten with the most samples on one thread (percent
of the allocator's samples):

| function | holds | one thread | 14 threads |
|---|---|---|---|
| `VisitSplits` | the growth of the list of sets of a hand reading (`HandShape.cpp`) | 27.1 | 25.3 |
| `ImprovingTiles` | the list of improving tiles it returns | 19.2 | 18.3 |
| `IsWinningShape` | the list of sets again (its walk is inlined here) | 16.8 | 14.6 |
| `HandModel::LegalActions` | the list of legal actions | 6.0 | 8.4 |
| `ComputerTable::BeginStep` | the `TableView` of a step, which lives here | 5.4 | 5.8 |
| `MakeTableView` | the copies of the public table | 4.4 | 4.1 |
| `FindLowestShanten` | the kinds of the lowest shanten | 3.2 | 2.9 |
| `RateDiscard` | the improving tiles of one discard, used here | 2.6 | 2.9 |
| `FindBestDiscards` | the best candidates | 2.5 | 2.7 |
| `HandModel::Discard` | the pile and the moves of the hand | 1.6 | 1.5 |

(On 14 threads `PickBest`, with 2.0, comes before `HandModel::Discard`.) The first three, short lists made while a hand is read, are
about 60 % of the allocator's time, so about 2 % of a rollout.

**Not in `p`:** the copying, filling and growing of the containers outside the allocator's own frames, the effect of scattered blocks
on the caches, and the call stubs in front of the allocator (under 0.4 % of the samples). Where the time goes instead: the shanten
search (`Searcher::Walk` in `Shanten.cpp`) is the top of the stack in 79 % of the counted samples on one thread and 77 % on 14.
A table lookup has replaced that search since ("The shanten table").

## The shanten table

The entry `mahjong-shanten-table` replaced the search above by lookups (2026-12-01). `Shanten` combines what each suit and the honours
offer a hand, read from `ShantenTables` (`Game/ShantenTable.h`), and a caller that rates one tile more or less looks up the changed
group only (`ShantenHand`).

**The setup.** Apple M4 Pro (14 logical cores), macOS 26.2, Apple clang 17.0.0, mains power; "before" is the commit `8c89ac8`,
"after" `f1bffb4`, engine `f358a4955`; the preset `macos-release`, every arena run on one thread. Other sessions were building and
testing on the machine (one-minute load average 16 to 53 during the series below), so a number compares only with its neighbour: the
two builds ran in turn, five runs each.

```bash
cmake --preset macos-release && cmake --build --preset macos-release --target BagiMahjongArena MahjongTests
cd build/macos-release
bin/BagiMahjongArena --focus=normal --others=normal --seeds=60 --time
bin/BagiMahjongArena --focus=easy --others=easy --seeds=60 --time
bin/BagiMahjongArena --focus=normal:searchWorlds=2,searchCandidates=3 --others=normal --seeds=6 --time
bin/MahjongTests --gtest_also_run_disabled_tests --gtest_filter=ComputerSearchCostTest.DISABLED_OneThread
```

| median of 5 (min .. max) | before | after | faster |
|---|---|---|---|
| Normal focus, `us per decision` | 88.59 (65.76 .. 106.00) | 41.51 (38.30 .. 59.31) | 2.1 |
| the same table, the three other Normal seats | 86.02 (65.39 .. 94.83) | 7.01 (6.74 .. 8.70) | 12 |
| Easy focus | 31.90 (28.79 .. 74.01) | 27.22 (26.07 .. 29.38) | 1.2 |
| the same table, the three other Easy seats | 30.63 (28.73 .. 77.41) | 6.60 (6.58 .. 7.09) | 4.6 |
| search focus, `us per decision` | 11 379 (7 971 .. 23 609) | 1 844 (1 608 .. 2 159) | 6.2 |
| cost case, rollouts per second | 470 (219 .. 539) | 2446 (1540 .. 3520) | 5.2 |

An earlier series at a load of 59 to 100 gave the same picture (Normal focus 85.79 to 41.30, its other seats 87.72 to 7.63, search
9 786 to 1 758, rollouts 415 to 2822).

**The first decision pays for the tables.** `--time` charges the one build of a process to the first decision of the first player,
which shows as its `slowest us` (80 to 100 ms in most runs). Over a short run that is most of the focus player's mean. Without the
slowest decision (`(mean * decisions - slowest) / (decisions - 1)`, median of the five): Normal 83.17 to 6.95 us, Easy 30.65 to
6.62, search 11 125 to 1 341.

**Same choices.** Without `--time` the reports of `--focus=normal,easy --others=normal --seeds=200`, of
`--focus=normal:searchWorlds=2,searchCandidates=3 --others=normal --seeds=24` and of
`--focus=normal:ownDrawsDepth=1,normal:weighted=1 --others=normal --seeds=24` are byte for byte those of "before", and the cost case
keeps its checksum `046377762b300e77`.

**The same numbers.** `ShantenTableTest.DISABLED_EveryGroupOfAHandHasTheNumberOfTheSearch` (Release, 5 to 11 s on the loaded machine)
compared the tables with the old search, which the tests keep (`tests/ShantenReference.h`), for every group of at most 14 tiles in
each of the four places, each also with a fifth copy where a kind is held four times (2 200 167 hands), and for 1 000 000 seeded
mixed hands of 0 to 15 tiles, each with 0 to 4 melds: no difference.

**Memory and build time.** An object is 2 100 128 bytes of zero-initialised static storage (the arena's `__bss` grew by as much, its
`__data` not at all), 142 profile ids, built once on first use with no heap allocation
(`ShantenTableTest.DISABLED_BuildTimeAndSize`): 83 to 91 ms in Release (147 to 216 ms at a load of 50 to 64), 413 to 626 ms in Debug
(675 to 1348 ms at that load). The web build links with it (`web-release-stats`); the build time in a browser and on a phone is not
measured.

**Where the time goes now.** One `/usr/bin/sample` (every millisecond for 20 s, about 15 500 samples) of the arena with
`--seeds=100000` on the Normal focus and one with `--seeds=2000` on the search focus. For comparison, in the entry's profile of the
search focus (`--seeds=24`, the commit `fb4bbc8`, Time Profiler) the old search was the top of the stack in 80.8 % of the samples.

| percent of the samples | Normal focus | search focus |
|---|---|---|
| frames of `Shanten.cpp` and `ShantenTable.cpp`, inclusive | 8.1 | 6.8 |
| the same, top of the stack | 4.5 | 3.6 |
| with all of `FindLowestShanten`, where the lookups are inlined | 9.7 | 8.4 |
| `IsWinningShape` (with `VisitSplits`) and `IsWaiting`, top of the stack | 66 | 68 |

**A memo of one decision: not built.** The rule, fixed before the numbers: a memo of the hands already asked within one `DecideTurn`
or `DecideClaim` can save at most `S * R` of the time, `S` the share of the samples inside the lookups and `R` the share of the calls
that repeat a hand and meld count of the same decision, summed over `FixedImprovingTiles` and the other lookups; it is worth building
when that ceiling reaches 5 % on the Normal or the search focus. `R` came from a counter that was not committed (200 seeds of the
Normal focus, 12 of the search focus).

| | Normal focus | search focus |
|---|---|---|
| `FixedImprovingTiles`: calls, `R`, `S` | 150 592, 0.32 %, 7.9 % | 348 247, 0.30 %, 6.6 % |
| other lookups: calls, `R`, `S` | 304 172, 0.34 %, 1.8 % | 678 579, 0.32 %, 1.8 % |
| ceiling, the sum of `S * R` | **0.03 %** | **0.03 %** |

## Reproducing

```bash
cmake --preset macos-release && cmake --build --preset macos-release --target BagiMahjongArena
A=build/macos-release/bin/BagiMahjongArena
$A --first=30000 --seeds=1000 --jobs=14 --others=normal \
   --focus=normal,normal:searchWorlds=2,searchCandidates=4,searchMargin=30         # decision range (45 s)
$A --first=60000 --seeds=1000 --jobs=14 --others=normal --focus=normal,normal:searchWorlds=2,searchCandidates=4,searchMargin=30
$A --first=30000 --seeds=250  --jobs=14 --others=random --focus=normal,normal:searchWorlds=2,searchCandidates=4,searchMargin=30
```

`searchWorlds=8` and `searchWorlds=32` are 4 times and 16 times (the 32-world runs used `--seeds=250` on both ranges).
The Debug times of this page need the Debug arena (`build/macos-debug/bin/BagiMahjongArena`) at `--jobs=1`.

## What was decided

Outcome B of the plan (the first entry): **no `Hard` level**, the match log and the control API unchanged (a level `hard` is still
refused). The scale has since become one of numbers, now 1..8 (`mahjong-search-levels`, "Levels" below), and still no level searches. The search stays
in the tree as the three knobs of `LevelProfile` (`searchWorlds`, `searchCandidates`, `searchMargin`), off in every level, which the arena can set from the command line
(`normal:searchWorlds=8`) for the next experiment. `kSearchWorlds`, `kSearchCandidates` and `kSearchMargin` (`ComputerLevel.h`) are
the budget that fitted the Debug rule of then and are used by no level. The Hint advice stays Normal. A search seat plays a whole 4-hand match
legally in `ComputerMatchTest`, so the code is kept working. The ideas that might make it win are listed under "What would make
search win" above; none is built.

## Levels

The entry `mahjong-search-levels` fills the scale 1..10 (`ComputerLevel.h`) and measures it. This section is its record, added as the
work goes; the verdict above is the first entry's and stays as history. Rules fixed before any number was seen: the opponents are
three Normal seats (`--others=5`); the **knobs are tuned only on the exploration range** (`--first=4000`, 1000 seeds); the decision
range is `--first=100000` and the confirmation range `--first=130000` (1000 seeds each, played once as they stand); a level is
"stronger than the level below" only when, on **both** the decision and the confirmation range, the paired difference of points a
hand and of wins % is significant and positive and the pooled (mean of the two) difference is positive; anything else is reported as
"not significantly above" (this was the rule until 2026-12-01; since then the owner's criterion is the points a hand alone, the
wins reported as the price: "Whole-hand plans: the study", "The large run: the verdict"). All runs below are Release, `--jobs=14`, `A=build/macos-release/bin/BagiMahjongArena`, on a machine shared with
other sessions (the wall times are indicative).

The weights tuned by self-play (`docs/bot-weights.md`) were judged by this rule on these two ranges and are **not stronger than Normal**: more points a hand, no more wins ("The judged run (stage 4)" there). That is the verdict of the old rule; read by points a hand (the owner's criterion since 2026-12-01) they pass, and they are in level 7 (`docs/bot-weights.md`, "By points a hand"; this page, "Level 7: level 6 with the self-play weights").

**Level 6 since 2026-12-01** is the chooser of the one-suit plan by the hand, judged by points a hand on two fresh ranges
("Whole-hand plans: the study", "The chooser by the hand"); level 7 is it with the self-play weights ("Level 7: level 6 with the
self-play weights"); level 8, the top of the scale, is the trained network under the classic rules (`docs/bot-net.md`, "Level 8 in
the game") and level 7 that decides once under every other ("Level 8: level 7 that decides once"). The tables of this section are
the scale as it was then, levels 9 and 10 included.

### Levels 1..5 against three Normal seats (step 1: the scale today)

```bash
$A --first=4000   --seeds=1000 --jobs=14 --others=5 --focus=1,2,3,4,5      # exploration (6.3 s)
$A --first=100000 --seeds=1000 --jobs=14 --others=5 --focus=1,2,3,4,5      # decision (5.6 s)
$A --first=<r> --seeds=1000 --jobs=14 --others=5 --focus=1,2               # the adjacent pairs, also 2,3  3,4  4,5
```

Wins % and points a hand with the 95 % interval (4000 hands per level); the interval of Normal is 0 on points by the mirror identity
(on the decision range one of the 1000 walls was drawn for all four rotations, so its wins are 24.98 %, not 25.00):

| level | exploration wins % | exploration points/hand | decision wins % | decision points/hand |
|---|---|---|---|---|
| 1 | 7.33 +- 0.78 | -47.92 +- 2.85 | 7.17 +- 0.75 | -47.47 +- 3.10 |
| 2 | 13.47 +- 0.95 | -31.52 +- 3.37 | 13.68 +- 0.94 | -31.59 +- 3.22 |
| 3 | 17.45 +- 1.02 | -19.92 +- 3.46 | 18.57 +- 1.05 | -17.26 +- 3.60 |
| 4 | 21.95 +- 1.02 | -8.24 +- 3.51 | 21.77 +- 1.04 | -8.99 +- 3.69 |
| 5 (Normal) | 25.00 +- 0.00 | 0.00 +- 0.00 | 24.98 +- 0.05 | 0.00 +- 0.00 |

The numbers the entry quoted (6.7 / 12.8 / 17.8 / 23.3 / 25 %) were 300 seeds; on 1000 seeds the wins are 7.3 / 13.5 / 17.5 / 22.0 /
25.0 on the exploration range and 7.2 / 13.7 / 18.6 / 21.8 / 25.0 on the decision range. The paired difference of each level to the one
below (`--focus=<k>,<k+1>`, same walls; every row significant):

| step | exploration points/hand | exploration wins % | decision points/hand | decision wins % |
|---|---|---|---|---|
| 1 to 2 | +16.39 +- 3.01 | +6.15 +- 0.90 | +15.88 +- 3.35 | +6.50 +- 0.91 |
| 2 to 3 | +11.60 +- 3.20 | +3.98 +- 0.99 | +14.33 +- 3.16 | +4.90 +- 0.98 |
| 3 to 4 | +11.68 +- 3.49 | +4.50 +- 1.03 | +8.26 +- 3.13 | +3.20 +- 0.94 |
| 4 to 5 | +8.24 +- 3.51 | +3.05 +- 1.02 | +8.99 +- 3.69 | +3.20 +- 1.04 |

Each step is significant on both ranges (the confirmation range is not played for levels 1..5 in this step: WP 4 plays the shipped
scale on it). The steps shrink towards Normal (16, 12-14, 8-12, 8-9 points). The skip-knob levels differ from Normal visibly: at
level 1 declared hands are 18 % of the hands against 56 % of Normal (the declaration skip is the biggest knob), 32 % at level 2, 40-42
% at level 3, 47-50 % at level 4. Their drawn share is 0.1 to 0.6 %, like Normal's.

### The search as a weakening of Normal (step 2: exploration only)

`5:searchWorlds=W,searchCandidates=4,searchMargin=M` for W in {2, 4, 8} and M in {0, 10, 30}: the search of
`docs/bot-search.md` ("The design") with the Normal rollout, played against three Normal seats, each row paired with Normal (the
first focus player, same walls). Candidates are 4 as in `kSearchCandidates`. Exploration range, 1000 seeds, the three margins of a
shape in one run:

```bash
for W in 2 4 8; do
  $A --first=4000 --seeds=1000 --jobs=14 --others=5 \
     --focus=5,5:searchWorlds=$W,searchCandidates=4,searchMargin=0,5:searchWorlds=$W,searchCandidates=4,searchMargin=10,5:searchWorlds=$W,searchCandidates=4,searchMargin=30
done                                                                       # 180 s, 340 s, 586 s of wall time
```

| worlds | margin | wins % | points/hand | declared % | drawn % | avg win score | paired points/hand | paired wins % |
|---|---|---|---|---|---|---|---|---|
| 2 | 0 | 11.75 +- 0.95 | -34.73 +- 3.32 | 29.68 | 0.38 | 45.62 | -34.73 +- 3.32 sig. | -13.25 +- 0.95 sig. |
| 2 | 10 | 21.12 +- 1.07 | -6.79 +- 3.90 | 48.40 | 0.28 | 47.18 | -6.79 +- 3.90 sig. | -3.88 +- 1.07 sig. |
| 2 | 30 | 23.32 +- 0.93 | -2.79 +- 3.09 | 52.83 | 0.05 | 45.76 | -2.79 +- 3.09 | -1.68 +- 0.93 sig. |
| 4 | 0 | 11.95 +- 0.96 | -31.51 +- 4.08 | 28.23 | 0.47 | 50.13 | -31.51 +- 4.08 sig. | -13.05 +- 0.96 sig. |
| 4 | 10 | 20.68 +- 1.12 | -10.25 +- 3.71 | 45.48 | 0.25 | 45.83 | -10.25 +- 3.71 sig. | -4.33 +- 1.12 sig. |
| 4 | 30 | 24.15 +- 0.84 | -1.70 +- 2.82 | 55.12 | 0.10 | 45.03 | -1.70 +- 2.82 | -0.85 +- 0.84 sig. |
| 8 | 0 | 12.20 +- 1.00 | -30.00 +- 3.92 | 29.90 | 0.20 | 51.11 | -30.00 +- 3.92 sig. | -12.80 +- 1.00 sig. |
| 8 | 10 | 19.52 +- 1.09 | -11.57 +- 3.77 | 45.55 | 0.10 | 46.13 | -11.57 +- 3.77 sig. | -5.47 +- 1.09 sig. |
| 8 | 30 | 24.30 +- 0.84 | -1.63 +- 2.66 | 55.38 | 0.07 | 45.22 | -1.63 +- 2.66 | -0.70 +- 0.84 |

(Normal: 25.00 %, 0 points, 55.77 % declared, 45.46 average win score.) The 2 x 4 rows are those of the table "The margin" above
(the same command line and range, so the same bytes); all nine variants are listed, none was left out. Nine rows are nine tries on
one range, so one marginal "significant" in them is not news; none is read alone.

Reading, for the ladder (not yet a decision):

- **The margin is the dial; the worlds are not.** At margin 0 more worlds move the points from -34.7 to -30.0 and the wins not at
  all (-13.3, -13.1, -12.8); at 10 more worlds do not help, the points drift down (-6.8, -10.3, -11.6, within each other's intervals). Only at margin 30 do more worlds
  bring the player to Normal (-2.8, -1.7, -1.6 points), which is "mostly keeps Normal's own choice". So the strength of a search player of
  this kind is set by how often it overrides Normal at all, and the extra worlds only cost time.
- **Strength against the skip levels** (wins % and points, exploration): margin 0 (12 %, -30 to -35) lies at level 2 (13.5 %, -31.5);
  margin 10 (19.5 to 21.1 %, -6.8 to -11.6) lies at level 4 (22.0 %, -8.2), above level 3 (17.5 %, -19.9); margin 30 (23.3 to 24.3
  %, -1.6 to -2.8) lies between level 4 and Normal, and its paired difference to Normal is not significant on points at any W. No
  variant lies at level 3, or between 1 and 2; margin 5 or 20 were not tried (the dial between 0 and 10 and between 10 and 30 is
  untried, by the rule that nothing is added after a result).
- **Not the same kind of weakness.** The skip levels get weaker by skipped declarations, passed claims and a worse tile
  (`declared %` 18 / 32 / 40 / 47 against 56). The search variants at margin 0 also declare rarely (28 to 30 %, like level 2) and win
  with a higher average score at 4 and 8 worlds (50 to 51 against 45): the noise drops declarations too, so a person who counts
  declarations sees the same thing as at level 2. At margin 10 and 30 the declared share is 45 to 55 %, close to Normal's, and the
  weakness is in the discard and claim choices, which are not visible as a missing declaration: these two margins differ in kind
  from the skip knobs, and are the candidates for a level 4 (margin 10) and an extra step between 4 and 5 (margin 30, whose
  paired points interval includes 0 so its order against Normal is not established by this range).
- **The time rule decided the shape.** Only 2 x 4 (8 rollouts a decision) fitted the 0.3 s Debug rule of "The budget" (248 ms);
  4 x 4 and 8 x 4 were 469 and 757 ms there. 4 and 8 worlds were for the record only, and the 2 x 4 rows were the only candidates for a
  level: M=10 for a level 4 (about its strength), M=30 for a step between 4 and 5, M=0 as a level 2 whose weakness is not a coin
  but is as visible as level 2's in declarations. Whether any of them is a better ladder than the skip levels (smoother, each
  step significant) is not known from this range: WP 3 decides, and every step it uses is measured by WP 4 on the decision and
  confirmation ranges.

### Above Normal (step 3: is there a search profile inside the time rule that beats Normal?)

The question of the top of the scale (levels 6..10). Fixed before any number was seen: shapes worlds x candidates in {2 x 4, 4 x 2, 3 x 3} (at most 12 rollouts a decision), margin in {30, 60, 100}, nine variants against three Normal seats on the exploration range, each paired with Normal; the Debug time of each shape (a shape whose slowest decision is over 0.3 s is out); the best one or two by the paired points a hand go to the decision range; the confirmation range is played only if the decision range is significantly positive on points **and** wins. Every variant is listed, none was left out.

```bash
for S in "2 4" "4 2" "3 3"; do set -- $S                        # W=$1, C=$2
  $A --first=4000 --seeds=1000 --jobs=14 --others=5 \
     --focus=5,5:searchWorlds=$1,searchCandidates=$2,searchMargin=30,5:searchWorlds=$1,searchCandidates=$2,searchMargin=60,5:searchWorlds=$1,searchCandidates=$2,searchMargin=100
done                                                            # 177 s, 190 s, 183 s of wall time
```

Exploration range, 1000 seeds (Normal: 25.00 %, 0 points, 55.77 % declared, 45.46 average win score); "sig." is the arena's `significant`:

| worlds x cand. | margin | wins % | points/hand | declared % | paired points/hand | paired wins % |
|---|---|---|---|---|---|---|
| 2 x 4 | 30 | 23.32 +- 0.93 | -2.79 +- 3.09 | 52.83 | -2.79 +- 3.09 | -1.68 +- 0.93 sig. |
| 2 x 4 | 60 | 23.52 +- 0.88 | -3.29 +- 3.07 | 53.60 | -3.29 +- 3.07 sig. | -1.48 +- 0.88 sig. |
| 2 x 4 | 100 | 23.90 +- 0.87 | -2.06 +- 2.93 | 54.60 | -2.06 +- 2.93 | -1.10 +- 0.87 sig. |
| 4 x 2 | 30 | 24.35 +- 0.83 | -1.51 +- 2.73 | 55.12 | -1.51 +- 2.73 | -0.65 +- 0.83 |
| 4 x 2 | 60 | 24.32 +- 0.81 | -1.43 +- 2.58 | 55.27 | -1.43 +- 2.58 | -0.68 +- 0.81 |
| 4 x 2 | 100 | 24.35 +- 0.81 | -1.38 +- 2.58 | 55.35 | -1.38 +- 2.58 | -0.65 +- 0.81 |
| 3 x 3 | 30 | 24.32 +- 0.85 | -0.85 +- 2.89 | 54.85 | -0.85 +- 2.89 | -0.68 +- 0.85 |
| 3 x 3 | 60 | 24.38 +- 0.82 | -0.94 +- 2.66 | 55.23 | -0.94 +- 2.66 | -0.62 +- 0.82 |
| 3 x 3 | 100 | 24.32 +- 0.81 | -1.06 +- 2.66 | 55.30 | -1.06 +- 2.66 | -0.68 +- 0.81 |

All nine are below Normal on points and on wins; none is above 0 even by its sign. The 2 x 4 / 30 row is the same bytes as in WP 1's table. The margin does not matter from 30 on (the rows of a shape are within each other's noise; they only move towards Normal's declared share); the shape matters a little (4 x 2 and 3 x 3 are closer to Normal than 2 x 4, whose wins are significantly below).

**Debug time of the shapes** (Debug arena at `--jobs=1 --time`, `--others=5`, seeds 4000 .. 4015, margin 30, each decision timed with a temporary stderr print that was not committed; two runs, the smaller time of each decision, as in "The budget"; the machine was otherwise quiet):

```bash
$A --first=4000 --seeds=16 --jobs=1 --time --others=5 --focus=5:searchWorlds=<W>,searchCandidates=<C>,searchMargin=30     # twice
```

| worlds x candidates | decisions | worst decision | mean decision |
|---|---|---|---|
| 2 x 4 | 726 | 237 ms | 65 ms |
| 4 x 2 | 704 | 246 ms | 74 ms |
| 3 x 3 | 710 | 261 ms | 75 ms |

All three are under 0.3 s on this sample, so none is out by the rule as written. (The single raw worst of a run was 238 / 300 ms for 2 x 4 and 285 / 274 and 267 / 261 ms for the others; "The budget" measured 314 and 319 ms for 4 x 2 and 3 x 3 under a loaded machine and with margin 0. 261 ms is a worst observed, not a bound: see "The budget".)

**The best two by the paired points** are 3 x 3 / 30 (-0.85) and 3 x 3 / 60 (-0.94). They, and for the record 8 worlds x 4 candidates / 30 (over the time rule: 469 to 757 ms in Debug, "The budget"), were played once on the decision range, 1000 seeds:

```bash
$A --first=100000 --seeds=1000 --jobs=14 --others=5 \
   --focus=5,5:searchWorlds=3,searchCandidates=3,searchMargin=30,5:searchWorlds=3,searchCandidates=3,searchMargin=60,5:searchWorlds=8,searchCandidates=4,searchMargin=30     # 376 s
```

| variant | wins % | points/hand | paired points/hand | paired wins % |
|---|---|---|---|---|
| 3 x 3 / 30 | 25.15 +- 0.89 | 2.01 +- 2.92 | +2.01 +- 2.92 | +0.17 +- 0.89 |
| 3 x 3 / 60 | 25.15 +- 0.85 | 1.15 +- 2.86 | +1.15 +- 2.86 | +0.17 +- 0.86 |
| 8 x 4 / 30 (record, over the time rule) | 24.98 +- 0.86 | 1.08 +- 2.93 | +1.08 +- 2.93 | +0.00 +- 0.87 |

(Normal on this range: 24.98 % wins, 0 points.)

**Verdict: no search profile inside the time rule is stronger than Normal.** Neither of the two on the decision range is significant on points or on wins, so by the rule written first the confirmation range is not played (a result that is not positive on the decision range cannot pass "both ranges"). The decision-range signs are positive, the exploration-range signs of the same variants were negative; the mean of the two ranges is +0.6 points (3 x 3 / 30) and +0.1 (3 x 3 / 60), with intervals of about +-2: this is Normal's play with noise, which the first entry found. The 8 x 4 record row says the same: 2.7 times the worlds and a third more candidates than 3 x 3 (32 rollouts against 9, about 3.6 times) give +1.08 +- 2.93 and 0.00 wins, so compute inside a reasonable budget (a few times the rollouts) is not what limits the search (the rollout policy is Normal itself: "What the numbers do and do not show"). Nothing the knobs cannot say was needed; no code was changed. Consequence for the plan: levels 6..10 have no stronger profile to take, and the proposal for the top of the scale is the owner's ("Left for the owner" of the plan: leave 6..10 as Normal, re-map so that Normal is 10, or the background-search entry).

**The step after the curve, measured (own-draws value).** A rating of the discards in expected points from the seat's own draws (`ownDrawsDepth`, `ownDrawsPickWait`, no rollouts) was tried against Normal by the same rule of time and ranges: `docs/own-draws-ev.md`. No variant inside the time rule beats Normal (depth 2 is 4.4 times over 0.3 s in Debug; depth 1 loses 7 points a hand, significantly; the choice of the wait is a flat zero); no level changed. A second slice (discard wins, claims, declaration, depth 2 and 3, a faster evaluator) ended the same way: no switch, the final record is the same page.

### The profiles in the code (step 4: what `ComputerLevel.h` holds)

Decided by the rule written before the numbers (plan, WP 3), from the two sections above and nothing newly measured:

- **Level 5 is `kNormalProfile`**, unchanged (the golden scores of `ComputerLevelTest`, seeds 700..703, did not move).
- **Levels 6..10 stay `kNormalProfile`.** "Above Normal" found no search profile inside the time rule that is stronger than Normal, so no
  stronger profile is invented; they are placeholders (the owner's options for the top of the scale are in the plan's "Left for the
  owner").
- **Levels 1..4 stay the skip-knob profiles** (`kEasyProfile`, `kLevel2Profile`..`kLevel4Profile`). The rule re-cuts them from the
  search dials only if a search-weakening variant is a clearly better ladder: smoother steps, or a weakness a person cannot see through.
  Neither holds. (a) The steps: the skip ladder steps by about 16 / 12-14 / 8-12 / 8-9 points a hand, each significant on both ranges;
  the search dial is the margin (the worlds change nothing, "The search as a weakening of Normal"), and along it the strength is
  -34.7 (margin 0), -6.8 (10), -2.8 (30) points: a cliff and then a plateau, with nothing at level 3 and nothing between 0 and 10
  (margins 5 and 20 were not in the grid, and by the rule nothing is added after a result). The margin 30 variant is not even
  significantly below Normal on points. (b) The invisibility: margin 0 declares 28-30 % of the hands like level 2 (visible in the
  same way), and margin 10 declares 45-48 % like level 4; only a ladder that is not steep could use the margins that declare like
  Normal, and those lie within the noise of Normal. (c) The cost: a search seat spends about 65 ms a decision in Debug (a decision of
  8 rollouts), the skip levels nothing, and the browser build is not measured. So no profile is re-cut and no number of 2..4 was
  retuned.
- **No level searches.** The speed of a future search profile is checked in Release by tests ("Speed"); in Debug the three shapes
  of "Above Normal" measured 237 to 261 ms for the slowest decision. `ComputerSearchTest` pins that no level searches, and
  `ComputerLevelTest` that the skip profiles get weaker strictly along 1..4 and levels 5..10 are Normal's.

### The whole scale measured (step 5: the shipped table 1..10)

The table of `ComputerLevel.h` as it ships (WP 3: levels 1..4 skip knobs, 5..10 `kNormalProfile`), against three Normal seats
(`--others=5`), 1000 seeds on each of two ranges that nothing was tuned on, each played once as it stands. Release,
`--jobs=14`, `A=build/macos-release/bin/BagiMahjongArena`:

```bash
for R in 100000 130000; do                                                  # decision, confirmation
  $A --first=$R --seeds=1000 --jobs=14 --others=5 --focus=1,2,3,4,5,6,7,8,9,10    # 13.7 s, 20.7 s of wall time
  for P in 1,2 2,3 3,4 4,5; do $A --first=$R --seeds=1000 --jobs=14 --others=5 --focus=$P; done   # the adjacent paired rows
  $A --first=$R --seeds=1000 --jobs=14 --others=5 --focus=5,6,7,8,9,10      # 6..10 against 5
done
```

**Not significantly above the level below: levels 6, 7, 8, 9 and 10, each against the one below it (and each against 5).** They are
`kNormalProfile`, the same player as level 5, so on every wall they play the same hand to the same bytes and every paired difference
is exactly +0.00 +- 0.00 points and +0.00 +- 0.00 wins % on both ranges (the rows 5 to 10 of the first table below are one set of
numbers, measured once). By the rule they are not stronger; they are not meant to be: "Above Normal" found no search profile inside
the time rule that beats Normal, WP 3 shipped them as placeholders, and the retune round of the rule has nothing to retune (there is no
dial of a Normal-identical level; inventing a profile to make a step would be the fake "stronger" level the plan forbids). They go to
the owner ("Left for the owner" of the plan). Levels 2, 3, 4 and 5 are each significantly above the level below on both ranges; no
retune round was played and no code changed.

Wins % and points a hand with the 95 % interval (4000 hands per level). Level 5 against three level-5 seats is exactly 25 % and
0 points by the mirror identity; the 24.98 % and 24.95 % are the wins lost to the drawn hands (a drawn wall is drawn in all four rotations, so no seat wins it):

| level | decision wins % | decision points/hand | confirmation wins % | confirmation points/hand |
|---|---|---|---|---|
| 1 | 7.17 +- 0.75 | -47.47 +- 3.10 | 6.42 +- 0.73 | -52.87 +- 3.03 |
| 2 | 13.68 +- 0.94 | -31.59 +- 3.22 | 13.22 +- 0.97 | -33.54 +- 3.68 |
| 3 | 18.57 +- 1.05 | -17.26 +- 3.60 | 17.00 +- 1.00 | -22.05 +- 3.50 |
| 4 | 21.77 +- 1.04 | -8.99 +- 3.69 | 21.77 +- 1.06 | -8.56 +- 3.49 |
| 5 to 10 (Normal, one player) | 24.98 +- 0.05 | 0.00 +- 0.00 | 24.95 +- 0.07 | 0.00 +- 0.00 |

The paired difference of each level to the one below (`--focus=<k>,<k+1>`, same walls), both ranges side by side and pooled (the
mean of the two):

| step | decision points/hand | decision wins % | confirmation points/hand | confirmation wins % | pooled points/hand | pooled wins % | verdict |
|---|---|---|---|---|---|---|---|
| 1 to 2 | +15.88 +- 3.35 | +6.50 +- 0.91 | +19.33 +- 3.41 | +6.80 +- 0.92 | +17.61 | +6.65 | above |
| 2 to 3 | +14.33 +- 3.16 | +4.90 +- 0.98 | +11.49 +- 3.74 | +3.77 +- 1.00 | +12.91 | +4.34 | above |
| 3 to 4 | +8.26 +- 3.13 | +3.20 +- 0.94 | +13.48 +- 3.30 | +4.78 +- 1.00 | +10.87 | +3.99 | above |
| 4 to 5 | +8.99 +- 3.69 | +3.20 +- 1.04 | +8.56 +- 3.49 | +3.17 +- 1.06 | +8.78 | +3.19 | above |
| 5 to 6 | +0.00 +- 0.00 | +0.00 +- 0.00 | +0.00 +- 0.00 | +0.00 +- 0.00 | 0 | 0 | not significantly above |
| 6 to 7, 7 to 8, 8 to 9, 9 to 10 | identical profiles: 0 and 0 as 5 to 6 (the five rows of `--focus=5,6,7,8,9,10` are all +0.00) | | | | 0 | 0 | not significantly above |

(Every "above" row is marked `significant` by the arena on points and on wins on both ranges, and the pooled values are positive.)
The steps shrink towards Normal as in step 1 (17.6, 12.9, 10.9, 8.8 points pooled; on the confirmation range 2 to 3 is 11.5 and 3 to 4
is 13.5, within each other's intervals), so the ladder 1 < 2 < 3 < 4 < 5 holds on three ranges (exploration of step 1, decision,
confirmation). The declared share runs 17 / 32 /
42 / 50 / 56 % on the decision range and 16 / 31 / 42 / 50 / 57 % on the confirmation range, the drawn share 0.1 to 0.6 % at every
level.

**Time.** There is no search level, so there is no Release decision time of a search level to record (the arena's `--time` is read at
`--jobs=1` for a search profile; the Debug rule of then and the Debug figures of the shapes that fitted it are in "Above Normal"). A run
of the whole table plays 5 distinct players; the wall time of one range at `--jobs=14` is above.

## The oracle ladder: ceilings above Normal

Players that exist only in `BagiMahjongArena` (`oracle-acceptance`, `oracle-hands`, `oracle-whole`, `oracle-defence`: "Oracle players
(arena only)" of `bot-arena.md`) are played against Normal to measure how much a kind of knowledge could be worth. This section is the
reading, **fixed before any number was seen**; the numbers and their class are written below it after the three ranges are played. A
change after a number has been seen is a named deviation in the record.

**Setup.** Release, `--others=5` (three Normal seats), `--jobs=14`, 1000 seeds a range, each range played once as it stands. Ranges:
**exploration** `--first=4000`, **decision** `--first=100000`, **confirmation** `--first=130000` (the ranges of "Levels"; nothing is
tuned on any of them: the variants are the list below). The first focus player is always `5` (Normal); every variant is read by its
paired difference to it (same walls, the seed is the unit, the arena's `significant`). The three groups of one range, with `A` the
Release arena:

- `cheap`: `A --first=<F> --seeds=1000 --others=5 --jobs=14 --focus=5,oracle-acceptance,oracle-defence`
- `w2`: `--focus=5,normal:searchWorlds=2,searchCandidates=4,searchMargin=30,oracle-hands,oracle-whole`
- `w8`: `--focus=5,normal:searchWorlds=8,searchCandidates=4,searchMargin=30,oracle-hands:searchWorlds=8,oracle-hands:searchWorlds=8,searchMargin=10,oracle-whole:searchWorlds=8`

**Every variant** (none is added or dropped after a result; each is played on all three ranges):

| id | spec | what it knows | role |
|---|---|---|---|
| ref-S2 | `normal:searchWorlds=2,searchCandidates=4,searchMargin=30` | nothing hidden | reference: the shipped search |
| ref-S8 | `normal:searchWorlds=8,searchCandidates=4,searchMargin=30` | nothing hidden | reference: 4 times the worlds |
| A | `oracle-acceptance` | which copies can still come | ceiling of reading the hands for hand building |
| B2 | `oracle-hands` | the opponents' concealed hands | ceiling of an exact sample, shipped budget |
| B8 | `oracle-hands:searchWorlds=8` | likewise | 4 times the worlds |
| B8m10 | `oracle-hands:searchWorlds=8,searchMargin=10` | likewise | the margin is the dial of a search ("Levels", step 2): a lower margin lets true worlds override Normal more |
| C2 | `oracle-whole` | the whole true hand, wall order too | loose bound, record only |
| C8 | `oracle-whole:searchWorlds=8` | likewise | loose bound, record only |
| D | `oracle-defence` | the winning tiles of declared seats | the defence ceiling of `mahjong-computer-difficulty` (old harness: +1 to +4 points a hand) |

**Per variant and range** the table shows: wins % and points a hand of the variant's own row (intervals) and the paired points a hand
and paired wins % to Normal with `significant`. The honest references sit in the same table; an oracle is read against Normal as the
entry says (the arena pairs only against the first focus player, so oracle against honest search is not an arena output and is not
read).

**Pooling.** The pooled value of a variant is the mean of its decision and confirmation paired differences; its half-width is
`sqrt(h1^2 + h2^2) / 2` of the two rows' half-widths (from the rows, not an arena output). Exploration is shown, never pooled, never
part of a verdict.

**The verdict of a ceiling** (A, B2, B8, B8m10, D; for C2 and C8 only the numbers are written, no class):

- **closed**: the pooled upper end (mean plus half-width) is below +5.0 points a hand and below +1.5 points of wins. Even with that
  information a player of that kind cannot reach a step of the level ladder (+5 points a hand and +1.5 of wins are the bar of the
  search entry's switch rule), so the idea is closed.
- **room**: the paired points are significantly positive on **both** the decision and the confirmation range, the pooled points are at
  least +10.0 a hand (twice the bar: an honest player gets a part of its ceiling) and the pooled wins are above 0.
- **narrow**: anything else. The numbers are written; the entries it touches stay open with the number as the limit of what they can
  win.

A negative oracle (worse than Normal) is a result, not an error: that information does not help that kind of player.

**Sanity, not a verdict.** D is expected within 0 to +8 points a hand (the old harness: +1 to +4); outside it, the record says how the
definition differs. The 20-seed runs at `--jobs=1` and `--jobs=14` of every variant must be the same bytes, and the first-check numbers
of `bot-arena.md` must not move.

**Consequences, written by class before the numbers:**

- **A closed**: reading what the opponents hold, as an input to the acceptance and the waits of a hand-building player, is closed
  (Normal's choosers, the unseen-copy probabilities of `mahjong-own-draws-ev`, the draw model of `mahjong-hand-plan-search`). **A
  room**: a hand-reading estimate of the opponents' tiles for hand building becomes the next entry, and the number is the most it can
  give.
- **B closed**: a better sample of the opponents' hands (the waits of declared hands exact) cannot make the one-step search with Normal
  rollouts win, at the shipped budget and at 4 times; what stays open of `mahjong-search-release-curve` is only the compute (more
  worlds, claims against discards), bounded by the 4x number. **B room**: an honest sample of the declared hands is worth an entry, up
  to the number.
- **C**: how far one deviation from Normal with Normal rollouts can go with perfect knowledge of its own draws. If even the loose bound
  is under +5 points a hand, the one-step form with a Normal rollout is the limit, which closes `mahjong-search-release-curve` for any
  budget and leaves open only a different form (a plan of the hand, `mahjong-hand-plan-search`; a rollout policy that is not Normal).
  If it is not under, the loose bound alone decides nothing and B decides.
- **D closed**: `mahjong-discard-danger` stays as it is (a tie-break; measured -0.53 points a hand) and no stronger defence for the
  computers is worth building; the danger stays for the hints and for teaching. **D room**: a danger reading that moves more than a
  tie-break becomes an entry, up to the number.
- A "narrow" is written in its own words in the record.

### The record: the ceilings measured

The reading above was played as written: three groups on three ranges, each once, nothing added, dropped or retuned after a number
(no deviation). All nine runs exited 0, the 20-seed runs of the three groups are the same bytes at `--jobs=1` and `--jobs=14`, and
the plain players did not move (`bot-arena.md`, "The first check"; the baselines of the arena before and after the branch are
equal). Release, `--others=5`, 1000 seeds a range (4000 hands a focus player); "sig." is the arena's `significant`; `+-` is the 95 %
interval. The own row of a variant and its paired row to Normal show the same points a hand, because Normal's own row is 0.00 by
the mirror identity; the paired wins is the own wins minus Normal's (24.95 to 25.00 %). The pooled row is the mean of decision and
confirmation with the half-width `sqrt(h1^2 + h2^2) / 2` of the two rows (exploration is never pooled), and "upper" is the mean
plus that half-width, the number the verdict reads.

| variant | range | wins % | points/hand | paired points/hand | paired wins % | class |
|---|---|---|---|---|---|---|
| **ref-S2** `normal:searchWorlds=2,searchCandidates=4,searchMargin=30` | exploration (shown only) | 23.48 +- 0.93 | -2.50 +- 3.11 | -2.50 +- 3.11 | -1.52 +- 0.93 sig. | |
|  | decision | 23.73 +- 0.98 | -2.58 +- 3.16 | -2.58 +- 3.16 | -1.25 +- 0.98 sig. | |
|  | confirmation | 23.62 +- 1.02 | -3.63 +- 3.62 | -3.63 +- 3.62 sig. | -1.32 +- 1.02 sig. | |
| | **pooled** (decision + confirmation) | | | **-3.10 +- 2.40** (upper -0.70) | **-1.29 +- 0.71** (upper -0.58) | reference |
| **ref-S8** `normal:searchWorlds=8,searchCandidates=4,searchMargin=30` | exploration (shown only) | 24.23 +- 0.83 | -1.78 +- 2.71 | -1.78 +- 2.71 | -0.78 +- 0.83 | |
|  | decision | 25.05 +- 0.86 | +1.26 +- 2.87 | +1.26 +- 2.87 | +0.07 +- 0.87 | |
|  | confirmation | 24.70 +- 0.87 | +1.42 +- 3.27 | +1.42 +- 3.27 | -0.25 +- 0.87 | |
| | **pooled** (decision + confirmation) | | | **+1.34 +- 2.18** (upper +3.52) | **-0.09 +- 0.62** (upper +0.53) | reference |
| **A** `oracle-acceptance` | exploration (shown only) | 26.02 +- 1.08 | +3.88 +- 3.99 | +3.88 +- 3.99 | +1.02 +- 1.08 | |
|  | decision | 26.52 +- 1.06 | +4.53 +- 3.50 | +4.53 +- 3.50 sig. | +1.55 +- 1.06 sig. | |
|  | confirmation | 25.48 +- 1.13 | +4.55 +- 4.37 | +4.55 +- 4.37 sig. | +0.53 +- 1.13 | |
| | **pooled** (decision + confirmation) | | | **+4.54 +- 2.80** (upper +7.34) | **+1.04 +- 0.77** (upper +1.81) | **narrow** |
| **B2** `oracle-hands` | exploration (shown only) | 23.62 +- 0.98 | -1.91 +- 3.42 | -1.91 +- 3.42 | -1.38 +- 0.98 sig. | |
|  | decision | 24.10 +- 1.03 | -0.86 +- 3.22 | -0.86 +- 3.22 | -0.88 +- 1.03 | |
|  | confirmation | 25.10 +- 1.06 | +2.83 +- 3.58 | +2.83 +- 3.58 | +0.15 +- 1.06 | |
| | **pooled** (decision + confirmation) | | | **+0.99 +- 2.41** (upper +3.39) | **-0.36 +- 0.74** (upper +0.37) | **closed** |
| **B8** `oracle-hands:searchWorlds=8` | exploration (shown only) | 24.93 +- 0.84 | +2.02 +- 2.78 | +2.02 +- 2.78 | -0.07 +- 0.84 | |
|  | decision | 25.15 +- 0.87 | +3.45 +- 2.93 | +3.45 +- 2.93 sig. | +0.17 +- 0.88 | |
|  | confirmation | 25.43 +- 0.90 | +4.00 +- 3.37 | +4.00 +- 3.37 sig. | +0.47 +- 0.91 | |
| | **pooled** (decision + confirmation) | | | **+3.73 +- 2.23** (upper +5.96) | **+0.32 +- 0.63** (upper +0.95) | **narrow** |
| **B8m10** `oracle-hands:searchWorlds=8,searchMargin=10` | exploration (shown only) | 23.85 +- 1.15 | +6.80 +- 4.07 | +6.80 +- 4.07 sig. | -1.15 +- 1.15 sig. | |
|  | decision | 23.93 +- 1.17 | +4.16 +- 4.03 | +4.16 +- 4.03 sig. | -1.05 +- 1.17 | |
|  | confirmation | 23.90 +- 1.21 | +5.66 +- 4.50 | +5.66 +- 4.50 sig. | -1.05 +- 1.21 | |
| | **pooled** (decision + confirmation) | | | **+4.91 +- 3.02** (upper +7.93) | **-1.05 +- 0.84** (upper -0.21) | **narrow** |
| **C2** `oracle-whole` | exploration (shown only) | 35.48 +- 1.18 | +36.63 +- 4.27 | +36.63 +- 4.27 sig. | +10.47 +- 1.18 sig. | |
|  | decision | 36.52 +- 1.18 | +40.90 +- 4.23 | +40.90 +- 4.23 sig. | +11.55 +- 1.18 sig. | |
|  | confirmation | 38.12 +- 1.22 | +45.17 +- 4.71 | +45.17 +- 4.71 sig. | +13.18 +- 1.22 sig. | |
| | **pooled** (decision + confirmation) | | | **+43.03 +- 3.17** (upper +46.20) | **+12.37 +- 0.85** (upper +13.21) | loose bound |
| **C8** `oracle-whole:searchWorlds=8` | exploration (shown only) | 49.17 +- 1.33 | +86.35 +- 5.18 | +86.35 +- 5.18 sig. | +24.18 +- 1.33 sig. | |
|  | decision | 51.02 +- 1.37 | +92.90 +- 5.34 | +92.90 +- 5.34 sig. | +26.05 +- 1.37 sig. | |
|  | confirmation | 50.67 +- 1.36 | +93.72 +- 5.73 | +93.72 +- 5.73 sig. | +25.73 +- 1.36 sig. | |
| | **pooled** (decision + confirmation) | | | **+93.31 +- 3.92** (upper +97.23) | **+25.89 +- 0.97** (upper +26.86) | loose bound |
| **D** `oracle-defence` | exploration (shown only) | 26.12 +- 0.32 | +2.64 +- 1.12 | +2.64 +- 1.12 sig. | +1.12 +- 0.32 sig. | |
|  | decision | 26.18 +- 0.34 | +3.33 +- 1.32 | +3.33 +- 1.32 sig. | +1.20 +- 0.33 sig. | |
|  | confirmation | 25.95 +- 0.31 | +2.46 +- 1.16 | +2.46 +- 1.16 sig. | +1.00 +- 0.30 sig. | |
| | **pooled** (decision + confirmation) | | | **+2.90 +- 0.88** (upper +3.77) | **+1.10 +- 0.22** (upper +1.32) | **closed** |

**The class of each ceiling by the written rule** (closed: upper end below +5.0 points and below +1.5 wins; room: significant on both
ranges, pooled at least +10.0 points and wins above 0; narrow: anything else):

| ceiling | pooled points/hand (upper) | pooled wins % (upper) | significant on points, decision / confirmation | rule | class |
|---|---|---|---|---|---|
| A `oracle-acceptance` | +4.54 (+7.34) | +1.04 (+1.81) | yes / yes | upper 7.34 is not below 5.0, so not closed; pooled 4.54 is below 10.0, so not room | narrow |
| B2 `oracle-hands` | +0.99 (+3.39) | -0.36 (+0.37) | no / no | upper 3.39 < 5.0 and 0.37 < 1.5 | **closed** |
| B8 `oracle-hands:searchWorlds=8` | +3.73 (+5.96) | +0.32 (+0.95) | yes / yes | upper 5.96 is not below 5.0; pooled 3.73 is below 10.0 | narrow |
| B8m10 `oracle-hands:searchWorlds=8,searchMargin=10` | +4.91 (+7.93) | -1.05 (-0.21) | yes / yes | upper 7.93 is not below 5.0; pooled 4.91 is below 10.0 | narrow |
| D `oracle-defence` | +2.90 (+3.77) | +1.10 (+1.32) | yes / yes | upper 3.77 < 5.0 and 1.32 < 1.5 | **closed** |
| C2, C8 | +43.03, +93.31 | +12.37, +25.89 | yes / yes | numbers only, no class (a loose bound) | none |

The pooled arithmetic of each row (points: decision and confirmation paired difference with their half-widths, mean, half-width):
A (4.53 + 4.55) / 2 = 4.54, sqrt(3.50^2 + 4.37^2) / 2 = 2.80; B2 (-0.86 + 2.83) / 2 = 0.99, sqrt(3.22^2 + 3.58^2) / 2 = 2.41;
B8 (3.45 + 4.00) / 2 = 3.73, sqrt(2.93^2 + 3.37^2) / 2 = 2.23; B8m10 (4.16 + 5.66) / 2 = 4.91, sqrt(4.03^2 + 4.50^2) / 2 = 3.02;
D (3.33 + 2.46) / 2 = 2.90, sqrt(1.32^2 + 1.16^2) / 2 = 0.88; ref-S2 (-2.58 - 3.63) / 2 = -3.10, 2.40; ref-S8 (1.26 + 1.42) / 2 =
1.34, 2.18; C2 (40.90 + 45.17) / 2 = 43.03, 3.17; C8 (92.90 + 93.72) / 2 = 93.31, 3.92. Wins: A (1.55 + 0.53) / 2 = 1.04, 0.77; B2
(-0.88 + 0.15) / 2 = -0.36, 0.74; B8 (0.17 + 0.47) / 2 = 0.32, 0.63; B8m10 (-1.05 - 1.05) / 2 = -1.05, 0.84; D (1.20 + 1.00) / 2 =
1.10, 0.22.

**Readings** (what the numbers say; the consequences by class are below):

- **No hidden-information ceiling reaches the bar of a step.** The four classed ceilings other than D have a pooled mean of +0.99 to
  +4.91 points a hand, all below the +5 bar; only the upper ends of B8, B8m10 and A pass it, which is why they are narrow and not
  closed. None is at the +10 of "room". The wins side agrees: no pooled wins above +1.10.
- **A negative-wins oracle: B8m10.** It gains points with fewer wins (-1.05 pooled, declared 48 to 49 % against Normal's 56 %):
  the low margin lets the true worlds talk Normal out of declarations. Its points are not a win-rate gain. The list has no honest
  margin-10 reference; the only one is the 8-world margin-10 search of "Levels", step 2, on the exploration range, which is the same
  walls: -11.57 points (honest) against +6.80 (this oracle). Read as a context, not as a verdict (that row was not played on the
  decision and confirmation ranges).
- **D, the defence ceiling, agrees with the old harness.** Pooled +2.90 +- 0.88 points a hand (exploration +2.64), inside the
  expected 0 to +8 of the sanity line and inside the old harness's +1 to +4 of `mahjong-computer-difficulty`; the definition is the
  one of the plan (a declared seat's winning tiles on the real hands, a discard of equal shanten that is not one of them). The
  mechanism is visible in the paired rows: it gives a win to another seat 10.0 points of its hands less often ("gave win %" -10.00
  +- 0.76 on the decision range), and its pooled wins are +1.10.
- **The honest searches, for scale.** ref-S2 is -3.10 +- 2.40 points pooled and significantly below Normal on wins on all three
  ranges; ref-S8 is +1.34 +- 2.18 and -0.09 on wins: more worlds close the loss and do not open a gain (as in "Above Normal"). The
  arena pairs only against the first focus player, so oracle against honest search is not an arena output and is not read.
- **C, a loose bound (record only).** `oracle-whole` knows its own draws, so it is not a limit of any honest player: +43.03 +-
  3.17 points with 2 worlds and +93.31 +- 3.92 with 8, wins +12.37 and +25.89 (own wins 35 to 38 % with 2 worlds and 49 to 51 %
  with 8, on every range). With its own draws known, a rollout is an exact look at the future, and more worlds only find the best
  discard of one fixed future more reliably. No class is given and no limit is read from it, other than the rule's: it is not
  under +5.

**Consequences** (the written text by class; "narrow" in its own words):

- **A, narrow: the hand-reading idea is not closed, but it is small.** Knowing exactly which copies can still come (the opponents'
  concealed hands and the dead wall as seen) lifts Normal's choosers by +4.54 +- 2.80 points a hand pooled (wins +1.04 +- 0.77),
  below the bar of a level step in the mean (its upper end, +7.34, is above it): an honest estimate of the hidden hands gets a
  part of that. So no entry for a hand-reading estimate is opened. `mahjong-own-draws-ev` (open) and `mahjong-hand-plan-search`
  (open) stay as they are, with the number as the limit of what an improved unseen-copy probability or draw model can win from
  reading the opponents (the first reads the unseen copies of the public view). `mahjong-selfplay-weight-tuning` is not touched:
  its features are the seat's own hand, and this ladder bounds no re-weighting of those.
- **B, closed at the shipped budget, narrow at 4 times the worlds.** With the opponents' concealed hands exact in every world, the
  2-world, 4-candidate, margin-30 search is +0.99 +- 2.41 points pooled (upper +3.39, wins -0.36): a better sample of the
  opponents' hands (the waits of declared hands exact) cannot make the shipped one-step search win. At 8 worlds the exact sample
  is +3.73 +- 2.23 (upper +5.96, B8) and, at margin 10, +4.91 +- 3.02 (upper +7.93, B8m10, with fewer wins, -1.05): the larger of
  the two, +4.91 points a hand at 4 times the worlds, is the number of the limit, below the +5 bar in the mean and above it at the
  upper end. By the written text a "narrow" opens no entry: the entries it touches stay open with that number as the limit of what
  they can win. `mahjong-search-release-curve` stays open, and what it can still find is the compute and the claims (more worlds,
  claim decisions against discards of equal shanten); the number to measure that against is the +3.73 to +4.91 points at 8 worlds
  (the exact sample), not a ceiling above the bar. It does not become a level on this evidence. The honest search at 8 worlds
  (+1.34 +- 2.18) is shown for scale; the gap between it and an oracle is not read, because the reading above excludes the
  comparison (the arena pairs only against Normal), and a conclusion about the value of an honest sample drawn from that gap
  would be a post-hoc reading, a deviation.
- **C: it decides nothing.** The loose bound is +43 and +93 points, far over +5, so by the written text B decides, not C. The
  one-step form with a Normal rollout is not shown to be at its limit by C, and `mahjong-search-release-curve` is not closed by it.
  `mahjong-hand-plan-search` stays open, untouched by C: whether a plan of the hand beats the one-step question is not answered by an
  oracle that knows the draws; for its rollouts in sampled worlds the number is B's.
- **D, closed: no stronger defence is worth building for the computers.** A perfect reading of what the declared seats wait for is
  +2.90 +- 0.88 points pooled and +1.10 +- 0.22 wins: it is a reading that gives the real +1 to +4 of the old harness and no more. So
  `mahjong-discard-danger` (already closed, a tie-break measured at -0.53 points a hand) stays as it is, the defence for the
  computers stays as it is, and the danger stays for the hints and for teaching; the +2.9 is the largest gain any danger reading of
  the declared seats' waits could give, with the tiles of those waits known exactly.

**Reproduce.** `A=build/macos-release/bin/BagiMahjongArena`, `cmake --build --preset macos-release --target BagiMahjongArena` first;
the reports are working files under `build/oracle-ladder/` (git-ignored), `O` that folder:

```bash
for R in "explore 4000" "decision 100000" "confirm 130000"; do set -- $R
  $A --first=$2 --seeds=1000 --others=5 --jobs=14 --focus=5,oracle-acceptance,oracle-defence > $O/$1-cheap.txt                # 7, 4, 4 s
  $A --first=$2 --seeds=1000 --others=5 --jobs=14 --focus=5,normal:searchWorlds=2,searchCandidates=4,searchMargin=30,oracle-hands,oracle-whole > $O/$1-w2.txt   # 193, 132, 125 s
  $A --first=$2 --seeds=1000 --others=5 --jobs=14 --focus=5,normal:searchWorlds=8,searchCandidates=4,searchMargin=30,oracle-hands:searchWorlds=8,oracle-hands:searchWorlds=8,searchMargin=10,oracle-whole:searchWorlds=8 > $O/$1-w8.txt   # 650, 643, 799 s
done
# determinism: the same three focus lists with --first=4000 --seeds=20 at --jobs=1 and --jobs=14: cmp is empty
```

(The wall times are of this machine, indicative.) Only the pooled rows and the classes are computed here, from the rows; every other
number is a line of the reports.

## Whole-hand plans: the study

The entry `mahjong-arena-plan-study` asks which fixed whole-hand plans beat Normal, and on which hands, before any search over plans
is built (`mahjong-hand-plan-search`). The plans, the classes, the statistics, the ranges and the rule below were fixed in the plan
of the work before the study had run. No plan or class changes after the exploration run (a defect fix apart, which the record
names).

### The plans

A plan is a pair of knobs of `LevelProfile`: `handPlan` (0 speed, which is Normal; 1 one suit; 2 pungs; 3 a concealed hand) and
`planFromDiscard` (the seat plays Normal until it has made this many discards). No level had a plan when the study ran (levels
6..10 have one since: "The chooser by the hand"). A plan is active when
`handPlan` is not 0, the discards are made and the seat's own melds still leave it reachable; else every decision is Normal's, rng
stream included. The player keeps no memory: reachability, and the suit of the one-suit plan, are read again at each decision.

| Plan | Unreachable when (then speed) |
|------|-------------------------------|
| one suit | the melds hold two different suits |
| pungs | a chow meld exists |
| concealed | an open meld exists |

Common to all three: declaring a win, a mahjong claim, the declaration of a waiting hand and keeping its wait are Normal's, so a
plan never throws a ready hand away. While a plan is active it replaces the discard of a turn and the choice of a claim, and no
search, own-draws, `weighted` or skip knob is looked at there.

- **One suit** (honours allowed). The suit of a suited meld, else the suit with the most tiles in the concealed hand (tie: the lower
  plan shanten, then the lower suit). A suit tile of another suit is off the plan. The plan shanten and acceptance are those of the
  hand without the off-plan tiles. A discard: an off-plan tile before any other, then the lower plan shanten after it, the higher
  plan acceptance, then Normal's shanten, acceptance and keep value of the whole hand, then the rng. An own kong only of an
  on-plan tile, by Normal's test. Claims only of an on-plan tile, taken when the plan shanten falls, or stays for a value pung or
  kong; ordered by plan shanten, plan acceptance, the rank of the claim, the rng. A waiting hand takes a kong as Normal does for an
  on-plan tile and passes an off-plan one.
- **Pungs.** The plan shanten counts four sets of equal tiles and a pair (`PungShanten`), the acceptance the unseen copies of the
  kinds that lower it. A discard: the lower plan shanten, the higher plan acceptance, then Normal's three, then the rng. Kongs are
  Normal's. Never a chow; a pung or kong when the plan shanten falls, or stays for a value claim, ordered as above. A waiting hand
  is Normal's.
- **Concealed.** Every claim but mahjong is passed, the waiting kong too. Everything else is Normal's.

The one-suit and pungs discards read no danger of a tile; the concealed plan's is Normal's.

### The hand classes

Features of the focus seat's hand: the tile counts of the concealed tiles and the melds together, bonus tiles ignored. L is the tiles
of the longest suit, H the honour tiles, B the concealed kinds held twice or more plus the pung and kong melds, T the concealed
kinds held three times or more plus the pung and kong melds.

| Table | Feature | Classes |
|-------|---------|---------|
| `suit` | L | `0-4`, `5`, `6`, `7`, `8+` |
| `suit+honours` | L + H | `0-6`, `7`, `8`, `9`, `10+` |
| `honours` | H | `0-1`, `2`, `3`, `4`, `5+` |
| `pairs` | B | `0`, `1`, `2`, `3`, `4+` |
| `triplets` | T | `0`, `1+` |
| `value pair` | some kind counted in B is a value tile (`IsValueTile`) | `no`, `yes` |
| `shanten` | `Shanten` of the concealed tiles with the melds | `0-2`, `3`, `4`, `5+` |
| `suit x honours` | L (`0-4`, `5`, `6`, `7+`) by H (`0-2`, `3-4`, `5+`) | 12 cells |
| `pairs x shanten` | B (`0-1`, `2`, `3+`) by shanten (`0-3`, `4+`) | 6 cells |

Plus the row `all`.

**Two classification points** (`--classes-at=K`), each a study of its own:

- `K = 0`, the dealt hand: the tiles of the deal for the seed's wall (East's first draw not included); the plans run with
  `planFromDiscard=0`.
- `K = 3`, the hand after the first draws: the seat's concealed tiles and melds right after its third discard. Every player plays
  Normal up to there and the plans run with `planFromDiscard=3`, so the class is read before a plan chooses anything and is the same
  for every player. A hand that ends before that discard is in no class, `all` included, and is counted apart.

### The statistics

One hand is a seed and a focus seat; the other three seats are Normal. Per class: the hands, the seeds with a hand in it, the
baseline's (Normal's) wins % and points, and per plan the paired difference, plan minus baseline, of points a hand and of wins %.

- **The mean is per hand and the interval clustered by seed** (the rotations of a seed share a wall). With `k_s` hands of the seed
  in the class and `d_s` the sum of their differences, over the seeds with `k_s > 0`: `R = sum(d_s) / sum(k_s)`, and the interval is
  the arena's 95 percent interval over `R + (d_s - R * k_s) / mean(k)`, whose mean is `R`. So the rows of a table add up to `all` by
  hands, and with every seat in the class it is the paired row of the arena.
- A class with fewer than `kFewRows` hands or `kFewSeeds` seeds is `few`: never `significant`.

### The ranges and the rule

| Range | Seeds | For |
|-------|-------|-----|
| exploration `--first=4000` | 1000 | the small run: nothing is decided from it, and no plan or class changes after it |
| decision `--first=1000000` | N | the large run, played once |
| confirmation `--first=2000000` | N | the large run, played once |

N is fixed by the cost estimate below before the large run, at most 250 000 (with four players, the bound `kMaxSeeds`).

A plan **beats Normal on a class** when on both the decision and the confirmation range the paired difference of points a hand
**and** of wins % is significant and positive (the rule of "Levels"). A class significant and positive in points only on both ranges
is listed apart as "points only" and does not pass. Each K is judged on its own.

### The small run: exploration, decides nothing

Release, Apple M4 Pro (14 cores, 48 GB), macOS 26.2, on a machine shared with other sessions (the wall times are indicative). No
plan and no class changed after it, and no defect was found.

```bash
cmake --preset macos-release && cmake --build --preset macos-release --target BagiMahjongArena
A=build/macos-release/bin/BagiMahjongArena
P0=normal,normal:handPlan=1,normal:handPlan=2,normal:handPlan=3
P3=normal,normal:handPlan=1,planFromDiscard=3,normal:handPlan=2,planFromDiscard=3,normal:handPlan=3,planFromDiscard=3
$A --focus=$P0 --others=normal --first=4000 --seeds=1000 --jobs=0     # the usual table: wins, points, declared (1.1 s)
$A --focus=$P3 --others=normal --first=4000 --seeds=1000 --jobs=0     # (0.7 s)
$A --plan-study --classes-at=0 --focus=$P0 --others=normal --first=4000 --seeds=1000 --jobs=0     # (0.64 to 0.69 s, four runs)
$A --plan-study --classes-at=3 --focus=$P3 --others=normal --first=4000 --seeds=1000 --jobs=0     # (0.60 to 0.63 s, four runs)
$A --plan-study --classes-at=0 --focus=$P0 --others=normal --first=4000 --seeds=1000 --jobs=1     # the same bytes (5.5 s)
```

All the hands, from the usual table (4000 hands a player; the differences are its paired rows against Normal):

| K | Player | Wins % | Points a hand | Declared % | Points against Normal | Wins % against Normal |
|---|--------|--------|---------------|------------|-----------------------|-----------------------|
| both | Normal | 25.00 | 0.00 | 55.77 | | |
| 0 | one suit | 5.70 | -16.33 | 15.53 | -16.33 ± 4.66 | -19.30 ± 0.69 |
| 0 | pungs | 11.93 | -20.38 | 27.32 | -20.38 ± 4.07 | -13.07 ± 0.91 |
| 0 | concealed | 11.50 | -43.37 | 26.57 | -43.37 ± 3.52 | -13.50 ± 0.92 |
| 3 | one suit | 12.18 | -16.56 | 25.02 | -16.56 ± 4.37 | -12.82 ± 0.88 |
| 3 | pungs | 14.93 | -15.80 | 33.02 | -15.80 ± 3.87 | -10.07 ± 0.92 |
| 3 | concealed | 17.32 | -22.66 | 38.27 | -22.66 ± 2.98 | -7.67 ± 0.85 |

A won hand of a plan need not have the plan's shape, since winning, declaring and keeping a wait are Normal's. Of the won hands, a
one-suit line (`OneSuitWithHonours` or `OneSuitNoHonours`) is scored by 42.5 % of the one-suit plan's at K = 0 and 8.8 % at K = 3,
`OnlyPungs` by 4.4 % and 1.7 % of the pungs plan's, and `FullyConcealed` by 26.5 % and 13.6 % of the concealed plan's (Normal: 0.4,
0.1 and 4.7 % of its own).

The tables below are the two study reports in compact form: a difference is the plan minus Normal, `*` marks `significant`, `few`
beside the hands marks the row (never significant). The last column is the cost estimate's: the seeds (thousands) for a half-width
of 3 points a hand and of 1 point of wins %, the widest plan, for the classes with at least 1 % of the hands.

**K = 0, the dealt hand** (4000 hands):

| Table | Class | Hands | Normal wins %, points | One suit: points | wins % | Pungs: points | wins % | Concealed: points | wins % | Seeds needed, thousands |
|---|---|---|---|---|---|---|---|---|---|---|
| `all` |  | 4000 | 25.00, 0.00 | -16.33 ± 4.66 * | -19.30 ± 0.69 * | -20.38 ± 4.07 * | -13.07 ± 0.91 * | -43.37 ± 3.52 * | -13.50 ± 0.92 * | 3 / 1 |
| `suit` | `0-4` | 1450 | 21.59, 5.30 | -14.24 ± 9.16 * | -17.66 ± 1.96 * | -11.31 ± 9.47 * | -11.38 ± 1.96 * | -55.13 ± 8.10 * | -13.93 ± 1.93 * | 10 / 4 |
| `suit` | `5` | 1495 | 24.75, -7.69 | -15.20 ± 9.44 * | -19.00 ± 2.03 * | -27.00 ± 6.54 * | -13.98 ± 2.02 * | -34.94 ± 6.81 * | -11.84 ± 2.02 * | 10 / 5 |
| `suit` | `6` | 752 | 27.66, -1.99 | -24.68 ± 11.13 * | -21.14 ± 3.24 * | -20.69 ± 10.27 * | -12.37 ± 3.34 * | -35.88 ± 9.61 * | -13.70 ± 3.22 * | 14 / 12 |
| `suit` | `7` | 230 | 33.91, 13.39 | -14.74 ± 20.47 | -23.04 ± 6.42 * | -30.87 ± 16.39 * | -17.83 ± 5.94 * | -43.39 ± 18.17 * | -17.83 ± 6.22 * | 47 / 42 |
| `suit` | `8+` | 73 | 42.47, 30.55 | -0.14 ± 56.61 | -27.40 ± 12.01 * | -28.77 ± 34.56 | -20.55 ± 11.37 * | -59.18 ± 35.43 * | -23.29 ± 10.56 * | 357 / 145 |
| `suit+honours` | `0-6` | 707 | 27.02, -19.46 | -29.07 ± 12.45 * | -20.51 ± 3.42 * | -24.81 ± 9.55 * | -15.42 ± 3.35 * | -35.77 ± 9.24 * | -13.72 ± 3.18 * | 18 / 12 |
| `suit+honours` | `7` | 1192 | 22.99, -15.10 | -22.75 ± 8.64 * | -18.29 ± 2.27 * | -22.80 ± 7.31 * | -12.75 ± 2.29 * | -32.57 ± 7.40 * | -11.49 ± 2.23 * | 9 / 6 |
| `suit+honours` | `8` | 1192 | 25.42, 5.02 | -16.99 ± 9.70 * | -19.97 ± 2.29 * | -16.05 ± 10.19 * | -12.84 ± 2.41 * | -47.72 ± 8.12 * | -14.18 ± 2.34 * | 12 / 6 |
| `suit+honours` | `9` | 640 | 25.78, 25.64 | -2.73 ± 17.82 | -19.22 ± 3.42 * | -17.25 ± 13.95 * | -11.88 ± 3.31 * | -56.50 ± 14.42 * | -14.06 ± 3.30 * | 36 / 12 |
| `suit+honours` | `10+` | 269 | 24.91, 34.83 | +16.13 ± 32.16 | -17.84 ± 5.35 * | -24.65 ± 19.48 * | -12.27 ± 5.25 * | -60.63 ± 21.70 * | -17.47 ± 5.11 * | 115 / 29 |
| `honours` | `0-1` | 826 | 30.63, -11.08 | -27.72 ± 10.82 * | -21.79 ± 3.29 * | -26.05 ± 9.13 * | -15.62 ± 3.25 * | -30.33 ± 8.59 * | -12.83 ± 3.09 * | 14 / 11 |
| `honours` | `2` | 1051 | 25.31, -11.86 | -28.53 ± 9.36 * | -20.27 ± 2.47 * | -26.26 ± 7.61 * | -14.56 ± 2.56 * | -41.34 ± 7.49 * | -14.84 ± 2.41 * | 10 / 7 |
| `honours` | `3` | 1074 | 23.18, -4.08 | -11.62 ± 11.03 * | -18.53 ± 2.35 * | -19.89 ± 8.53 * | -11.92 ± 2.46 * | -36.91 ± 8.96 * | -12.10 ± 2.53 * | 14 / 7 |
| `honours` | `4` | 637 | 21.66, 2.70 | -7.08 ± 13.70 | -17.43 ± 3.18 * | -11.68 ± 15.01 | -11.46 ± 3.34 * | -48.54 ± 11.54 * | -12.87 ± 3.07 * | 26 / 12 |
| `honours` | `5+` | 412 | 22.82, 58.91 | +11.04 ± 28.54 | -16.75 ± 4.35 * | -8.74 ± 25.63 | -9.71 ± 4.10 * | -83.50 ± 22.97 * | -16.02 ± 4.00 * | 91 / 19 |
| `pairs` | `0` | 513 | 20.47, -28.99 | -20.53 ± 12.78 * | -17.93 ± 3.55 * | -23.24 ± 12.27 * | -14.42 ± 3.60 * | -28.21 ± 10.40 * | -10.14 ± 3.42 * | 19 / 13 |
| `pairs` | `1` | 1481 | 24.04, -13.68 | -19.59 ± 8.14 * | -19.51 ± 1.95 * | -22.45 ± 6.71 * | -14.79 ± 2.03 * | -34.53 ± 6.42 * | -12.15 ± 2.00 * | 8 / 5 |
| `pairs` | `2` | 1396 | 26.50, 11.59 | -15.79 ± 9.99 * | -19.70 ± 2.16 * | -22.83 ± 8.86 * | -12.46 ± 2.10 * | -48.65 ± 8.15 * | -13.90 ± 2.08 * | 12 / 5 |
| `pairs` | `3` | 514 | 26.26, 26.52 | -3.17 ± 18.87 | -18.29 ± 3.94 * | -6.67 ± 14.77 | -8.95 ± 3.87 * | -61.63 ± 13.36 * | -17.70 ± 3.58 * | 40 / 16 |
| `pairs` | `4+` | 96 | 35.42, 55.42 | -21.98 ± 40.77 | -22.92 ± 10.18 * | -10.94 ± 35.60 | -10.42 ± 10.26 * | -85.94 ± 39.48 * | -23.96 ± 9.87 * | 185 / 106 |
| `triplets` | `0` | 3635 | 24.65, -3.70 | -17.87 ± 5.06 * | -19.39 ± 0.80 * | -20.50 ± 4.38 * | -13.34 ± 1.01 * | -44.06 ± 3.78 * | -13.54 ± 1.00 * | 3 / 2 |
| `triplets` | `1+` | 365 | 28.49, 36.88 | -1.04 ± 21.13 | -18.36 ± 4.91 * | -19.18 ± 19.32 | -10.41 ± 4.64 * | -36.49 ± 19.23 * | -13.15 ± 4.57 * | 50 / 25 |
| `value pair` | `no` | 3188 | 24.47, -17.22 | -21.81 ± 4.90 * | -19.57 ± 0.97 * | -19.64 ± 4.76 * | -13.36 ± 1.16 * | -33.08 ± 4.00 * | -12.39 ± 1.17 * | 3 / 2 |
| `value pair` | `yes` | 812 | 27.09, 67.60 | +5.18 ± 19.05 | -18.23 ± 3.03 * | -23.29 ± 13.53 * | -11.95 ± 2.95 * | -83.76 ± 14.25 * | -17.86 ± 2.97 * | 41 / 10 |
| `shanten` | `0-2` | 372 | 40.59, 32.82 | -3.12 ± 23.75 | -20.43 ± 5.49 * | -28.92 ± 15.37 * | -16.67 ± 4.99 * | -32.47 ± 14.54 * | -11.02 ± 4.70 * | 63 / 31 |
| `shanten` | `3` | 1183 | 28.91, 12.11 | -22.38 ± 10.38 * | -21.98 ± 2.37 * | -21.59 ± 8.47 * | -14.54 ± 2.47 * | -46.52 ± 7.76 * | -16.06 ± 2.36 * | 12 / 7 |
| `shanten` | `4` | 1562 | 23.69, -3.69 | -18.78 ± 8.28 * | -20.36 ± 1.84 * | -21.50 ± 7.76 * | -12.93 ± 2.00 * | -46.46 ± 7.29 * | -14.15 ± 1.98 * | 8 / 4 |
| `shanten` | `5+` | 883 | 15.52, -23.53 | -9.46 ± 11.19 | -13.36 ± 2.38 * | -13.17 ± 10.56 * | -9.85 ± 2.49 * | -38.26 ± 9.31 * | -9.97 ± 2.34 * | 14 / 7 |
| `suit x honours` | `0-4 x 0-2` | 288 | 23.26, -22.12 | -23.99 ± 19.55 * | -17.71 ± 5.19 * | -17.60 ± 14.71 * | -13.54 ± 4.94 * | -45.24 ± 13.39 * | -15.63 ± 4.60 * | 43 / 27 |
| `suit x honours` | `0-4 x 3-4` | 824 | 20.39, -7.68 | -15.70 ± 10.54 * | -17.48 ± 2.65 * | -12.33 ± 12.41 | -11.53 ± 2.75 * | -43.46 ± 10.27 * | -12.26 ± 2.68 * | 18 / 8 |
| `suit x honours` | `0-4 x 5+` | 338 | 23.08, 60.30 | -2.37 ± 30.39 | -18.05 ± 4.94 * | -3.46 ± 29.83 | -9.17 ± 4.51 * | -92.01 ± 26.50 * | -16.57 ± 4.49 * | 103 / 25 |
| `suit x honours` | `5 x 0-2` | 832 | 25.48, -19.27 | -30.37 ± 10.93 * | -20.67 ± 2.99 * | -28.35 ± 8.75 * | -15.38 ± 3.00 * | -29.44 ± 8.80 * | -11.30 ± 2.81 * | 14 / 9 |
| `suit x honours` | `5 x 3-4` | 605 | 24.30, 3.82 | -2.43 ± 16.56 | -17.52 ± 3.48 * | -24.76 ± 11.22 * | -12.40 ± 3.41 * | -41.65 ± 11.89 * | -12.73 ± 3.54 * | 31 / 13 |
| `suit x honours` | `5 x 5+` | 58 | 18.97, 38.45 | +69.31 ± 87.64 | -10.34 ± 10.44 | -30.86 ± 49.68 | -10.34 ± 11.50 | -43.97 ± 40.07 * | -10.34 ± 9.26 * | 854 / 133 |
| `suit x honours` | `6 x 0-2` | 516 | 29.07, -5.43 | -33.45 ± 12.05 * | -21.71 ± 4.13 * | -25.93 ± 12.28 * | -13.57 ± 4.29 * | -39.13 ± 11.05 * | -15.12 ± 3.99 * | 17 / 19 |
| `suit x honours` | `6 x 3-4` | 221 | 23.98, -1.90 | -12.40 ± 24.09 | -20.36 ± 5.74 * | -6.83 ± 20.73 | -9.05 ± 5.89 * | -27.19 ± 19.30 * | -9.50 ± 5.79 * | 65 / 35 |
| `suit x honours` | `6 x 5+` | 15 few | 33.33, 114.67 | +96.00 ± 157.72 | -13.33 ± 17.81 | -44.67 ± 90.24 | -20.00 ± 20.95 | -52.00 ± 113.33 | -26.67 ± 23.16 | - |
| `suit x honours` | `7+ x 0-2` | 241 | 37.34, 14.90 | -14.32 ± 22.85 | -24.07 ± 6.56 * | -29.38 ± 16.48 * | -18.67 ± 5.99 * | -44.77 ± 16.14 * | -18.67 ± 5.83 * | 59 / 44 |
| `suit x honours` | `7+ x 3-4` | 61 | 31.15, 29.18 | +2.62 ± 49.78 | -24.59 ± 11.82 * | -35.25 ± 37.08 | -18.03 ± 12.55 * | -58.03 ± 48.64 * | -21.31 ± 13.05 * | 276 / 171 |
| `suit x honours` | `7+ x 5+` | 1 few | 0.00, -60.00 | -110.00 | +0.00 | +30.00 | +0.00 | +30.00 | +0.00 | - |
| `pairs x shanten` | `0-1 x 0-3` | 657 | 31.51, 1.48 | -29.76 ± 11.85 * | -22.98 ± 3.53 * | -28.43 ± 11.54 * | -17.66 ± 3.53 * | -32.42 ± 10.18 * | -13.09 ± 3.41 * | 16 / 13 |
| `pairs x shanten` | `0-1 x 4+` | 1337 | 19.00, -27.00 | -14.96 ± 8.29 * | -17.20 ± 1.88 * | -19.81 ± 6.88 * | -13.24 ± 2.02 * | -33.14 ± 6.47 * | -10.92 ± 2.02 * | 8 / 5 |
| `pairs x shanten` | `2 x 0-3` | 546 | 32.42, 19.96 | -10.68 ± 18.25 | -21.06 ± 4.05 * | -28.94 ± 10.91 * | -14.47 ± 3.82 * | -40.29 ± 11.97 * | -13.55 ± 3.74 * | 38 / 17 |
| `pairs x shanten` | `2 x 4+` | 850 | 22.71, 6.21 | -19.07 ± 12.48 * | -18.82 ± 2.76 * | -18.91 ± 13.48 * | -11.18 ± 2.83 * | -54.02 ± 11.70 * | -14.12 ± 2.77 * | 21 / 9 |
| `pairs x shanten` | `3+ x 0-3` | 352 | 30.97, 41.68 | -6.42 ± 25.28 | -19.89 ± 5.11 * | -5.17 ± 19.34 | -11.08 ± 4.85 * | -67.64 ± 16.83 * | -20.17 ± 4.55 * | 72 / 27 |
| `pairs x shanten` | `3+ x 4+` | 258 | 23.26, 16.59 | -5.74 ± 22.69 | -17.83 ± 5.35 * | -10.31 ± 19.17 | -6.59 ± 5.64 * | -62.48 ± 19.97 * | -16.67 ± 5.17 * | 58 / 32 |

**K = 3, the hand after the third discard** (3985 hands; 15 ended before it):

| Table | Class | Hands | Normal wins %, points | One suit: points | wins % | Pungs: points | wins % | Concealed: points | wins % | Seeds needed, thousands |
|---|---|---|---|---|---|---|---|---|---|---|
| `all` |  | 3985 | 25.02, -0.07 | -16.62 ± 4.38 * | -12.87 ± 0.89 * | -15.86 ± 3.88 * | -10.11 ± 0.92 * | -22.75 ± 2.99 * | -7.70 ± 0.86 * | 3 / 1 |
| `suit` | `0-4` | 657 | 21.77, 26.35 | -7.37 ± 18.66 | -12.18 ± 3.14 * | -12.62 ± 16.19 | -9.44 ± 3.12 * | -29.15 ± 9.47 * | -6.54 ± 2.28 * | 39 / 10 |
| `suit` | `5` | 1478 | 23.07, -6.18 | -21.81 ± 6.80 * | -12.86 ± 1.81 * | -13.00 ± 7.70 * | -9.40 ± 1.85 * | -22.65 ± 5.14 * | -7.85 ± 1.54 * | 7 / 4 |
| `suit` | `6` | 1095 | 25.94, -9.50 | -15.98 ± 7.79 * | -12.51 ± 2.24 * | -17.11 ± 7.00 * | -10.23 ± 2.27 * | -18.84 ± 6.19 * | -7.49 ± 1.94 * | 7 / 6 |
| `suit` | `7` | 513 | 26.71, -7.54 | -21.46 ± 11.42 * | -14.42 ± 3.67 * | -22.30 ± 9.84 * | -12.48 ± 3.43 * | -19.96 ± 8.42 * | -7.99 ± 2.82 * | 15 / 14 |
| `suit` | `8+` | 242 | 38.02, 24.01 | -2.77 ± 21.81 | -13.22 ± 5.84 * | -22.81 ± 14.31 * | -10.74 ± 5.32 * | -29.63 ± 12.89 * | -10.33 ± 4.34 * | 53 / 35 |
| `suit+honours` | `0-6` | 1315 | 24.41, -26.81 | -24.50 ± 6.35 * | -12.40 ± 2.08 * | -15.91 ± 6.75 * | -10.34 ± 2.01 * | -20.82 ± 5.11 * | -8.29 ± 1.70 * | 6 / 5 |
| `suit+honours` | `7` | 1046 | 22.85, -13.18 | -25.69 ± 10.69 * | -15.20 ± 2.44 * | -16.90 ± 8.81 * | -11.09 ± 2.29 * | -24.61 ± 6.33 * | -7.93 ± 1.93 * | 13 / 6 |
| `suit+honours` | `8` | 929 | 26.16, 12.13 | -5.46 ± 10.79 | -10.44 ± 2.52 * | -13.98 ± 7.66 * | -8.72 ± 2.43 * | -27.04 ± 7.39 * | -8.07 ± 2.07 * | 13 / 7 |
| `suit+honours` | `9` | 471 | 25.05, 32.46 | -3.18 ± 18.22 | -13.59 ± 3.67 * | -12.70 ± 18.02 | -9.55 ± 3.60 * | -13.21 ± 8.88 * | -4.88 ± 2.47 * | 37 / 14 |
| `suit+honours` | `10+` | 224 | 33.93, 99.06 | -2.63 ± 26.45 | -13.39 ± 5.84 * | -25.13 ± 32.49 | -11.16 ± 5.40 * | -27.68 ± 14.53 * | -7.59 ± 4.29 * | 118 / 35 |
| `honours` | `0-1` | 2042 | 26.30, -21.02 | -24.60 ± 5.11 * | -13.96 ± 1.61 * | -17.88 ± 4.73 * | -10.92 ± 1.59 * | -21.44 ± 4.10 * | -8.52 ± 1.36 * | 3 / 3 |
| `honours` | `2` | 830 | 20.72, -13.86 | -10.63 ± 9.60 * | -10.00 ± 2.55 * | -6.73 ± 11.22 | -7.71 ± 2.46 * | -22.10 ± 7.58 * | -6.87 ± 2.22 * | 14 / 7 |
| `honours` | `3` | 646 | 26.63, 26.58 | -14.52 ± 16.18 | -13.31 ± 3.15 * | -23.10 ± 10.73 * | -11.76 ± 3.04 * | -21.25 ± 8.67 * | -7.89 ± 2.45 * | 30 / 10 |
| `honours` | `4` | 269 | 24.54, 57.36 | +0.59 ± 31.69 | -13.75 ± 4.72 * | -24.46 ± 26.23 | -10.41 ± 5.11 * | -42.79 ± 18.74 * | -7.06 ± 3.68 * | 112 / 27 |
| `honours` | `5+` | 198 | 25.25, 108.74 | +10.25 ± 32.57 | -11.11 ± 6.08 * | +2.02 ± 41.64 | -6.06 ± 6.06 | -16.67 ± 10.15 * | -3.03 ± 2.40 * | 193 / 37 |
| `pairs` | `0` | 234 | 15.81, -43.97 | -18.63 ± 12.99 * | -10.26 ± 4.38 * | -12.31 ± 10.66 * | -5.56 ± 3.82 * | -10.38 ± 8.35 * | -2.99 ± 3.24 | 19 / 20 |
| `pairs` | `1` | 1014 | 23.77, -25.56 | -21.00 ± 8.52 * | -13.71 ± 2.38 * | -16.20 ± 7.31 * | -10.36 ± 2.24 * | -18.07 ± 5.75 * | -7.00 ± 1.85 * | 9 / 6 |
| `pairs` | `2` | 1509 | 26.31, 4.16 | -15.38 ± 9.05 * | -13.45 ± 1.99 * | -20.75 ± 7.99 * | -12.26 ± 1.94 * | -21.95 ± 5.75 * | -8.02 ± 1.70 * | 10 / 4 |
| `pairs` | `3` | 949 | 26.03, 20.91 | -18.57 ± 10.27 * | -12.75 ± 2.52 * | -14.71 ± 9.58 * | -8.85 ± 2.53 * | -27.48 ± 6.53 * | -8.43 ± 2.07 * | 12 / 7 |
| `pairs` | `4+` | 279 | 26.88, 35.13 | +0.82 ± 24.05 | -9.32 ± 4.94 * | +4.95 ± 24.72 | -5.73 ± 5.19 * | -38.39 ± 16.42 * | -10.04 ± 4.00 * | 68 / 27 |
| `triplets` | `0` | 2746 | 23.42, -16.93 | -18.86 ± 5.16 * | -13.29 ± 1.22 * | -14.35 ± 4.52 * | -10.09 ± 1.22 * | -28.13 ± 3.99 * | -9.25 ± 1.15 * | 3 / 2 |
| `triplets` | `1+` | 1239 | 28.57, 37.30 | -11.68 ± 10.22 * | -11.95 ± 2.22 * | -19.20 ± 10.41 * | -10.17 ± 2.34 * | -10.82 ± 4.19 * | -4.28 ± 1.34 * | 13 / 6 |
| `value pair` | `no` | 2909 | 24.10, -23.42 | -17.40 ± 4.95 * | -12.75 ± 1.18 * | -14.90 ± 4.00 * | -10.14 ± 1.20 * | -19.92 ± 3.29 * | -7.98 ± 1.04 * | 3 / 2 |
| `value pair` | `yes` | 1076 | 27.51, 63.06 | -14.52 ± 12.09 * | -13.20 ± 2.42 * | -18.46 ± 12.49 * | -10.04 ± 2.39 * | -30.41 ± 7.83 * | -6.97 ± 1.92 * | 18 / 6 |
| `shanten` | `0-2` | 2278 | 31.96, 21.22 | -20.05 ± 6.00 * | -14.05 ± 1.50 * | -20.03 ± 5.76 * | -11.28 ± 1.49 * | -20.13 ± 4.08 * | -7.11 ± 1.22 * | 4 / 3 |
| `shanten` | `3` | 1338 | 17.71, -22.72 | -15.61 ± 8.63 * | -12.78 ± 1.87 * | -13.27 ± 7.62 * | -9.87 ± 1.89 * | -27.74 ± 5.83 * | -9.34 ± 1.78 * | 9 / 4 |
| `shanten` | `4` | 320 | 9.06, -49.56 | -4.44 ± 14.14 | -6.25 ± 3.12 * | -2.66 ± 12.77 | -4.38 ± 3.52 * | -22.72 ± 12.88 * | -5.94 ± 2.97 * | 23 / 13 |
| `shanten` | `5+` | 49 | 6.12, -48.16 | +35.31 ± 84.80 | -4.08 ± 8.02 | +20.82 ± 49.32 | +0.00 ± 9.91 | -8.37 ± 26.47 | -2.04 ± 9.03 | 800 / 99 |
| `suit x honours` | `0-4 x 0-2` | 190 | 16.84, -38.16 | -18.89 ± 14.96 * | -10.53 ± 4.61 * | +2.42 ± 28.31 | -6.84 ± 5.08 * | -16.47 ± 14.94 * | -5.26 ± 4.56 * | 90 / 26 |
| `suit x honours` | `0-4 x 3-4` | 325 | 24.31, 31.26 | -5.29 ± 32.86 | -14.15 ± 4.92 * | -30.00 ± 17.55 * | -13.54 ± 4.74 * | -44.00 ± 16.36 * | -9.23 ± 3.57 * | 120 / 25 |
| `suit x honours` | `0-4 x 5+` | 142 | 22.54, 101.41 | +3.31 ± 40.65 | -9.86 ± 7.15 * | +7.04 ± 51.66 | -3.52 ± 7.18 | -12.11 ± 8.11 * | -2.11 ± 2.37 | 297 / 52 |
| `suit x honours` | `5 x 0-2` | 1048 | 21.85, -25.62 | -25.80 ± 7.40 * | -12.88 ± 2.33 * | -13.61 ± 8.54 * | -9.54 ± 2.22 * | -24.31 ± 6.15 * | -8.40 ± 1.95 * | 9 / 6 |
| `suit x honours` | `5 x 3-4` | 389 | 25.45, 31.77 | -14.14 ± 17.94 | -12.08 ± 3.77 * | -12.90 ± 18.58 | -8.74 ± 4.11 * | -18.15 ± 10.91 * | -6.68 ± 3.02 * | 39 / 17 |
| `suit x honours` | `5 x 5+` | 41 | 31.71, 130.49 | +7.56 ± 54.58 | -19.51 ± 12.28 * | +1.71 ± 89.65 | -12.20 ± 14.02 | -22.68 ± 32.39 | -4.88 ± 6.68 | 894 / 197 |
| `suit x honours` | `6 x 0-2` | 954 | 26.10, -16.83 | -20.15 ± 7.94 * | -13.00 ± 2.45 * | -15.38 ± 7.42 * | -10.38 ± 2.51 * | -21.53 ± 6.44 * | -8.39 ± 2.15 * | 8 / 7 |
| `suit x honours` | `6 x 3-4` | 127 | 24.41, 34.33 | +3.70 ± 30.22 | -10.24 ± 6.80 * | -26.77 ± 22.97 * | -8.66 ± 5.73 * | +0.47 ± 21.82 | -1.57 ± 4.89 | 102 / 47 |
| `suit x honours` | `6 x 5+` | 14 few | 28.57, 92.86 | +89.29 ± 126.45 | +0.00 ± 29.06 | -47.86 ± 69.23 | -14.29 ± 19.02 | -10.71 ± 16.75 | +0.00 ± 0.00 | - |
| `suit x honours` | `7+ x 0-2` | 680 | 29.26, -6.26 | -13.54 ± 10.65 * | -13.09 ± 3.25 * | -20.04 ± 7.94 * | -11.03 ± 3.05 * | -19.07 ± 7.04 * | -7.79 ± 2.45 * | 13 / 11 |
| `suit x honours` | `7+ x 3-4` | 74 | 39.19, 77.30 | -33.38 ± 39.92 | -22.97 ± 9.65 * | -45.00 ± 38.10 * | -20.27 ± 9.22 * | -53.24 ± 28.34 * | -16.22 ± 8.46 * | 178 / 94 |
| `suit x honours` | `7+ x 5+` | 1 few | 100.00, 480.00 | +0.00 | +0.00 | +0.00 | +0.00 | -500.00 | -100.00 | - |
| `pairs x shanten` | `0-1 x 0-3` | 1092 | 24.45, -24.56 | -22.38 ± 7.85 * | -14.01 ± 2.31 * | -18.03 ± 6.46 * | -10.26 ± 2.10 * | -16.36 ± 5.18 * | -6.50 ± 1.75 * | 7 / 6 |
| `pairs x shanten` | `0-1 x 4+` | 156 | 7.05, -60.19 | -7.76 ± 17.19 | -6.41 ± 3.82 * | +2.44 ± 17.69 | -3.85 ± 4.66 | -18.53 ± 14.47 * | -4.49 ± 3.68 * | 35 / 22 |
| `pairs x shanten` | `2 x 0-3` | 1368 | 28.00, 9.38 | -18.91 ± 9.16 * | -14.25 ± 2.10 * | -22.35 ± 8.70 * | -12.87 ± 2.08 * | -22.05 ± 5.98 * | -8.04 ± 1.80 * | 10 / 5 |
| `pairs x shanten` | `2 x 4+` | 141 | 9.93, -46.45 | +18.87 ± 38.66 | -5.67 ± 5.53 * | -5.25 ± 18.06 | -6.38 ± 5.31 * | -20.92 ± 20.86 * | -7.80 ± 5.24 * | 167 / 31 |
| `pairs x shanten` | `3+ x 0-3` | 1156 | 27.25, 27.61 | -14.06 ± 9.96 * | -12.37 ± 2.26 * | -11.34 ± 9.44 * | -8.74 ± 2.28 * | -30.23 ± 6.32 * | -9.17 ± 1.87 * | 12 / 6 |
| `pairs x shanten` | `3+ x 4+` | 72 | 9.72, -31.67 | -15.83 ± 31.73 | -5.56 ± 7.60 | +7.36 ± 40.85 | +1.39 ± 9.09 | -25.56 ± 31.51 | -2.78 ± 6.69 | 186 / 83 |

### The cost of the large run

The seeds a class needs are `1000 * (h / target)^2`, `h` the widest half-width of the three plans in the small run, with the targets
3 points a hand and 1 point of wins %. The largest need of a class with at least 1 % of the hands is 894 thousand seeds
(`suit x honours` `5 x 5+` at K = 3), past the bound, so **N = 250 000** seeds on each range and at each point. At that N every such
class has the target of wins % and all but these the target of points (expected half-width of points a hand):

| K | Class | Expected half-width |
|---|-------|---------------------|
| 0 | `suit x honours` `5 x 5+` | 5.5 |
| 0 | `suit` `8+` | 3.6 |
| 0 | `suit x honours` `7+ x 3-4` | 3.1 |
| 3 | `suit x honours` `5 x 5+` | 5.7 |
| 3 | `shanten` `5+` | 5.4 |
| 3 | `suit x honours` `0-4 x 5+` | 3.3 |

The classes under 1 % of the hands (`suit x honours` `6 x 5+` and `7+ x 5+` at both points) are not held to the targets. A half-width
read from a class of a few dozen hands is itself rough.

**Wall time and memory** on the Mac above, scaled linearly from the 1000-seed runs (not measured at this size): at `--jobs=0` about
2.7 minutes a run at K = 0 and 2.6 at K = 3, **about 11 minutes for the four runs**; on one thread about 23 minutes a run. A run held
17 MB at 1000 seeds; at N it keeps 240 bytes of results a seed (60 MB) and the samples of one row at a time, so expect under 200 MB.

```bash
$A --plan-study --classes-at=0 --focus=$P0 --others=normal --first=1000000 --seeds=250000 --jobs=0     # decision
$A --plan-study --classes-at=3 --focus=$P3 --others=normal --first=1000000 --seeds=250000 --jobs=0     # decision
$A --plan-study --classes-at=0 --focus=$P0 --others=normal --first=2000000 --seeds=250000 --jobs=0     # confirmation
$A --plan-study --classes-at=3 --focus=$P3 --others=normal --first=2000000 --seeds=250000 --jobs=0     # confirmation
```

The long run was started on the owner's word (entry `mahjong-arena-plan-study-run`, 2026-12-01), on the classic rules; the same
study on the other presets is the entry `mahjong-arena-plan-study-rule-sets`.

### The large run: the verdict

The four commands above, played once each, on the Mac above (shared with other sessions): 154 to 169 s a run, 142 MB at most, in
line with the estimate. The full reports are the working files of the entry, not committed.

**The criterion (owner decision, 2026-12-01, after this run):** the payments of a hand sum to zero, so the points a hand are the
score of the match, and the wins are only a way to them. A plan (and, from now on, any player) is stronger than Normal on what it
gains in **points a hand**, significant and positive on both ranges; the wins % is reported beside it as the price. The rule written
before the run (points **and** wins) is kept below as the reading it gives: by it no plan beats Normal anywhere, since in every row
of both tables every plan's paired difference of wins % is negative, and significant in all but one (`suit x honours` `7+ x 5+` at
K = 3, one suit: -0.16 +- 1.65 and -1.61 +- 2.09, a class of 0.06 % of the hands). The "points only" list of that rule was fixed
before the run and every class in it holds on two independent ranges, so reading it as the result is not a fit to the numbers.

**Verdict by points: on the dealt hand, a hand rich in honours or in one suit should leave speed for the one-suit plan.** No plan
gains on all the hands, and pungs and the concealed hand gain nowhere as plans of their own (pungs alone: `pairs` `4+`, +3.7). The
classes below gain significantly on both ranges.

All the hands (paired difference against Normal, decision / confirmation; every one significant):

| K | Plan | Points a hand | Wins % |
|---|------|---------------|--------|
| 0 | one suit | -9.74 +- 0.35 / -9.98 +- 0.35 | -18.38 / -18.43 (+- 0.05) |
| 0 | pungs | -21.05 +- 0.25 / -20.93 +- 0.25 | -13.39 / -13.37 (+- 0.06) |
| 0 | concealed | -43.86 +- 0.23 / -44.10 +- 0.23 | -13.57 / -13.61 (+- 0.06) |
| 3 | one suit | -18.44 +- 0.26 / -18.22 +- 0.26 | -12.97 / -12.97 (+- 0.06) |
| 3 | pungs | -18.34 +- 0.23 / -18.30 +- 0.23 | -10.63 / -10.59 (+- 0.06) |
| 3 | concealed | -23.71 +- 0.20 / -24.00 +- 0.20 | -7.70 / -7.78 (+- 0.05) |

At K = 3, 996 242 of the 1 000 000 hands of a range reached the third discard.

**The classes where a plan gains** (significant and positive in points on both ranges; the wins are lower in all but the last row):
the one-suit plan on hands rich in honours or in one suit, where the line's points pay for fewer wins, and the pungs plan once.
Decision / confirmation, the hands of the decision range:

| K | Table | Class | Plan | Hands | Points a hand | Wins % |
|---|-------|-------|------|-------|---------------|--------|
| 0 | `suit` | `8+` | one suit | 16 581 | +26.66 / +29.42 (+- 4.5) | -17.18 / -16.42 |
| 0 | `suit+honours` | `9` | one suit | 162 754 | +17.37 / +17.75 (+- 1.3) | -16.13 / -16.17 |
| 0 | `suit+honours` | `10+` | one suit | 68 146 | +52.80 / +49.19 (+- 2.5) | -12.72 / -12.99 |
| 0 | `honours` | `4` | one suit | 165 427 | +8.58 / +7.95 (+- 1.2) | -15.85 / -16.03 |
| 0 | `honours` | `5+` | one suit | 98 864 | +44.61 / +44.51 (+- 2.1) | -13.71 / -13.64 |
| 0 | `pairs` | `4+` | one suit | 21 724 | +5.66 / +4.27 (+- 4.3) | -19.84 / -20.21 |
| 0 | `pairs` | `4+` | pungs | 21 724 | +3.90 / +3.59 (+- 3.2) | -7.73 / -7.65 |
| 0 | `value pair` | `yes` | one suit | 202 753 | +21.69 / +21.44 (+- 1.3) | -16.99 / -17.00 |
| 0 | `shanten` | `5+` | one suit | 224 815 | +5.53 / +4.68 (+- 0.8) | -12.85 / -12.91 |
| 0 | `suit x honours` | `0-4 x 5+` | one suit | 79 015 | +41.55 / +42.71 (+- 2.3) | -14.17 / -14.03 |
| 0 | `suit x honours` | `5 x 5+` | one suit | 16 036 | +54.95 / +50.03 (+- 5.2) | -12.83 / -12.64 |
| 0 | `suit x honours` | `6 x 3-4` | one suit | 55 532 | +11.03 / +11.95 (+- 2.0) | -16.22 / -16.11 |
| 0 | `suit x honours` | `6 x 5+` | one suit | 3 420 | +68.17 / +59.80 (+- 12) | -7.49 / -10.27 |
| 0 | `suit x honours` | `7+ x 3-4` | one suit | 14 712 | +35.32 / +28.63 (+- 4.4) | -12.73 / -13.86 |
| 0 | `suit x honours` | `7+ x 5+` | one suit | 393 | +34.68 / +45.56 (+- 30) | -12.21 / -5.08 |
| 0 | `pairs x shanten` | `3+ x 4+` | one suit | 68 563 | +4.73 / +4.45 (+- 2.0) | -17.77 / -17.78 |
| 3 | `suit+honours` | `10+` | one suit | 58 070 | +31.25 / +31.96 (+- 2.3) | -9.18 / -9.14 |
| 3 | `honours` | `5+` | one suit | 47 635 | +24.76 / +27.43 (+- 2.8) | -10.66 / -10.55 |
| 3 | `suit x honours` | `0-4 x 5+` | one suit | 33 328 | +16.85 / +19.02 (+- 3.2) | -11.51 / -11.57 |
| 3 | `suit x honours` | `5 x 5+` | one suit | 10 257 | +38.37 / +44.86 (+- 6.2) | -9.69 / -9.14 |
| 3 | `suit x honours` | `6 x 5+` | one suit | 3 409 | +61.11 / +55.59 (+- 11) | -7.27 / -6.59 |
| 3 | `suit x honours` | `7+ x 3-4` | one suit | 16 255 | +18.50 / +17.77 (+- 3.4) | -9.05 / -9.50 |
| 3 | `suit x honours` | `7+ x 5+` | one suit | 641 | +25.05 / +27.05 (+- 14) | -0.16 / -1.61 (not significant) |

No class is "points only" for the concealed plan, and none for pungs but `pairs` `4+` at K = 0.

**The oracle ceiling.** Within one table, a chooser that plays in each class the plan of the most points (Normal when none is
positive) gains over all the hands, in points a hand (with the wins % it costs):

| Table | K = 0, hindsight on both ranges | K = 0, chosen on decision, measured on confirmation | K = 3, hindsight | K = 3, decision to confirmation |
|-------|------|------|------|------|
| `suit` | +0.47 | +0.50 | 0.00 | 0.00 |
| `suit+honours` | +6.34 | +6.26 (wins -3.51) | +1.85 | +1.88 (wins -0.54) |
| `honours` | +5.77 | +5.71 (wins -4.00) | +1.25 | +1.32 (wins -0.51) |
| `pairs` | +0.11 | +0.09 | 0.00 | 0.00 |
| `value pair` | +4.37 | +4.34 (wins -3.44) | 0.00 | 0.00 |
| `shanten` | +1.15 | +1.05 | +0.02 | +0.03 |
| `suit x honours` | +5.51 | +5.49 (wins -2.44) | +1.55 | +1.61 (wins -0.66) |
| `pairs x shanten` | +0.36 | +0.18 | 0.00 | 0.00 |

The chosen plan is the one-suit plan in every gaining class. The hindsight and the honest choice agree to 0.1, so the gain is the
plans' and not the noise's: a chooser by one table of the dealt hand gains about **+5.5 to +6.3 points a hand** over all the hands,
for 2.4 to 4 points of wins %; after the third discard under +2. It is a floor for a chooser, not a ceiling: the plans are crude (the
one-suit discard reads no danger; winning, declaring and the wait are Normal's) and a class is read from one table at a time. By the
rule written before the run (points and wins) the ceiling would be zero, since no class has a plan with more wins.

**What follows (owner decision, 2026-12-01):** the strong levels choose a plan by the hand. First a fixed chooser from the classes
above, judged on a fresh range and given to level 6 if it holds (`mahjong-bot-hand-plan-rule`); then the plan search by rollouts
(`mahjong-hand-plan-search`), judged against that chooser, for the levels above it. The verdict of the self-play weights
(`docs/bot-weights.md`, "more points a hand, no more wins") is judged again by the points criterion (`mahjong-bot-weights-points`).

### The chooser by the hand (`mahjong-bot-hand-plan-rule`: level 6)

**The rule, fixed from the tables above before any number of its own:** the one-suit plan plays while the seat's own tiles (concealed
and melded, no bonus tiles) hold **5 or more honours, or 10 or more tiles of the longest suit and honours together**
(`HandSuitsThePlan`, `ComputerPlans.h`); else the play is Normal's, rng stream included. These are the classes that gain on both
ranges at K = 0 **and** at K = 3 (`honours` `5+`, `suit+honours` `10+`; `suit x honours` `7+ x 3-4` and `6 x 5+` lie inside them).
The classes that gain only on the dealt hand (`value pair`, `suit` `8+`, `suit+honours` `9`, `honours` `4`) are left out, because the
player keeps no memory: the rule is read from the view at each decision, so it must hold wherever in the hand it is read, and those
classes say nothing after the deal. A hand that grows into the classes later turns the plan on then; one that leaves them (or melds
two suits) plays Normal again. The knob is `planByHand` (with `handPlan=1`); the decision and confirmation ranges of the study were
not looked at again.

**The judgment:** three Normal seats, paired with Normal, 250 000 seeds (1 000 000 hands) on each of two ranges no run had seen,
Release, `--jobs=0`, `A=build/macos-release/bin/BagiMahjongArena`, `F=normal,normal:handPlan=1,planByHand=1`:

```bash
for R in 3000000 4000000; do $A --focus=$F --others=normal --first=$R --seeds=250000 --jobs=0; done
$A --focus=$F --others=random --first=3000000 --seeds=50000 --jobs=0
$A --plan-study --classes-at=0 --focus=$F --others=normal --first=3000000 --seeds=250000 --jobs=0
```

| Opponents | Range | Points a hand (paired) | Wins % (paired) | Its wins % | Avg win score |
|-----------|-------|------------------------|-----------------|------------|---------------|
| 3 Normal | `--first=4000` (exploration, 20 000 seeds) | +6.33 +- 1.01 | -4.54 +- 0.17 | 20.41 | 52.68 |
| 3 Normal | `--first=3000000` | **+6.97 +- 0.29** | -4.42 +- 0.05 | 20.53 | 53.31 |
| 3 Normal | `--first=4000000` | **+6.91 +- 0.29** | -4.42 +- 0.05 | 20.53 | 53.27 |
| 3 random | `--first=3000000` (50 000 seeds) | +50.97 +- 1.32 | -8.76 +- 0.16 | 74.01 | 63.65 |

Every row is significant. **It holds:** significantly positive points a hand on both fresh ranges, at the oracle's floor of a
chooser by one table (+6.3) and slightly above it, not worse against random seats. The price is 4.4 points of wins %; each of the
three Normal seats loses 2.3 points a hand to it. One-suit lines are in 9.3 % of its wins (Normal: 0.4 %).

**Where the points come from** (dealt-hand classes of the study, `--first=3000000`, paired with Normal):

| Table | Class | Hands | Points a hand | Wins % |
|-------|-------|-------|---------------|--------|
| `honours` | `0-1` | 204 067 | +0.85 +- 0.31 | -1.25 |
| `honours` | `2` | 269 213 | +0.95 +- 0.33 | -2.12 |
| `honours` | `3` | 263 239 | +1.84 +- 0.45 | -3.65 |
| `honours` | `4` | 165 191 | +9.47 +- 0.92 | -7.80 |
| `honours` | `5+` | 98 290 | +45.65 +- 2.06 | -13.69 |
| `suit+honours` | `0-6` | 171 578 | -0.24 +- 0.11 | -0.24 |
| `suit+honours` | `7` | 303 836 | -0.55 +- 0.23 | -1.31 |
| `suit+honours` | `8` | 295 016 | +1.65 +- 0.48 | -4.55 |
| `suit+honours` | `9` | 161 625 | +18.11 +- 1.15 | -11.05 |
| `suit+honours` | `10+` | 67 945 | +55.32 +- 2.50 | -12.52 |

**How often the plan is on.** About 10 % of the dealt hands hold 5+ honours and 7 % hold 10+ of a suit and honours, but the rule is
read at every decision, so the plan can switch on later. Measured over 30 000 seeds from `--first=3000000` (120 000 hands of the
focus seat, Release, `normal:handPlan=1,planByHand=1` against three Normal seats, paired with Normal on the same walls; the disabled
case `ArenaHandPlanShareTest` of `MahjongToolsTests`, `build/macos-release/bin/MahjongToolsTests --gtest_also_run_disabled_tests
--gtest_filter='ArenaHandPlanShareTest.*'`): the plan was not speed at some decision in **32.9 %** of the hands (39 432), and those
hands gain **+21.94 +- 2.53** points a hand against Normal's on the same walls; in the other 67.1 % the seat plays Normal's
hand to the last action (+0.00). Over all hands that is 0.329 x 21.94 = +7.2, the +6.97 of the table within its interval (that one is 250 000 seeds). A "decision" is any turn or claim
window of the seat after its `planFromDiscard` discards. A turn view holds 14 tiles (the draw included), a claim window 13, so "10+
of a suit and honours" can be met by 9 of 13 plus a matching draw, while the study's K = 3 classes were read on 13-tile hands after a
discard.

The hands one short of the rule on the deal
(`honours` `4`, `suit+honours` `9`) gain too, since many grow into it after a draw or two. The hands far from it lose a fraction of a
point (`suit+honours` `0-7`): the plan turned on late in a hand that grew into the classes. Speed: 8 us a decision in Release
(`--jobs=1 --time`, Normal 14 us on the same walls), no search.

**So level 6 is this profile** (`kLevel6Profile`); 7..10 played it as placeholders until level 7 took the self-play weights on top
of it (next section).

**The plan asks the rules** (`mahjong-levels-preset-plan`). The tables above are the classic's: under a preset where the one-suit
line pays nothing (`no-one-suit`) the plan costs points. So levels 6 to 10 carry `planWorthMin` (`kPlanWorthMinPermille`): the
plan is played only where a typical one-suit hand (`OneSuitPaysAtLeast`, `RuleQuestions.h`) pays at least that many thousandths of
what the same hand pays without its one-suit line; elsewhere level 6 is Normal and level 7 its weights alone, rng stream included.
The classic, and every preset that keeps the line, play as before (to the printed digit). Judged on two fresh ranges: under
`no-one-suit` level 6 reads +0.00 against Normal and level 7 +4.06 and +3.02 points a hand (it was -7.23 and -7.57 with the plan). The
threshold is 1150 permille, found on an exploration range. The numbers: `docs/rule-effects.md`.

### Level 7: level 6 with the self-play weights (`mahjong-bot-weights-points`)

The weights tuned by self-play (`docs/bot-weights.md`, "The judged run (stage 4)") change the discard order and the claims, not the
plan of the hand, so they act on the two thirds of the hands where level 6's plan never turns on; while the plan is active its steps
replace the weighted ones. An exploration probe (`--first=4000`, 20 000 seeds) gave +2.53 +- 0.67 points a hand over level 6, so the
judgment was fixed in the plan of the entry before any number of its own: the player
`6:weighted=1,wShanten=7698,wAcceptance=8,wKeep=1,wSafe=1,wClaimRank=0,wClaimValue=6229,wClaimMargin=1358,wClaimWall=0,wValueDiscard=4,wValueClaim=2`
(the weights unchanged, `weightedValueDepth` 1), two ranges no run had seen, 250 000 seeds each, three Normal seats, paired with
level 6 (it passes when significant and positive in points a hand on both) and with Normal; against three random seats not
significantly below level 6. Release, `--jobs=0`, `P` the player above:

```bash
for R in 5000000 6000000; do
  $A --focus=6,$P --others=normal --first=$R --seeds=250000 --jobs=0
  $A --focus=normal,$P --others=normal --first=$R --seeds=250000 --jobs=0
done
$A --focus=6,$P --others=random --first=5000000 --seeds=50000 --jobs=0
$A --focus=6,$P --others=normal --seeds=300 --jobs=1 --time
```

| Opponents | Range | Paired with | Points a hand | Wins % | Its wins % | Avg win score |
|-----------|-------|-------------|---------------|--------|------------|---------------|
| 3 Normal | `--first=5000000` | level 6 | **+2.21 +- 0.19** | -0.81 +- 0.06 | 19.70 | 55.11 |
| 3 Normal | `--first=6000000` | level 6 | **+2.15 +- 0.19** | -0.92 +- 0.06 | 19.59 | 55.09 |
| 3 Normal | `--first=5000000` | Normal | +9.14 +- 0.32 | -5.24 +- 0.07 | | |
| 3 Normal | `--first=6000000` | Normal | +8.85 +- 0.32 | -5.36 +- 0.07 | | |
| 3 random | `--first=5000000` (50 000 seeds) | level 6 | +5.62 +- 0.67 | -2.34 +- 0.16 | 71.59 | 67.56 |

Every row is significant. **It holds**, so it is **level 7** (`kLevel7Profile`); 8..10 played it as placeholders until level 8. Level 6 on the same
walls against Normal: +6.93 and +6.70 +- 0.29, a third and fourth range in line with its own judgment. Speed: 270 us a decision in
Release (the slowest 3.2 ms; level 6 14 us), the cost of the own-draws value of the two value weights; the browser build is not
measured. One-suit lines are 10.4 % of its wins (level 6: 9.4 %).

The weights re-tuned over level 6 (`mahjong-bot-weights-retune-plan`) did not make a level 8: +0.50 and +0.39 +- 0.11 points a hand
above level 7 on two fresh ranges, but significantly below it against random seats (`docs/bot-weights.md`, "Re-tuned over level 6").

### The chooser with the memory of the deal (`mahjong-bot-hand-plan-memory`)

Level 6 left out the classes that gain on the dealt hand only, because the player keeps no memory and those classes say nothing
after the deal. This entry gives the player one memory per hand and judges whether it pays. **The rule, fixed from the K = 0 rows of
"The large run: the verdict" before any number of its own:** the seat reads its hand **once**, on its first view of the hand (its
first decision, with no discard and no meld made), and keeps the answer until `StartHand()`. The dealt hand is "of the plan" when any of:

- 4 or more honour tiles (`honours` `4`, `5+`),
- the longest suit 8 or more tiles (`suit` `8+`),
- the longest suit plus honours 9 or more (`suit+honours` `9`, `10+`),
- a kind held twice or more that is a value tile of the seat (`value pair` `yes`).

While the answer is yes the one-suit plan is active whenever it is reachable (the melds hold no two suits), as at level 6 and 7. **The
stateless rule `HandSuitsThePlan` stays in force beside it** (5+ honours, or 10+ of a suit and honours): the plan is on when the memory
says yes or the view's own tiles suit it now, because those classes gain at K = 3 too and dropping them could only lose hands. The
player is level 7 with the memory, `7:planMemory=1`; the knob needs `planByHand` and does nothing without it, and it is in no level.

**The 14-tile approximation.** The study's tables are of the 13 dealt tiles. A seat's first view is 13 tiles in a claim window, but 14
on its own first turn (the draw is in the view and the player cannot tell it), and the 14-tile reading counts the drawn tile. Not taken,
with the reason: `shanten` `5+`, `pairs` and `pairs x shanten` (the entry does not name them, and a 14-tile shanten is not the study's),
the cells of the two-feature tables (they lie inside the four classes or are tiny).

**What a hand is.** A call, not a guess from the view (a heavenly win leaves the next hand's first view equal to the last):
`ComputerTable::StartHand()` re-arms all four players, called by `TableSession::NextHand()` after a successful `EndHand` and by
`ComputerTable::PlayMatch` after each `EndHand`. A player made mid-hand (a resume, a seat that turns computer) sees a view with a
discard or a meld first and plays the stateless rule, never Normal. The online rooms' computers were then made anew for every call
(since `mahjong-bot-level-8` a room keeps them for the match), so before their seat's first discard every view read as the deal (they
played the memory up to it) and after it they played the stateless rule. The memory draws nothing from the rng.

**The pass rule, fixed now.** On both fresh ranges the paired difference to level 7 in **points a hand** is significant and positive;
the wins % are reported as the price; against three random seats its points are not significantly below level 7's; the speed in Release
is reported. Intervals as in "Level 7: level 6 with the self-play weights". No threshold or class changes after any number. The
verdict is the owner's step: if it holds, `7:planMemory=1` is the candidate for level 8.

**The ranges:** `--first=9000000` and `--first=10000000`, 250 000 seeds each, none seen by any run. **The commands,** Release, `--jobs=0`,
`A=build/macos-release/bin/BagiMahjongArena`, `P=7:planMemory=1`:

```bash
for R in 9000000 10000000; do
  $A --focus=7,$P --others=normal --first=$R --seeds=250000 --jobs=0
  $A --focus=normal,$P --others=normal --first=$R --seeds=250000 --jobs=0
done
$A --focus=7,$P --others=random --first=9000000 --seeds=50000 --jobs=0
$A --focus=7,$P --others=normal --seeds=300 --jobs=1 --time
$A --plan-study --classes-at=0 --focus=7,$P --others=normal --first=9000000 --seeds=250000 --jobs=0
```

The last run says which of the four classes carry the gain.

**The result** (Release, `--jobs=0`; the player of every row is `7:planMemory=1`, 1 000 000 hands each, three Normal seats unless said):

| Opponents | Range | Paired with | Points a hand | Wins % | Its wins % | Avg win score |
|-----------|-------|-------------|---------------|--------|------------|---------------|
| 3 Normal | `--first=9000000` | level 7 | **-2.91 +- 0.22** | -3.82 +- 0.04 | 15.84 | 61.44 |
| 3 Normal | `--first=10000000` | level 7 | **-2.89 +- 0.22** | -3.81 +- 0.04 | 15.85 | 61.13 |
| 3 Normal | `--first=9000000` | Normal | +6.07 +- 0.34 | -9.11 +- 0.06 | | |
| 3 Normal | `--first=10000000` | Normal | +5.86 +- 0.34 | -9.10 +- 0.06 | | |
| 3 random | `--first=9000000` (50 000 seeds) | level 7 | +20.65 +- 1.13 | -7.75 +- 0.15 | 63.97 | 82.70 |

Every row is significant. Level 7 on the same walls: 8.98 and 8.76 points a hand against Normal, 19.66 % wins, average win 55.13 and
54.91 (random seats: 215.92, 71.72 %). The player is more often the one who gives the win (20.73 % of the hands against 19.84 %, paired
+0.89 +- 0.06), declares its calling hand less often (36.6 % against 44.4 %) and wins bigger (61 against 55): fewer wins for size,
and on a Normal table the size does not pay for them (about -3 points a hand). Against random seats the trade pays (+20.65).

**The attribution** (`--plan-study --classes-at=0`, `--first=9000000`, rows are 7:planMemory=1 minus 7 on the same walls, points a
hand, share of the 1 000 000 hands): **every class of the rule is negative**, none carries a gain.

| Class of the dealt hand | Share | Points a hand | Wins % |
|-------------------------|-------|---------------|--------|
| `honours` 4 | 16.6 % | -3.14 +- 0.79 | -7.08 +- 0.15 |
| `suit` 8+ | 1.7 % | -2.59 +- 1.90 | -4.19 +- 0.43 |
| `suit+honours` 9 | 16.2 % | -2.26 +- 0.61 | -4.37 +- 0.12 |
| `value pair` yes | 20.2 % | -5.33 +- 0.78 | -7.85 +- 0.15 |

`honours` 5+ (9.9 %) and `suit+honours` 10+ (6.9 %) play identically (+0.00: the stateless rule already covers them). The rows that
are no class of the rule are negative as well (`value pair` `no`, 79.8 % of the hands, -2.30 +- 0.20; `suit` 0-4 -3.79, `suit+honours` 8 -4.35, `honours` 3 -4.83, `shanten` 0-2 -7.18):
none is positive. `value pair` yes loses the most of the four.

**Speed** (300 seeds of the exploration range `--first=4000`, `--jobs=1`, the load average of the machine 20..28, so noisy): 182 us a
decision, the slowest 3.2 ms (level 7: 275 us, 79 ms in the same run; 270 us in its own record above). The memory costs nothing
measurable: a hand with the plan on plays the plan's steps instead of the own-draws value of level 7's weights. The browser build is not measured.

**It does not hold.** Against level 7 the points a hand are significantly **negative** on both fresh ranges (about -2.9), so the
player stays stateless, `planMemory` stays an arena knob that is off in every level, no level is changed, and the code of the memory
stays as it is for a later entry to use or remove. Against random seats it is not below level 7 (+20.65), and against Normal it is
above Normal (+6.0) but below level 7's own +8.9: both decide nothing. The 14-tile approximation and the online rooms' computers are
as written above.

**Why the memory lost: no defect, the rows were gains over Normal.** Exploration (`--first=4000`, 60 000 seeds), `--plan-study
--classes-at=0 --focus=normal,normal:handPlan=1,6,6:planMemory=1 --others=normal`, points a hand **against Normal** by the class of
the dealt hand:

| Class | One-suit plan from the deal (`normal:handPlan=1`) | Level 6 (stateless) |
|-------|------|------|
| `honours` 4 | +7.14 +- 2.29 | +9.81 +- 1.91 |
| `suit+honours` 9 | +18.29 +- 2.62 | +19.26 +- 2.39 |
| `value pair` yes | +20.67 +- 2.70 | +24.96 +- 2.40 |
| `suit+honours` 10+ | +50.13 +- 4.94 | +50.13 +- 4.94 |

The K = 0 rows the rule was built from are gains over Normal, and the stateless rule already has them (the arena makes new players for
every hand, so nothing leaks between hands): the memory had nothing to add, and turning the plan on from the deal is worse than waiting
until the hand grows into the rule. The four intervals overlap, so the table does not say by how much; the judged run above does.
On `suit+honours` 10+ (and on `honours` 5+) level 6 equals a plan that is never left: in practice the plan stays on once it is on there.
**Leaving a far plan is therefore the untried direction** (`mahjong-bot-plan-failures`, next section). `--plan-study --classes-at=K` with K > 0 refused
`7,7:planMemory=1` when the run above was made (`WithoutPlan` did not clear `planMemory`); it clears it now, with the two leave knobs, and the run above used K = 0.

### Where the plan hands end (`mahjong-bot-plan-failures`)

Slice 1 of 3. **The question:** the one-suit plan is the largest step of the scale (level 6: +7 points a hand over Normal), and nothing
says how the hands in which it is active end, when they are lost and what that costs, so a level on top of the plan would be a guess.
The weights are not the place (re-tuned over level 6 they gave +0.4..+0.5, `docs/bot-weights.md`). This slice only measures; no
`LevelProfile` field, no knob and no level changes. Everything below is written **before any number of the mode was seen**; the
numbers go after it.

**The mode and the commands** (`docs/bot-arena.md`, "Where the plan hands end"; Release, `A=build/macos-release/bin/BagiMahjongArena`):

```bash
$A --plan-failures --focus=7 --others=normal --first=4000 --seeds=60000 --jobs=0
$A --plan-failures --focus=6 --others=normal --first=4000 --seeds=60000 --jobs=0
# determinism: --seeds=200 at --jobs=1 and --jobs=0, cmp is empty
```

The focus player is one profile with a plan (`handPlan` not the speed plan, no `planMemory`). The tool makes its comparator: the same
profile with `handPlan = 0`, `planFromDiscard = 0`, `planByHand = false`, `planMemory = false`, the same weights (level 7 without the
plan). Every seed is played for the focus seat on each of the four seats against three `others`, once with the plan player and once with
the comparator, on the same wall. **A hand** is one (seed, seat); the seed is the independent unit, so every interval is the clustered
mean over seeds (`ClusteredMean` of `ArenaPlanStudy.h`, 95 %).

**A plan hand** is a hand in which `ActiveHandPlan(MakeTableView(hand, seat), profile)` is not the speed plan at some own decision of
the seat (the test of `tests/ArenaHandPlanShareTest.cpp`). A never-active hand plays as its comparator (a knob that is off draws nothing
from the rng), so a paired difference over all hands is the share of the plan hands times their difference; the run counts a hand that
was never active and still differs in points (expected 0).

**The five ends of a plan hand** (by the plan run): `won one-suit` (the winner's `winKinds` hold `OneSuitWithHonours` or
`OneSuitNoHonours`), `won other`, `lost, own discard` (another seat won on the seat's discard, a robbed kong it owned included),
`lost, other` (another seat won otherwise, self-draws too), `drawn`.

**The state when the plan turns on** (the first own decision with the plan active), in bins fixed now:

| Feature | Bins |
|---------|------|
| discard number | `0`, `1-2`, `3-5`, `6-8`, `9+` |
| plan shanten (`PlanShantenOfView`, the one-suit plan's) | `<=1`, `2`, `3`, `4`, `5+` |
| plan shanten minus the shanten of the whole hand | `0`, `1`, `2`, `3+` |
| honours | `<=3`, `4`, `5`, `6`, `7+` |
| suit + honours | `<=9`, `10`, `11`, `12`, `13+` |

Changing a bin after a run makes it another study.

**The ceiling rule, one for all.** The ceiling of a change that touches a set S of hands is `max(0, -(sum over S of (plan points -
comparator points))) / (all hands)`: points a hand over all hands, interval clustered by seed. The change makes S play as the
comparator, so a ceiling is an **upper estimate**: the later discards and claims of a real probe are not in it. Rows: **leave a plan**
(S = the plan hands with the plan active at an own turn of discard number N or later with plan shanten above K, N 2..10, K 0..4: the
grid the probe of stage 2 is chosen from), **do not turn on late** (S = the plan hands whose first active decision is at discard N or
later, N 1..8), **danger inside the plan** (S = the plan hands lost by the seat's own discard: by this rule and the raw one, their plan
points taken to 0), **claims** (S = the plan hands that refused a legal claim while the plan was active). **The weights inside the
plan** are not measured here: the known +0.4..+0.5 of `docs/bot-weights.md` is quoted.

**The ranges.** Exploration only: `--first=4000 --seeds=60000` for level 7 and for level 6 (the 32.9 % of the hands and +21.94 +- 2.53
against Normal came from `--first=3000000`, a range level 6 was judged on, so it is not reused). **Never reused for judging:** 3 000 000
.. 4 249 999 (level 6), 9 000 000 .. 10 249 999, 20 000 000 .. 20 019 999, 21 000 000 .. 21 019 999, 1 000 000 .. 2 249 999 (the plan
study) and the older ones above. No fresh range is spent in this slice.

**The criterion and the threshold.** Points a hand over all hands; wins % only as the price (owner, 2026-12-01). The threshold of the
entry: a probe must give **+1 point a hand over all hands against level 7**. Below it no level 8 is built on the plan, and the next step
is `mahjong-hand-plan-search`. The report prints the threshold beside the largest ceiling.

**The result** (Release, `--jobs=0`, `--first=4000 --seeds=60000`, 240 000 hands a run, exploration: the range is still reusable for
exploration, never for judging; 4 minutes for level 7 and 31 seconds for level 6 on a loaded machine; the same bytes at `--jobs=1` and
`--jobs=0` on 200 seeds, `cmp` empty). In every run **the never-active hands that differ from their comparator are 0** (the contract of
the knobs holds). Points a hand, the plan run minus the comparator on the same wall, clustered by seed.

**Level 6 reproduces the old numbers.** Plan hands 33.02 % of the hands (the old 32.9 %), +20.36 +- 1.80 per plan hand against Normal
(the comparator of level 6 is Normal; the old +21.94 +- 2.53: within the intervals), +6.72 +- 0.59 over all hands (the old +7). So the
mode measures what the old test did, with the range of exploration.

**How the hands of level 7 end** (part 1; the player is level 7, the comparator level 7 without its plan; 90 331 plan hands, 37.64 % of
the hands; the plan hands gain +9.69 +- 1.67 each, all hands **+3.65 +- 0.63**):

| End of the plan hand | Share of plan hands | Plan points | Comparator points | Plan - comparator | Share x difference over all hands |
|----------------------|---------------------|-------------|-------------------|-------------------|-----------------------------------|
| won one-suit | 5.71 % | 765.68 | 162.97 | **+602.70 +- 15.53** | **+12.96** |
| won other | 4.62 % | 284.64 | 218.98 | +65.65 +- 6.16 | +1.14 (all won-other hands, +6.52 each) |
| lost, own discard | 22.49 % | -16.73 | 13.66 | -30.40 +- 2.30 | -2.57 |
| lost, other | 66.65 % | -17.98 | 13.01 | -30.99 +- 1.31 | -7.78 |
| drawn | 0.53 % | 0.00 | 55.21 | -55.21 +- 20.09 | -0.11 |

(The last column is the row of the "all hands" table: share of all hands times the difference; the five add up to +3.64, the table's
+3.65.) The picture: **the plan is a lottery.** 89 % of its hands are lost, and the 5.7 % that end on a one-suit line (2.15 % of all hands)
carry +12.96 points a hand over all hands; everything else costs 9.3. Level 6 is the same (one-suit wins 6.09 % of plan hands, +652.52
each; lost 88.3 %). **A hand lost by the seat's own discard is a big part by count, not by excess:** 22.49 % of plan hands against 18.46 %
for their comparators (the cross table, column `own`), so the plan adds 4.0 points of plan hands to the discards that give the win, and a
lost hand costs about the same either way (-16.7 own, -18.0 other).

**When the plan turns on** (part 2, by the first own decision with the plan active; plan - comparator per plan hand):

(The plan-shanten bin of part 2 mixes the reads of an own turn, 3n + 2 tiles, and of a claim window, 3n + 1: the first active decision
is either, so the shanten of the same hand differs by the discard that is still to come.)

| Bin | Plan hands | Plan - comparator |
|-----|------------|-------------------|
| discard `0` | 56.77 % | **+22.34 +- 2.55** |
| discard `1-2` | 15.71 % | +0.05 +- 3.88 |
| discard `3-5` | 19.40 % | **-11.12 +- 2.76** |
| discard `6-8` | 6.30 % | **-11.43 +- 3.50** |
| discard `9+` | 1.83 % | **-6.59 +- 4.15** |
| plan shanten minus whole `0` / `1` | 11.94 % / 49.87 % | **+37.04 +- 5.87** / **+17.63 +- 2.55** |
| plan shanten minus whole `2` / `3+` | 35.24 % / 2.96 % | **-8.34 +- 2.37** / **-19.78 +- 5.31** |
| honours `6` / `7+` | 8.00 % / 2.27 % | **+51.53 +- 8.83** / **+73.35 +- 20.49** |
| honours `<=3` | 33.36 % | -1.76 +- 2.40 |
| suit + honours `11` / `12` | 7.88 % / 1.42 % | **+44.75 +- 8.11** / **+28.62 +- 18.77** |
| suit + honours `10` | 65.65 % | +6.32 +- 1.95 |
| plan shanten `4` / `5+` | 33.92 % / 37.02 % | **+12.62 +- 3.15** / **+13.68 +- 2.65** |

(The wins % columns and the other bins are in the run's output, not pasted.) A plan that turns on **late loses** (discards 3-5, 6-8, 9+:
-11.1, -11.4, -6.6; wins % -12.7, -7.2, -2.7; the gave-the-win share up 5.9, 5.4, 6.1 points), and one that turns on **when the whole hand is
close but the plan is two shanten behind it loses** (-8.3, -19.8). A plan that turns on from the deal, or with a hand that is nearly
the plan already, wins. Plan shanten at the turn-on says little by itself (`2`, `3` n.s.; `4`, `5+` win): a far plan at the start is
not the failure; a far plan after many discards is (the course).

**The course** (part 3, own turns of plan hands): at the same discard number a lost hand is far behind a won one. At discard 6 the won
hands stand at plan shanten 1.77 (13.3 % ready on the plan), the lost hands at 2.77 (1.8 % ready); at discard 9 won 1.09 (34.7 %), lost
2.00 (8.9 %); at discard 12 won 0.62 (57.0 %), lost 1.40 (21.8 %). The lost hands are 89 % of the hands, so most of the plan hands are
at plan shanten 2 and more at discard 6-8 and the plan stays on. **The plan hardly ever turns off:** 2.88 % of plan hands switch it off
at all (0.05 switches a hand), and half of those are the hands that end `won other` (32.66 % of them: the plan left because the melds
hold two suits or the hand left the classes, and the hand won another way); in the lost hands 1.5..1.7 %. **It refuses a legal chow,
pung or kong in 15.25 % of plan hands** (15 638 refusals); in the hands that win on one-suit 8.45 %, in `won other` 19.92 %.

**The ceilings** (part 4; the rule above, level 7, points a hand over all hands; `*` the gain's interval is above 0; the threshold is
**+1.00**; K = 0 is 0.00 in every row and N = 2 is 0.00 in every column, not pasted):

| Leave a plan: ceiling, discard N \ plan shanten > K | K=1 | K=2 | K=3 | K=4 |
|-----------------------------------------------------|-----|-----|-----|-----|
| N=4 | 0.00 | 0.43 | 0.84* | 0.36* |
| N=5 | 0.00 | 1.46* | 0.92* | 0.33* |
| N=6 | 0.55* | **1.89*** | 0.93* | 0.25* |
| N=7 | 1.11* | **1.85*** | 0.77* | 0.19* |
| N=8 | **1.36*** | 1.49* | 0.53* | 0.12* |
| N=9 | 1.26* | 1.09* | 0.31* | 0.07* |
| N=10 | 1.10* | 0.73* | 0.17* | 0.03* |

The set of cell (6, 2) is 40 093 of the 240 000 hands (16.7 %), of (8, 1) 37 419 (15.6 %), of (5, 2) 51 593. For level 6 the same grid
is smaller (the largest 1.09 at (7, 2), 0.86 at (6, 2), 0.35 at (8, 1)): level 7's comparator, level 7 without its plan and with level 7's own weights,
is the stronger one (why the plan leaves more behind there is not examined).

| Change | Set | Ceiling, level 7 (level 6) |
|--------|-----|----------------------------|
| do not turn on late | first active at discard >= 1 / >= 3 / >= 4 / >= 6 | 1.13 / 1.13 / 0.85 / 0.32 (0.32 / 0.62 / 0.57 / 0.34) |
| danger inside the plan | lost by the seat's own discard, by the rule / raw | 2.57 / 1.42 (1.98 / 0.87) |
| claims | refused a legal claim | 0.61 (0.30) |
| the weights inside the plan | not measured | +0.4 .. +0.5 (`docs/bot-weights.md`) |

**What the ceilings can and cannot say.** A ceiling is an upper estimate in two ways. A real probe plays the hand on from the
state of the plan, not from the comparator's; and **the sets are chosen by what the plan run did, and the comparator is not chosen**,
so a hand picked for being far at discard N looks worse than its comparator partly by the choice (the regression to the mean); how
much, only a probe says. Two rows are worse than that: **`danger` is chosen by the end of the plan run** (the hand lost on the seat's own
discard), so its ceiling is the loss of a class defined by the loss: 2.57 is not a size of a change (the same rule gives 7.78 for
`lost, other`, which no change touches). The sets of the leave grid and of the late turn-on are chosen by the state at a turn (the prefix
of the hand), so they are the ceilings to read; the report's final line (`largest ceiling: 2.57 ... reached`) is the danger row and
**not** the verdict. The rows overlap (a late far plan is in both the leave and the late grids): do not add them.

**What the numbers say, plainly.**

- *Does a plan hand that is far at discard N lose?* Yes: of the hands whose plan shanten is above 2 at some own turn from discard 6 on
  (16.7 % of all hands) the plan loses 11.3 points each against its comparator, 1.89 points a hand over all hands as a ceiling, above
  the +1 line in 9 cells of the grid ((5, 2), (6, 2), (7, 1), (7, 2), (8, 1), (8, 2), (9, 1), (9, 2), (10, 1)): the plan that does not
  turn off wastes the hand that a comparator plays on. Whether leaving it recovers that is the probe (the leave probe plays the hand on without the plan).
- *Is a hand lost by the seat's own discard a big part?* By count, 22.5 % of plan hands; by excess over the comparators, 4.0 points of
  plan hands (18.46 % without the plan). Even if every such hand became a zero (the raw ceiling), the gain is below 1.5 points over all
  hands and the real one is far less, because a hand saved from a discard is still often lost (a lost hand costs -18.0 when the win is
  another's, against -16.7 when it is on the seat's discard); at best the excess 4.03 % x 16.73 points x 37.64 % of the hands is
  0.25 points a hand over all hands (a back-of-the-envelope bound of the excess, not a measured number). **Not worth a probe**, and not
  worth stage 3 as an entry on its own.
- *How often does the plan switch?* Rarely: 0.05 switches a plan hand. The plan is not left by the rule; a probe that leaves it by the
  shanten has room (the state of a far plan is not tested by the rule at all).
- *The claim refusals:* 15.3 % of plan hands refuse a legal claim and the ceiling is 0.61 (0.30 at level 6): **below the +1 line, not
  worth a probe** (it is part of the plan's hands the leave probe touches anyway).

**Which probes are worth stage 2 and 3.**

1. **Stage 2, the leave probe, yes** (two knobs of `LevelProfile`, off by default, in no level, as the plan of the entry says): the
   ceilings of the cells (6, 2), (7, 2), (5, 2) and (8, 1) are above +1 (1.89, 1.85, 1.46, 1.36), the interval of each is above 0 and the
   sets are 12..21 % of the hands (the cell (7, 2) is 12.0 %). **The cells to try first, on `--first=4000`:** (N = 6, K = 2) and (N = 8, K = 1) (the two with
   different shape: an early cut of a far plan and a late cut of any plan that is not ready), then (N = 5, K = 2) and (N = 4, K = 3)
   (0.84); the cells with K = 3, 4 and with N >= 9 are below +1 or near it and are not tried. The cell that wins on exploration goes to
   the judged run on two ranges not in the spent list (the rule: the plan's points a hand over all hands against level 7, paired, the
   threshold +1, wins % as the price, three random seats reported).
2. **Stage 3, danger inside the plan: no** (the bound of 0.25 above; the ceiling of the rule is not one). **Claims: no.**
3. (Superseded by the owner's decision of 2026-12-02, see "The leave probe (stage 2)", item 3.) **Stage 3, a stricter hand after discard N as the stand-in of "do not turn on late": maybe, after stage 2**, and only if the leave
   probe leaves something: the ceiling of late turn-on is 1.13 for level 7 (N >= 1..3) but 0.62 at best for level 6, a hand that turns on
   late is in the leave sets too (the overlap), and the stand-in is a rule of the hand, not of the memory, that must be tried as a probe
   (the first candidate N = 3 or 4, the discard numbers at which the late bins turn negative).
4. (Superseded by the same decision: stage 2 stopped at the exploration, no level 8 is built on leaving a far plan.) If no leave cell holds in stage 2 (below +1 against level 7 on the judged range), no level 8 is built on the plan and the next step
   is `mahjong-hand-plan-search`.

**Ranges spent by this run:** `--first=4000 --seeds=60000` for level 7 and level 6 (exploration; still reusable for exploration).
No judged range is spent. Not run: `macos-profile`, `MahjongTableAllocTest`, `/perf`.

#### The leave probe (stage 2)

Slice 2 of 3. Everything in this part down to "What is recorded" is written **before any number of the probe was seen**; the numbers go
after it, under their own headings, and the rule is not changed after them.

**The question.** The stage 1 ceilings say the plan loses against its comparator in the hands whose plan is far after the first discards
(1.89 points a hand over all hands at most, in nine cells above +1). Does **leaving** such a plan keep a part of that, and is the part
**+1 point a hand over all hands against level 7**, the threshold of the entry? The likeliest answer is no: a ceiling is an upper estimate
(the sets are chosen by what the plan run did and the comparator is not chosen; the later play of a real probe is not in it), so the probe
is expected to keep only a part of it; the grid is there to measure how large.

**The knobs** (`LevelProfile`, `ComputerLevel.h`; off by default and **in no level**, so levels 6, 7 and Normal play byte for byte as
before): `planLeaveFrom` = N (0 = off, else 1..`kPlanFromDiscardMax`) and `planLeaveAbove` = K (0..`kPlanLeaveAboveMax` = 6). The plan is
off at a decision when the seat has made at least N discards in the hand and `PlanShantenOfView(view)` is **above** K; a plan that is
off plays the profile's own steps (level 7's weights included), as the comparator of stage 1 does. Read from the view alone: no memory,
no rng is drawn, and a knob that is off draws nothing. The reading is the same at an own turn (3n + 2 tiles) and in a claim window
(3n + 1), because the shanten of 3n + 2 tiles is that of its best discard, which is what the window reads after the seat's discard.
`--focus=7,7:planLeaveFrom=6,planLeaveAbove=2` sets them (`docs/bot-arena.md`); the plan study's `WithoutPlan` and the plan-failures
comparator clear them.

**The four cells** (N, K), chosen from the stage 1 record and from nothing else: `7:planLeaveFrom=6,planLeaveAbove=2` (ceiling 1.89, the
largest, an early cut of a far plan), `7:planLeaveFrom=8,planLeaveAbove=1` (1.36, a different shape: a late cut of any plan that is not
ready), `7:planLeaveFrom=5,planLeaveAbove=2` (1.46) and `7:planLeaveFrom=4,planLeaveAbove=3` (0.84), the order of the record's "the cells
to try first". The cell (7, 2), 1.85, is next to (6, 2) and is not added; the cells with K = 3, 4 and with N >= 9 are below +1 or near it
and are not tried.

**The commands** (Release, `A=build/macos-release/bin/BagiMahjongArena`, `--jobs=0`; `C` is the spec of the cell the rule picks):

```bash
G='7,7:planLeaveFrom=6,planLeaveAbove=2,7:planLeaveFrom=8,planLeaveAbove=1,7:planLeaveFrom=5,planLeaveAbove=2,7:planLeaveFrom=4,planLeaveAbove=3'
$A --focus=$G --others=normal --first=4000 --seeds=60000 --jobs=0                      # the exploration: five players on 240 000 hands each
$A --focus=7,$C --others=normal --first=11000000 --seeds=250000 --jobs=0              # judged, range 1
$A --focus=7,$C --others=normal --first=12000000 --seeds=250000 --jobs=0              # judged, range 2
$A --focus=7,$C --others=random --first=11000000 --seeds=50000 --jobs=0               # reported, not a gate
# determinism before the long runs: --seeds=200 at --jobs=1 and --jobs=0, cmp is empty
```

Every cell is paired with level 7 on the same walls. A cell changes only the hands in which its plan is on at some decision from discard N
on, and the rest of its hands play identically to level 7's, so the report's `points/hand` of a cell is the points a hand **over all
hands**, and `wins %` is the price.

**The ranges.** Exploration: `--first=4000` (60 000 seeds), reusable for exploration, never for judging. Judged: `--first=11000000` and
`--first=12000000`, 250 000 seeds each, played once as they stand (a range is never replayed with another cell). The ranges spent by the
older records stay spent: 3 000 000 .. 4 249 999, 5 000 000 .. 5 249 999, 6 000 000 .. 6 249 999, 7 000 000 .., 8 000 000 ..,
9 000 000 .. 10 249 999, 20 000 000 .., 21 000 000 .., 1 000 000 .. 2 249 999 and the ranges of the tuning ledger; after this part also
11 000 000 .. 11 249 999 and 12 000 000 .. 12 249 999, **if** the judgment is run.

**The rule of the verdict** (fixed now):

1. *Exploration* decides nothing by itself except to stop. The cell for judgment is the one with the **largest paired `points/hand`**
   against level 7. **If the upper end of its interval is below +1.00, the exploration excludes the threshold: no judged range is spent**
   (the best of four cells on 60 000 seeds is an optimistic reading, so a best cell that does not reach +1 leaves no cell that would).
2. *Judgment*, only otherwise: the best cell against level 7 and three Normal seats, 250 000 seeds on each of the two ranges. It
   **holds** when on **each** range the paired `points/hand` is at least **+1.00** and its interval excludes 0; otherwise it does not
   hold. The wins % (the price), the win score and, against three random seats (`--first=11000000 --seeds=50000`), the points are
   reported, not gates (the criterion is points a hand, owner 2026-12-01).
3. **What a stop or a fail means here.** Only "no level 8 on leaving a far plan". Since the owner's decision of 2026-12-02 (after slice 1)
   the entry has a second probe, **decide once, when the plan would turn on**, which is stage 3 and is done whatever this probe gives; the
   verdict "no level 8 on the plan" (and `mahjong-hand-plan-search` as the next step) is written **only at the end of the entry, after both
   probes, alone and together, are measured**. The two items of "Which probes are worth stage 2 and 3" above that make stage 3 depend on
   this probe (3 and 4) are superseded by that decision. The ranges for the second probe and for the pair are not named or spent here;
   stage 3 takes them outside the spent list above.
4. If the cell holds, this record keeps the text of an entry for a level 8 on it (the conductor files it; the developer writes nothing to
   the store), as the candidate that the second probe and the pair may beat: if the probes hold, the better of the three is the one a
   level 8 is built on, and `mahjong-bot-weights-deep-run` waits for it as the entry says. If it does not hold, no level 8 is built on
   leaving a far plan.

**What is recorded either way:** the four rows of the exploration (paired `points/hand` and `wins %` against level 7 with the intervals),
each cell's mean over its stage 1 ceiling (the part of the ceiling the probe kept), the share of the hands a cell touches if the report
gives it, the determinism line and the time; then the cell chosen by the rule and what the rule says (stop, or judge); in the judged
case the table of both ranges and the random-seat row, the verdict by item 2, and the ranges spent.

**The exploration** (`--first=4000 --seeds=60000`, five players on 240 000 hands each, the other three seats Normal; Release, `--jobs=0`;
the output `explore.out` is kept outside the repository). Determinism before the run: the same five players on 200 seeds at `--jobs=1` and
`--jobs=0`, `cmp` empty. Time: 1 000 seeds took 17 s, the 60 000 seeds 10 min 16 s (about 5 700 CPU-seconds); the estimate of the plan
was 10..15 minutes. Paired against level 7 on the same walls (points a hand over all hands; wins %; the stage 1 ceiling of the cell and
the part of it the probe kept, the mean over the ceiling):

| Cell (N, K) | points/hand vs 7 | wins % vs 7 | ceiling (stage 1) | mean over ceiling |
|-------------|------------------|-------------|-------------------|-------------------|
| (6, 2) | -0.09 +- 0.21 | +0.60 +- 0.04 | 1.89 | -5 % |
| **(8, 1)** | **+0.06 +- 0.17** | +0.29 +- 0.03 | 1.36 | +4 % |
| (5, 2) | -0.21 +- 0.29 | +1.03 +- 0.05 | 1.46 | -14 % |
| (4, 3) | -0.56 +- 0.23 (significant) | +0.51 +- 0.04 | 0.84 | -67 % |

Level 7 itself plays 9.12 +- 0.65 points a hand and wins 19.68 % of its hands against three Normal seats on these walls; the cells 9.03,
9.18, 8.92 and 8.57, wins 20.27, 19.96, 20.71 and 20.18 %. The report gives no share of the hands a cell touches (the sets of stage 1:
15.6 % of the hands at (8, 1), 16.7 % at (6, 2), 21.5 % at (5, 2)).

**What the probe did, plainly.** Leaving a far plan wins **more** hands (+0.3 to +1.0 points of wins %, the plan was not a price here) and
gives up the points of them: the average win score falls from 55.1 to 53.9..54.8, the share of the won hands that are one suit with
honours from 10.4 % to 8.8..9.8 %, and the standing score over the lost hands falls by 0.15..0.72, while the hands given to another seat's
win fall by 0.4..0.85 points of the hands. The two effects cancel in points: the best cell is +0.06, the
others are below 0 and (4, 3) loses 0.56 significantly. **Of the ceilings the probe
kept none to a few percent**: the stage 1 ceilings (0.84 .. 1.89) were the upper estimate the record said they were (the sets are chosen by
what the plan run did, and the comparator is not chosen), and the later play of a real probe takes all of it.

**The cell chosen by the rule:** (8, 1), the largest paired `points/hand` (+0.06), and the upper end of its interval is **+0.23**, below
+1.00. **The rule (item 1) says stop: the exploration excludes the threshold, no judged range is spent.**

**The verdict of the leave probe.** **No level 8 on leaving a far plan.** The rule's item 1 stopped the probe at the exploration: the best of
the four cells, (8, 1), is +0.06 +- 0.17 points a hand over all hands against level 7, its upper end +0.23 is far below the threshold
+1.00, and the other three are at or below zero. No judged range was played, no random-seat run was made, and no entry for a level 8 is
written. By item 3 this is not yet the verdict of the entry: "no level 8 on the plan" and `mahjong-hand-plan-search` as the next step are
written after the second probe (decide once, when the plan would turn on) and the pair of the two are measured in stage 3.

**Ranges spent by this part:** only `--first=4000` (exploration, still reusable for exploration); 11 000 000 .. 11 249 999 and
12 000 000 .. 12 249 999 are **not** spent and stay free for stage 3. Not run: `macos-profile`, `MahjongTableAllocTest`, `/perf`.

**For stage 3.** A stricter hand after discard N as a stand-in of "do not turn on late" is **not favoured** by these numbers: the leave
probe, whose sets contain the hands that turn on late and are far, kept none of its ceilings (the late-on ceiling 1.13 at level 7 overlaps
them), and a rule that also gives the plan up for a hand shape wins more hands for fewer points a hand. What the leave grid says to the
second probe: a seat that stops the plan late wins more and smaller (+0.3 .. +1.0 points of wins %, win score down 0.3 .. 1.2), so a
"decide once" that says no changes the same trade; it is judged by points a hand, not by wins.

#### Decide once (stage 3)

Slice 3 of 3, the second probe: at the first decision of a hand at which the plan would be active the seat decides once whether this hand
plays the plan. The part is written in order; the rule of the verdict, the cells and their numbers follow the lines below as the slice gets done.

**The cross table of the turn-on state** (part 5 of `--plan-failures`, `docs/bot-arena.md`). The owner allows a late or a far plan to keep an
exception for hands rich in honours or in suit + honours only if a cross table of the turn-on states shows them; part 2 is one-dimensional.
Part 5 crosses the bins of part 2, unchanged: plan minus whole shanten x discards, x honours, x suit + honours, and discards x honours. It also cuts
the **gap set** (plan minus whole shanten 2 or 3+, the hands `planDecideGap = 2` would refuse) by `honours >= 5`, `>= 6`, `suit + honours >= 11`, `>= 12`.

**The criterion** (fixed in the plan of the slice before the numbers). A cut of the gap set **qualifies** for an exception knob
(`planDecideKeepHonours` = H or `planDecideKeepSuit` = S, never refusing a hand over its threshold) when the plan run minus the comparator on its
hands, per plan hand, is above 0 with an interval above 0, the cut holds at least 3 % of the plan hands and it is not `few`. A cut that does not
qualify gives no knob. The late set (`planDecideFrom`) takes no exception: its table, discards x honours, is for the record.

**The run:** `A --plan-failures --focus=7 --others=normal --first=4000 --seeds=60000 --jobs=0`, Release, 4 min 57 s; 90 331 plan hands of 240 000
(37.64 %). Determinism first: `--seeds=200` at `--jobs=1` and `--jobs=0`, `cmp` empty; parts 1 to 4 of the 200-seed report are the same bytes as
before part 5 existed. The table that carries the point (points a hand of the plan hands, the plan run minus the comparator; the other cross rows are not pasted):

| plan - whole x honours | <=3 | 4 | 5 | 6 | 7+ |
|------------------------|-----|---|---|---|----|
| 0 | +25.75 +- 10.75 | +31.54 +- 10.75 | +25.36 +- 10.10 | +67.46 +- 16.68 | +63.36 +- 29.04 |
| 1 | +5.17 +- 3.73 | +12.27 +- 5.04 | +19.35 +- 4.31 | +50.24 +- 11.93 | +81.28 +- 30.35 |
| 2 | -15.26 +- 3.11 | -12.13 +- 5.08 | -4.24 +- 4.21 | +32.63 +- 20.77 | +81.44 +- 86.40 |
| 3+ | -12.26 +- 8.04 | -5.26 +- 6.18 | -24.95 +- 7.58 | 5 hands, few | no hand |

The gap set cut by the candidates:

| cut of the gap set | hands | share of plan hands | plan - cmp | qualifies |
|--------------------|-------|---------------------|------------|-----------|
| the gap set, all | 34 500 | 38.19 % | -9.23 +- 2.23 (significant) | |
| `honours >= 5` | 15 224 | 16.85 % | -3.18 +- 3.89 | no: not above 0 |
| `honours >= 6` | 1 289 | 1.43 % | +36.37 +- 20.32 (significant) | **no: 1.43 % of the plan hands, under 3 %** |
| `suit + honours >= 11` | 160 | 0.18 % | +2.00 +- 41.79 | no: the interval holds 0, under 3 % |
| `suit + honours >= 12` | 0 | 0 % | no hand | no |

**The verdict of the criterion: no exception knob is created.** The one cut that wins is the hands with six honours or more, a real and
significant +36 a hand, but they are 1.43 % of the plan hands (3.7 % of the gap set), under the 3 % the criterion asks; keeping them would be worth 0.2
points a hand over all hands at the most. The cut at five honours loses, and the suit + honours cuts are tiny or empty. `planDecideKeepHonours` and
`planDecideKeepSuit` are **not written**, and the cells X1 and X2 of the plan do not exist.

Findings for the closing record, not knobs: the gap set loses from the second discards on (gap 2 by discards 0, 1-2, 3-5, 6-8, 9+: +2.42 (not
significant), -10.04, -17.72, -12.46, -5.07; gap 3+: -25.77 (not significant), -31.75, -26.34, -12.41, -0.96), so the loss is about the gap and not
about a late turn-on alone; and in discards x honours a plan first active at discard 0 is ahead in every honours bin (+12.14 .. +73.35), about even at
discards 1-2 and behind from 3-5 on (-6.18 .. -18.41), whatever the honours.

**The probe and its rule** (written **before any number of the cells** was seen; the numbers go after it, under their own headings, and the rule
is not changed after them).

**The question.** Does a seat that decides once, at the first decision where the plan would turn on, gain **+1 point a hand over all hands**
against level 7 by refusing the plan when it is two shanten behind the whole hand, or when it turns on at discard 3 or later, or by both; and
does the pair with the leave probe add to that?

**Why a "no" is exactly the comparator's hand.** Up to the first decision at which `ActiveHandPlan` is not the speed plan, the plan player and its
comparator play the same hand and draw the same rng stream (the header of `--plan-failures` counts the hands that do not and expects 0). A
refusal then plays the rest of the hand as the same profile with `handPlan = kHandPlanSpeed`, which is the comparator of stage 1, so a refused
hand is the comparator's hand to the last tile and a kept hand is level 7's. The turn-on rows of stage 1 are therefore **a measured value on those
seeds, not an upper estimate**: the set a knob refuses is chosen by the **prefix** of the hand (the state at the first active decision), not by
how the hand ended, and the cell's points a hand over all hands is minus the plan run minus the comparator over that set, over all hands. The
ceiling of D1 (1.33 on the seeds of `--first=4000`; the table above) and that of D2 (1.13) are what the exploration will reproduce on the same
walls; what stage 1 does not measure is **the sum** of the two sets (they overlap) and, above all, **the choice of the thresholds, which was made
on the exploration range** (G = 2 and N = 3 were read off its tables): only the fresh ranges settle whether the gain is one of the thresholds or
of the range.

**The knobs** (`LevelProfile`, `ComputerLevel.h`; off by default and **in no level**: levels 6, 7 and Normal play byte for byte as before; a knob
that is off draws nothing and costs one comparison): `planDecideGap` = G (0 = off, 1..`kPlanDecideGapMax` = 8): refuse when `PlanLagOfView(view)`,
the plan's shanten (`PlanShantenOfView`) minus that of the whole hand, is **G or more** at the deciding view; `planDecideFrom` = N (0 = off,
1..`kPlanFromDiscardMax`): refuse when the deciding view has **N or more** own discards; both set: either one refuses (not measured before, and
not the sum). **The first active decision** is the first call to the seat, own turn (3n + 2 tiles) or claim window (3n + 1) alike, at which
`ActiveHandPlan(view, profile)` is not the speed plan, with the leave knobs included, so under L a far plan that the leave hides is decided at
the next view where it is on. The answer is kept until `ComputerPlayer::StartHand()`. A player made mid-hand (a resume, an online room's
computer, made for every call) has no history: it decides at the first view it is asked with at which the plan is active and carries nothing from
one call to the next; no level plays the knobs, so nothing online changes. **This contract for a player made mid-hand changed with level
8**, which plays the knobs ("Level 8: level 7 that decides once"). The knobs are unused with `planMemory` (judged and not holding). The two
decide knobs and the two leave knobs read the **one-suit** plan's shanten: they are meant for `handPlan = kHandPlanOneSuit`. A focus profile with a
decide knob is refused by `--plan-failures` (a refused hand would be counted as a plan hand with no difference). No exception knob exists: none
of the cuts of the table above qualified, so there are no cells X1 and X2.

**The cells** (the paired comparator of each is level 7 on the same walls, the others are three Normal seats; `--first=4000`, `--seeds=60000`):

| Cell | Spec | Reference |
|------|------|-----------|
| D1, the gap alone | `7:planDecideGap=2` | ceiling 1.33 (the gap set of the table above) |
| D2, the late turn-on alone | `7:planDecideFrom=3` | ceiling 1.13 (N = 1 has the same ceiling, the hands first active at discards 1..2 net +0.05; N = 4 is 0.85) |
| D3, both together | `7:planDecideGap=2,planDecideFrom=3` | the sets overlap: below 1.33 + 1.13 |
| L, the two probes together | `7:planDecideGap=2,planDecideFrom=3,planLeaveFrom=8,planLeaveAbove=1` | D3 plus the leave probe's best cell, (8, 1), +0.06 +- 0.17 alone on the same range |

The leave probe alone is **not replayed**: its exploration row (level 7 against the cell on the same walls of `--first=4000`) is quoted from "The leave
probe (stage 2)".

**The commands** (Release, `A=build/macos-release/bin/BagiMahjongArena`, `--jobs=0`, each in the background; `C` is the spec of the cell the rule picks):

```bash
G='7,7:planDecideGap=2,7:planDecideFrom=3,7:planDecideGap=2,planDecideFrom=3,7:planDecideGap=2,planDecideFrom=3,planLeaveFrom=8,planLeaveAbove=1'
$A --focus=$G --others=normal --first=4000 --seeds=60000 --jobs=0                          # exploration: five players on 240 000 hands each
$A --focus=7,$C --others=normal --first=11000000 --seeds=250000 --jobs=0                   # judged, range 1
$A --focus=7,$C --others=normal --first=12000000 --seeds=250000 --jobs=0                   # judged, range 2
$A --focus=7,$C --others=random --first=11000000 --seeds=50000 --jobs=0                    # reported, not a gate
# determinism before the long runs: --seeds=200 at --jobs=1 and --jobs=0, cmp is empty
```

Every cell changes only its plan hands, so the report's `points/hand` of a cell against level 7 is the points a hand over **all hands** and
`wins %` is the price. Sizes: the exploration about 10 to 15 minutes, a judged range 15 to 25 minutes (25 to 35 with a third player), the random
seats 2 to 4.

**The ranges.** Exploration: `--first=4000`, reusable for exploration, never for judging. Judged: `--first=11000000` and `--first=12000000`, 250 000
seeds each, played once as they stand (a range is never replayed with another cell; the slice before spent none of them). **Spent** by the older
records: 3 000 000 .. 4 249 999, 5 000 000 .. 5 249 999, 6 000 000 .. 6 249 999, 7 000 000 .., 8 000 000 .., 9 000 000 .. 10 249 999, 20 000 000 ..,
21 000 000 .., 1 000 000 .. 2 249 999 and the ranges of the tuning ledger; after this part also 11 000 000 .. 11 249 999 and 12 000 000 .. 12 249 999,
**if** the judgment is run.

**The rule of the verdict** (fixed now, the judgment of the leave probe):

1. *Exploration* decides nothing but to stop. The cell for judgment is the one of D1, D2, D3, L with the **largest paired `points/hand`** against
   level 7. **If the upper end of its interval is below +1.00, the exploration excludes the threshold: no judged range is spent, and the verdict of
   the entry is "no level 8 on the plan"** (both probes are then measured, alone and together), with `mahjong-hand-plan-search` as the next step.
2. *Judgment*, only otherwise: the best cell against level 7 and three Normal seats, 250 000 seeds on each of the two ranges. It **holds** when on
   **each** range the paired `points/hand` is at least **+1.00** and its interval excludes 0. The wins %, the win score and, against three random
   seats (`--first=11000000 --seeds=50000`), the points are reported, not gates (the criterion is points a hand, owner 2026-12-01).
3. **"The better of the three."** If the judged cell is a combination (D3 or L) and holds, the best single-source cell of the exploration (D1 or D2
   when the best is D3; D3 when the best is L) is **also judged on the same two ranges** (they were not used to choose either), and the entry text
   names the cell with the larger mean of the two ranges. A single cell that holds is the candidate as it is.
4. *If a cell holds*, this record keeps the text of an entry for a level 8 on it (title, where, the cell, the judged numbers, acceptance: a level 8
   profile on `kLevel7Profile` with the knobs, the golden of the level, `mahjong-bot-weights-deep-run` on top); the conductor files it. *If none
   holds*: no level 8 on the plan; the next step is `mahjong-hand-plan-search`; the order of the entry stands: this entry, the change of the plan
   if there is one, then `mahjong-bot-weights-deep-run`.

**What is recorded either way:** each cell's row of the exploration (paired `points/hand` and `wins %` against level 7, with the intervals), each
cell's mean over its stage 1 ceiling (what part of the ceiling the probe kept), the quoted row of the leave probe, level 7's own points and wins %,
the determinism line and the time; then the cell chosen by the rule and what the rule says (stop, or judge); in the judged case the table of both
ranges and the random-seat row, the verdict by item 2 and the ranges spent.

**The exploration** (`--first=4000 --seeds=60000`, five players on 240 000 hands each, the other three seats Normal; Release, `--jobs=0`; the
output is kept outside the repository). Determinism before the run: the same four cells and level 7 on 200 seeds at `--jobs=1` and `--jobs=0`,
`cmp` empty. Time: 1 000 seeds took 11 s, the 60 000 seeds 11 min 15 s (about 5 800 CPU-seconds); the estimate of the plan was 10 to 15 minutes.
Paired against level 7 on the same walls (points a hand over all hands; wins %, the price; the stage 1 ceiling of the cell and the part the probe
kept):

| Cell | points/hand vs 7 | wins % vs 7 | ceiling (stage 1) | mean over ceiling |
|------|------------------|-------------|-------------------|-------------------|
| D1, `planDecideGap=2` | +1.33 +- 0.32 (significant) | +2.26 +- 0.07 | 1.33 | 100 % |
| D2, `planDecideFrom=3` | +1.13 +- 0.22 (significant) | +1.11 +- 0.05 | 1.13 | 100 % |
| **D3**, both | **+1.35 +- 0.35 (significant)** | +2.55 +- 0.07 | below 2.46 (1.33 + 1.13) | 55 % of the sum |
| L, D3 and the leave cell (8, 1) | +1.27 +- 0.36 (significant) | +2.59 +- 0.07 | D3 plus the leave row, +0.06 +- 0.17 alone | |
| the leave probe (8, 1) alone, quoted | +0.06 +- 0.17 | +0.29 +- 0.03 | 1.36 | +4 % |

Level 7 itself plays 9.12 +- 0.65 points a hand and wins 19.68 % of its hands against three Normal seats on these walls; the cells 10.45, 10.25,
10.48 and 10.40, wins 21.94, 20.79, 22.22 and 22.27 %. The report gives no share of the hands a cell touches; the set of D1 is the gap set of part 5,
34 500 of the 240 000 hands (14.4 %).

**What the probe kept, plainly.** **All of the ceilings of the two single cells**, to the second decimal: D1 +1.33 and D2 +1.13 are the stage 1 turn-on
ceilings exactly, as the contract says (a refusal is the comparator's hand to the last tile, the set is chosen by the prefix), so these two rows are
measured values on these walls, not estimates. **The sum is not kept**: the sets overlap, D3 is +1.35, +0.02 over D1 alone (the hands D2 refuses
that D1 does not are worth about nothing together with D1's). The leave cell on top **takes +0.08 off** (L +1.27 against D3 +1.35; the
difference is inside the intervals): the two probes do not add. Unlike the leave grid, a refusal here **wins more hands and more points**: wins +1.1
to +2.6 points of wins %, the points of a hand +1.1 to +1.35, the average win score falls from 55.09 to 52.2..53.9 (the share of won hands that are one
suit with honours from 10.4 % to 7.0..9.1 %), the hands given to another seat's win fall by 0.6 to 1.2 points of the hands and the standing score over
the lost hands by 0.3 to 1.2.

**The cell chosen by the rule:** D3 (both together), the largest paired `points/hand` (+1.35; D1 +1.33 is inside its interval), and the upper end of
its interval is **+1.70**, above +1.00 (its lower end, +1.00, is at the threshold). **The rule (item 1) does not stop: the exploration does not
exclude the threshold, so D3 goes to the judged ranges** (the thresholds G = 2 and N = 3 were read off this range, so the gain may be partly the
range: only the fresh ranges settle it). D3 is a combination, so by item 3 D1, the best single-source cell, is judged too **if D3 holds**. Not run:
`macos-profile`, `MahjongTableAllocTest`, `/perf`.

**The judged ranges** (Release, `--jobs=0`, each range played once as it stands; the exploration chose D3, the rule's item 2). D3 against level 7 and
three Normal seats, 250 000 seeds (1 000 000 hands per player) on each range; the paired difference is on the same walls:

| Range | level 7: points/hand, wins % | D3: points/hand, wins %, avg win score | D3 - level 7: points/hand | D3 - level 7: wins % | time |
|-------|------------------------------|----------------------------------------|---------------------------|----------------------|------|
| 11 000 000 .. 11 249 999 | 9.22 +- 0.32, 19.68 | 10.57 +- 0.30, 22.21, 52.41 | **+1.36 +- 0.17** (significant) | +2.53 +- 0.04 | 17 min 27 s |
| 12 000 000 .. 12 249 999 | 9.26 +- 0.32, 19.70 | 10.67 +- 0.30, 22.23, 52.37 | **+1.41 +- 0.17** (significant) | +2.53 +- 0.04 | 15 min 18 s |

Level 7's average win score is 55.21 and 55.14. **D3 holds** by item 2: on each range the paired `points/hand` is at least +1.00 (+1.36, +1.41) and
its interval excludes 0 (the lower ends are +1.19 and +1.24); and it is not the range of the exploration (+1.35 +- 0.35 there). The price, wins %,
is **negative**: D3 wins +2.5 points of wins % more hands, gives 1.0 point less of the hands to another seat's win, and its win score is lower
(52.4 against 55.2): the seat refuses the plan in the hands that were going to lose points, and wins more and smaller.

**Against three random seats** (`--first=11000000 --seeds=50000`, 200 000 hands per player, 2 min 47 s; **reported, not a gate**): level 7
**214.60 +- 1.47** points a hand, wins 71.82 %; D3 **201.44 +- 1.27**, wins 77.61 %; D3 - level 7 **-13.16 +- 0.83** points (significant) and
+5.79 +- 0.12 points of wins %. Against seats that make no hands the plan's big hands are what pays, and the refusal gives them up (the win score
58.56 against 67.21); the criterion is the points a hand against the Normal seats (owner, 2026-12-01), so this is a finding for the entry of the
level, not a reason of this record.

**The better of the three** (item 3: D3 is a combination and holds, so the best single-source cell of the exploration, D1, is judged on the same
two ranges; D2 alone, +1.13 on the exploration, is below it):

| Range | D1: points/hand, wins % | D1 - level 7: points/hand | D1 - level 7: wins % | time |
|-------|-------------------------|---------------------------|----------------------|------|
| 11 000 000 .. 11 249 999 | 10.47 +- 0.30, 21.92 | +1.26 +- 0.16 (significant) | +2.24 +- 0.03 | 14 min 59 s |
| 12 000 000 .. 12 249 999 | 10.61 +- 0.30, 21.95 | +1.34 +- 0.16 (significant) | +2.25 +- 0.03 | 13 min 15 s |

D1 holds as well (its mean of the two ranges is **+1.30**); D3's is **+1.385** (D3 - D1 +0.085 on the mean, +0.10 and +0.07 on the ranges, the
two cells share the gap set and the difference is inside the intervals). **The cell with the larger mean is D3, `7:planDecideGap=2,planDecideFrom=3`;
D1 does as well within the noise, with one knob.** The entry below names D3 and keeps D1 as the fallback if the second knob is not worth its
words.

**The verdict of the decide-once probe: it holds.** Decide once, at the first decision where the plan would turn on, **gains +1.36 and +1.41 points
a hand over all hands against level 7 and three Normal seats on two fresh ranges**, above the +1.00 threshold of the entry, with the interval above
0 on each; level 7 itself plays 9.2 points a hand on those walls, so it is +15 %. The gain is the refusal of the hands the plan was behind in (two
shanten behind the whole hand at the turn-on, or turning on from the third discard) and it is **exactly the comparator's hand** in them, so it was
measured on the exploration to the second decimal (D1 +1.33, D2 +1.13) and the fresh ranges confirm it.

**Ranges spent by this part:** 11 000 000 .. 11 249 999 and 12 000 000 .. 12 249 999 (D3 and D1 on both; D3 also on 11 000 000 .. 11 049 999
against random seats). `--first=4000` stays an exploration range. Not run: `macos-profile`, `MahjongTableAllocTest`, `/perf`.

**The entry for a level 8** (text for the conductor to file; a developer writes nothing to the store):

> **Title:** Mahjong: level 8 = level 7 with decide once (`planDecideGap = 2`, `planDecideFrom = 3`).
> **Where:** `src/Mahjong/Game/ComputerLevel.h` (the profile and the table of levels), `tests/ComputerLevelTest.cpp` and the golden of the levels,
> `src/Mahjong/Game/CLAUDE.md`, `docs/bot-search.md`, the help text and strings that name the levels.
> **Why:** `docs/bot-search.md`, "Decide once (stage 3)": the cell D3 `7:planDecideGap=2,planDecideFrom=3` is **+1.36 +- 0.17 and +1.41 +- 0.17
> points a hand over all hands against level 7** (three Normal seats, 250 000 seeds on each of 11 000 000 and 12 000 000, paired), wins +2.5 points of
> wins % and win score 52.4 against 55.2; against three random seats -13.16 +- 0.83 points (reported, not a gate). D1 `7:planDecideGap=2` alone is
> +1.26 and +1.34 (the fallback with one knob).
> **Acceptance:** a level 8 profile built on `kLevel7Profile` with the two knobs; the golden of the level and `ComputerLevelTest` (the
> knobs are 0 in every other level); **what a player made for one call (a resume, an online room's computer) does with the knobs is decided**: such
> a player decides at the view it is asked with, so with `planDecideFrom` a late view is refused (documented in `ComputerLevel.h`; settle whether the
> level wants it, or a memory of the answer for the room); the scale 1..10 and the places that name the levels (setup screen, hints, saves) read the
> new level; the arena measures level 8 against level 7 on a fresh range (not `--first=4000`, not the two judged here); then
> `mahjong-bot-weights-deep-run` on top of it, as the order of the entry says.

#### Where the plan hands end: the verdict

The statement of `mahjong-bot-plan-failures` after both probes, alone and together, are measured. The threshold of the entry is **+1 point a hand over
all hands against level 7**; every number below is paired with level 7 on the same walls.

| Probe | Cell | Exploration (`--first=4000`, 60 000 seeds) | Judged (11 000 000, 12 000 000, 250 000 seeds each) | Verdict |
|-------|------|--------------------------------------------|-----------------------------------------------------|---------|
| leave a far plan | (8, 1), the best of four | +0.06 +- 0.17 | not played: the rule stopped it | no level 8 on it |
| decide once, the gap | D1 `planDecideGap=2` | +1.33 +- 0.32 | +1.26 +- 0.16, +1.34 +- 0.16 | holds |
| decide once, the late turn-on | D2 `planDecideFrom=3` | +1.13 +- 0.22 | not played: a single cell below D1 | |
| decide once, both | **D3** `planDecideGap=2,planDecideFrom=3` | **+1.35 +- 0.35** | **+1.36 +- 0.17, +1.41 +- 0.17** | **holds, the better of the three** |
| the two probes together | L, D3 and (8, 1) | +1.27 +- 0.36 | not played: below D3 | the leave cell takes +0.08 off |

**The verdict of the entry: a level 8 on the plan is worth building, and its candidate is D3**, level 7 with `planDecideGap = 2` and
`planDecideFrom = 3`: the seat decides once, at the first decision where the plan would turn on, whether this hand plays the plan, and says no when
the plan is two shanten behind the whole hand or turns on from the third discard. It gains **+1.36 and +1.41 points a hand** over all hands against
level 7 and three Normal seats on two fresh ranges (+15 % of level 7's 9.2), with the interval above 0 on each; the price is not a price: it wins
2.5 points of wins % more hands, at a lower win score (52.4 against 55.2). Against three random seats it loses 13.16 +- 0.83 points a hand
(reported, not a gate). The text of the entry for the level is in "Decide once (stage 3)", at the end of the judged ranges. The leave probe does
not hold alone (+0.06 +- 0.17) and adds nothing to decide once (L +1.27 against D3 +1.35), so **no level 8 on leaving a far plan**.

**What the numbers say about the plan.** The plan's hands are lost by the hands whose plan is behind the whole hand at the turn-on (the gap set loses
9.23 +- 2.23 a plan hand, from the second discard on, whatever the honours) and by the late ones; a refusal in those hands is exactly the
comparator's hand, so the gain is what stage 1 measured and the fresh ranges confirmed. What leaving a plan **after** it was on does not give
(the leave probe) is what the refusal **before** it gives, because the comparator of a refusal is a hand that never had the plan.

**The order of the entry stands:** this entry, the level 8 on D3 (the entry above, which must settle what a player made for one call plays), then
`mahjong-bot-weights-deep-run` on top of the result. `mahjong-hand-plan-search` is not the next step: it was the step for the case that no probe
reached +1.

**Ranges spent in the whole entry:** `--first=4000` (exploration of every stage, reusable for exploration only); 11 000 000 .. 11 249 999 and
12 000 000 .. 12 249 999 (D3 and D1; D3 also on 11 000 000 .. 11 049 999 against random seats). Stage 1 and the leave probe spent none.

**Not tried, and why.** A stricter hand after discard N (the leave probe kept none of its ceilings; the stage 2 record), the danger read inside the
plan and the claims (stage 1: the bounds 0.25 and 0.61 points a hand over all hands, below +1), the weights inside the plan (+0.4..+0.5 in
`docs/bot-weights.md`), an exception for hands with six honours or more in the gap set (+36 a hand but 1.43 % of the plan hands, 0.2 points a hand at
most; the criterion of this slice gave no knob), an exception on the late set (the discards x honours table of stage 3 says a plan first active at discard 3 or
later is behind whatever the honours; a finding, not a knob), N = 1 and N = 4 and G = 3 as other thresholds (chosen on the exploration range; D3 is the
cell the fresh ranges judged, a neighbour was not).

### Level 8: level 7 that decides once (`mahjong-bot-level-8`)

**Since 2026-12-05** `kLevel8Profile` also has `classicNet` on: under the classic rules the trained network plays level 8
(`docs/bot-net.md`, "Level 8 in the game"), and what this section describes is level 8 under every other rules. Everything measured
and typed here as `8` is the player `8:classicNet=0`.

**The profile.** `kLevel8Profile` is `kLevel7Profile`, its gate `planWorthMin` included, with `planDecideGap = 2` and `planDecideFrom = 3`,
the cell D3 of "Decide once (stage 3)", and with `planDecideUnlessLifted` ("Where it does not decide", below). Level 8 plays it;
levels 1..7 did not move. An arena player is new for every hand and is first asked before its first discard,
so under rules where level 8 decides, what the arena judged as `7:planDecideGap=2,planDecideFrom=3` is the shipped level 8.

**Where it does not decide** (`mahjong-level-8-hong-kong`). Under `hong-kong` level 8 was below level 7 (the runs below). Both of its
refusals lose there, `planDecideGap = 2` alone -1.32 +- 0.06 and `planDecideFrom = 3` alone -0.77 +- 0.05 points a hand against level 7
(seeds 4000 .. 63999), because the hands they refuse do better with the plan than without it. So the seat asks the rules whether the
one-suit line is what lifts the typical hand to the minimum (`OneSuitPayoffs::LineLiftsToWin`), and where it is, reads neither knob and
plays level 7. On two fresh ranges, 71 000 000 .. 71 019 999 and 72 000 000 .. 72 019 999, level 8 against level 7 under `hong-kong` is
exactly `+0.00 +- 0.00` in points and wins, where the level 8 of before (`8:classicNet=0,planDecideUnlessLifted=0`) is -1.51 +- 0.11 and -1.74 +- 0.12;
under the other shipped presets nothing moved. The commands, the tables and the rule fixed before them: `docs/rule-effects.md`, "Level 8
below level 7 under `hong-kong`".

**A player made mid-hand** (a resumed match, `set_state` with a log, a seat of a room that turns computer). The first view it is asked with in the
hand shows a discard or a meld of its own, which only its own earlier decisions can have made. `PlanDecision` then reads `Late` and refuses nothing
until `StartHand()`: the seat plays level 7 for the rest of the hand. A player asked before its first discard and meld decides as one asked from the
start. A room keeps one player per computer seat for the match and tells it of each hand, so its level 8 keeps the answer as a local table's
does. **Why:** by the rule as it stood, deciding at the first view at which the plan is active, such a player would drop with `planDecideFrom`
every plan met from the third discard on, one it had begun included, which no run measured. Level 7 is a judged level, the effect lasts one
hand, and the plan is worth several times what the refusals add ("The chooser by the hand", "Decide once (stage 3)"), so keeping a begun plan is
the smaller error.

**The confirmation** (written **before any number of it** was seen; the numbers go after it, and the rule is not changed after them). Release,
`A=build/macos-release/bin/BagiMahjongArena`, the outputs in files outside the repository, one run at a time:

```bash
# 1. determinism: the two outputs are equal under cmp
$A --focus=7,8 --others=normal --first=4000 --seeds=200 --jobs=1
$A --focus=7,8 --others=normal --first=4000 --seeds=200 --jobs=0
# 2. level 8 is the judged cell: the paired row of "8" against the spec is exactly 0 in points and wins
$A --focus=7:planDecideGap=2,planDecideFrom=3,8 --others=normal --first=4000 --seeds=1000 --jobs=0
# 3. the confirmation, a fresh range, played once
$A --focus=7,8 --others=normal --first=50000000 --seeds=250000 --jobs=0
# 4. against random seats, reported
$A --focus=7,8 --others=random --first=50000000 --seeds=50000 --jobs=0
# 5. every shipped preset, two fresh ranges, each played once
M="--matrix=classic,no-one-suit,no-east-factor,no-calling,classic-flowers,hong-kong --focus=7,8 --others=normal"
$A $M --first=51000000 --seeds=20000 --jobs=0
$A $M --first=52000000 --seeds=20000 --jobs=0
# 6. speed in Release, one thread
$A --focus=7,8 --others=normal --first=4000 --seeds=300 --jobs=1 --time
```

The ranges of this entry are `50 000 000 .. 50 249 999`, `51 000 000 .. 51 019 999` and `52 000 000 .. 52 019 999`; `--first=4000` is an
exploration range, used only for what decides nothing about strength.

**The rule:**

1. Runs 1 and 2: equal files, and exactly `+0.00 +- 0.00`. Otherwise a defect, found before any further run.
2. Run 3: level 8 is **confirmed** when the paired points a hand against level 7 are above 0 with an interval that excludes 0. The size is
   reported beside the judged +1.36 and +1.41. Not confirmed: the level is the owner's question; nothing is retuned and no range is replayed.
3. Run 5, per preset: level 8 is *above* / *below* level 7 when the paired difference is significant with that sign on **both** ranges, else *not
   resolved*. The matrix baseline is level 7, whose own points against three Normal seats are its difference to Normal (Normal reads 0 by
   construction), so the record gives level 8 against both. Under `no-one-suit` every cell has to be exactly `+0.00 +- 0.00` (the gate leaves no
   plan, so the knobs are not read); otherwise a defect.
4. A preset where level 8 is below level 7 changes nothing in this entry: the record says it, with the text of a follow-up entry.
5. Wins %, the random seats and the speed are reported, not gates (the criterion is points a hand, owner 2026-12-01).

**The numbers** (2026-12-02, the Release arena of the commit `54b42cf`, Apple M4 Pro, 14 logical cores shared with the builds and tests of
other sessions; the runs of the list above in its order, each once but run 6, see there).

*Runs 1 and 2 hold.* The outputs of `--jobs=1` and `--jobs=0` are equal under `cmp`; level 8 against `7:planDecideGap=2,planDecideFrom=3` is
`+0.00 +- 0.00` in points a hand and in wins %, and the two rows are the same numbers.

*Run 3*, 1 000 000 hands a player, three Normal seats, seeds 50 000 000 .. 50 249 999 (19 minutes):

| Player | wins % | points a hand | drawn % | declared % | mean win score | gave win % | standing score |
|--------|--------|---------------|---------|------------|----------------|------------|----------------|
| level 7 | 19.65 +- 0.07 | +8.85 +- 0.32 | 0.31 | 44.52 | 55.01 | 19.84 +- 0.07 | 14.38 +- 0.05 |
| level 8 | 22.17 +- 0.07 | +10.18 +- 0.29 | 0.25 | 50.11 | 52.18 | 18.82 +- 0.07 | 13.22 +- 0.04 |

| Level 8 against level 7, paired | points a hand | wins % | gave win % | standing score |
|---------------------------------|---------------|--------|------------|----------------|
| | **+1.33 +- 0.17**, significant | +2.52 +- 0.04, significant | -1.01 +- 0.04, significant | -1.16 +- 0.02, significant |

**Level 8 is confirmed** (rule 2): +1.33 +- 0.17 points a hand above level 7, beside the judged +1.36 and +1.41 of the same cell, about 15 %
of level 7's own 8.85. As the judged cell did, it wins more hands at a lower mean win score; it also gives fewer wins away.

*Run 4*, against three random seats, the first 50 000 seeds of run 3 (200 000 hands a player; reported): level 7 +215.02 +- 1.48 points a hand
and 71.60 % wins, level 8 +200.90 +- 1.28 and 77.48 %; paired, level 8 is **-14.12 +- 0.86** points a hand and +5.88 +- 0.12 wins % (the judged
cell read -13.16 +- 0.83): more wins, and points of the opposite sign to those against Normal seats.

*Run 5*, the presets, is the record of `docs/rule-effects.md`, "Level 8 under each preset": above level 7 under `classic`, `no-east-factor`
and `no-calling`, exactly 0 under `no-one-suit`, not resolved under `classic-flowers`, **below level 7 under `hong-kong`** (-1.60 and -1.70
points a hand), which changed nothing in that entry (rule 4); "Where it does not decide", above, is what followed.

*Run 6*, the speed, Release, one thread, 300 seeds from 4000. Played in its place with the machine's load average near 200 on its 14 cores
(other sessions), and once more a few minutes later with the one-minute average near 25; the same command on an exploration range, which
decides nothing:

| Player | decisions | mean, us a decision | slowest, us | mean, load near 200 | slowest, load near 200 |
|--------|-----------|---------------------|-------------|---------------------|------------------------|
| level 7 | 13588 | 292 | 80 794 | 839 | 198 718 |
| level 8 | 13569 | 318 | 3 256 | 869 | 128 563 |

Level 8's mean is about 9 % above level 7's in the quieter run (likely because a refused hand takes the weighted steps that an active plan replaces), and
level 7's is near the 270 us this page reads for it elsewhere. The slowest decision is one wall-clock reading on a machine with more runnable
threads than cores, level 7's included: it bounds nothing. The browser build was not measured.

**Ranges spent by this entry:** `50 000 000 .. 50 249 999` (run 3; run 4 its first 50 000 seeds against random seats),
`51 000 000 .. 51 019 999` and `52 000 000 .. 52 019 999` (run 5).

## The plan search by rollouts (`mahjong-hand-plan-search`)

The entry asks whether a player that chooses its whole-hand plan by rollouts that add up over a hand beats the fixed chooser by the
hand (level 6). The code is `ComputerPlanSearch.{h,cpp}`; the knobs are `planSearchWorlds`, `planSearchDealWorlds`,
`planSearchFade`, `planSearchKeepChanged`, `planSearchPungs` and `searchMargin` of `LevelProfile`, set by the arena
(`docs/bot-arena.md`); **no level turns the plan search on**.

**Verdict:** judged on two fresh ranges the search is stronger in points a hand than level 6, and over level 7 than level 8, at far
more time a decision ("The verdict", "Speed"). The recommendation is that no level takes it ("For the owner: the level mapping").

### The plan search in a page

**The plans.** Speed (the player with no plan) and one suit; pungs is a third only with `planSearchPungs`. The concealed plan is not in
the set: alone against Normal it gained on no class of the large study. **Each plan alone is on record and is not measured again:**
"Whole-hand plans: the study", "The large run: the verdict", 250 000 seeds on each of two ranges (on the dealt hand, all hands: one suit
-9.74 and -9.98, pungs -21.05 and -20.93, concealed -43.86 and -44.10 points a hand against Normal, and gains on classes of hands). A
plan besides speed is in the set while the seat's melds still leave it reachable.

**When it thinks.** At a turn with no win listed and a claim window with more than one action and no mahjong, of a seat that has not
declared, while a plan besides speed is reachable. Every other decision plays the plan chosen last while it is reachable, else speed
(also before the first choice). A plan is played by the player's own profile with `handPlan` set and the other plan knobs and both
searches off, so over level 7 the speed plan is the weighted player. `planWorthMin` is asked first: where the rules do not pay for a
plan, nothing is searched and the rng gives nothing to a search.

**The rollouts.** A thinking decision draws one number from the player's rng. A world is sampled from the view (`SampleWorld`, with the
approximations of "The design") and every plan plays a copy of it to the end with the same seeds: the seat by Normal with the plan, the
other three by Normal (also for a player over level 7). The value is the seat's points; what is kept is each plan's paired difference
to speed in the same world.

**What happens to old rollouts.** They add up: a batch per thinking decision, each with a weight. While the table is the same (the open
melds, concealed kongs and declarations of every seat, and the suit the one-suit plan aims at) the earlier batches lose
`planSearchFade` percent of their weight at a new decision; when it changed they keep `planSearchKeepChanged` percent (0: dropped),
since they measured another table. The tiles that go by between two decisions are read only by the new worlds.

**The choice.** Per plan the weighted mean difference to speed and its standard error over the effective number of rollouts. The plan of
the highest mean is taken when that mean is above 0 and above `searchMargin` tenths of its error, else speed. Always against speed:
the last choice has no say. A decision runs `planSearchWorlds` worlds, the first of a hand `planSearchDealWorlds` (0: the same).

**State.** The evidence belongs to the seat's `ComputerPlayer`, is forgotten at each hand and changes only when a decision's action was
applied (`Absorb`); the same view asked again with the rng made again gives the same answer.

### The exploration: decides nothing

The Release arena of the commit `f20a430`, `A=build/macos-release/bin/BagiMahjongArena`, three Normal seats, only `--first=4000`,
`--jobs=0`, Apple M4 Pro (14 logical cores) shared with other sessions (load averages from about 25 to 180). The reports are working
files of the entry, not committed.

```bash
# determinism: the two outputs are equal under cmp (and were)
S=6,normal:planSearchWorlds=4,searchMargin=10
$A --focus=$S --others=normal --first=4000 --seeds=100 --jobs=1
$A --focus=$S --others=normal --first=4000 --seeds=100 --jobs=0
# cost of a budget, one thread
$A --focus=6,normal:planSearchWorlds=4,searchMargin=10,normal:planSearchWorlds=16,searchMargin=10,normal:planSearchWorlds=16,searchMargin=10,planSearchDealWorlds=64,normal:planSearchWorlds=64,searchMargin=10 --others=normal --first=4000 --seeds=100 --jobs=1 --time
# E1: worlds x margin
$A --focus=6,normal:planSearchWorlds=4,searchMargin=0,normal:planSearchWorlds=4,searchMargin=10,normal:planSearchWorlds=4,searchMargin=20,normal:planSearchWorlds=16,searchMargin=0,normal:planSearchWorlds=16,searchMargin=10,normal:planSearchWorlds=16,searchMargin=20 --others=normal --first=4000 --seeds=2000 --jobs=0
# E2: from B, the best cell of E1, one change at a time
B=normal:planSearchWorlds=16,searchMargin=0
$A --focus=6,$B,$B,planSearchKeepChanged=50,$B,planSearchKeepChanged=100,$B,planSearchFade=20,$B,planSearchDealWorlds=64,$B,planSearchPungs=1 --others=normal --first=4000 --seeds=2000 --jobs=0
# E3: the changes that raised the points together, and with both budgets four times
C=normal:planSearchWorlds=16,searchMargin=0,planSearchKeepChanged=50,planSearchDealWorlds=64
P=normal:planSearchWorlds=64,searchMargin=0,planSearchKeepChanged=50,planSearchDealWorlds=256
$A --focus=6,$C,$P --others=normal --first=4000 --seeds=10000 --jobs=0
# E4: the knobs of the E3 winner over level 7, against level 8
Q=7:planSearchWorlds=64,searchMargin=0,planSearchKeepChanged=50,planSearchDealWorlds=256
$A --focus=8,$Q --others=normal --first=4000 --seeds=10000 --jobs=0
```

**Cost** (100 seeds from 4000, the mean over every decision of the seat, thinking or not; a loaded machine, so indicative):

| Player | us a decision | slowest, us |
|--------|---------------|-------------|
| level 6 | 28 | 80 848 (one reading under load) |
| 4 worlds, margin 10 | 2 509 | 32 966 |
| 16 worlds, margin 10 | 10 049 | 47 273 |
| 16 worlds, margin 10, deal 64 | 13 922 | 123 988 |
| 64 worlds, margin 10 | 39 817 | 119 621 |

**E1** (2000 seeds, 8000 hands a player; level 6 reads +2.87 +- 3.12 points a hand over Normal here):

| Worlds | Margin | Points over Normal | Points against level 6, paired | Wins % against level 6 |
|--------|--------|--------------------|--------------------------------|------------------------|
| 4 | 0 | -2.82 +- 3.11 | -5.69 +- 3.82 | +0.09 +- 0.84 |
| 4 | 10 | +0.15 +- 2.68 | -2.72 +- 3.75 | +3.46 +- 0.83 |
| 4 | 20 | -0.35 +- 2.16 | -3.22 +- 3.73 | +4.49 +- 0.80 |
| 16 | 0 | **+2.93 +- 3.21** | +0.06 +- 3.57 | +0.85 +- 0.79 |
| 16 | 10 | +1.50 +- 2.68 | -1.38 +- 3.73 | +3.48 +- 0.79 |
| 16 | 20 | +0.49 +- 2.24 | -2.38 +- 3.69 | +4.67 +- 0.77 |

A margin buys wins and loses points: it holds the seat in speed. **B** is 16 worlds with no margin.

**E2** (the same 2000 seeds):

| Change to B | Points over Normal | Points against level 6, paired | Wins % against level 6 |
|-------------|--------------------|--------------------------------|------------------------|
| none | +2.93 +- 3.21 | +0.06 +- 3.57 | +0.85 +- 0.79 |
| `planSearchKeepChanged=50` | +5.16 +- 3.25 | +2.29 +- 3.49 | +1.19 +- 0.77 |
| `planSearchKeepChanged=100` | +4.93 +- 3.31 | +2.06 +- 3.46 | +0.82 +- 0.75 |
| `planSearchFade=20` | +2.54 +- 3.24 | -0.33 +- 3.59 | +0.88 +- 0.79 |
| `planSearchDealWorlds=64` | +3.32 +- 3.29 | +0.45 +- 3.49 | +0.82 +- 0.77 |
| `planSearchPungs=1` | +1.08 +- 3.17 | -1.79 +- 3.74 | +0.24 +- 0.80 |

None of these differences between cells is resolved at 2000 seeds; the page takes the sign of the points, as fixed before the run.
**Old rollouts:** keeping half of their weight after the table changed read better than dropping them (and than keeping all of it);
fading them on an unchanged table read no better than keeping them whole. So E3 takes keep 50 with no fade. **Pungs** read lower than
the set without it, so the plan set of the candidates is speed and one suit. The larger first budget read higher and is taken too.

**E3** (10000 seeds from 4000, 40 000 hands a player; level 6 reads +5.98 +- 1.45 over Normal here):

| Cell (margin 0, keep 50) | Points over Normal | Points against level 6, paired | Wins % against level 6 |
|--------------------------|--------------------|--------------------------------|------------------------|
| C: 16 worlds, deal 64 | +7.64 +- 1.55 | +1.66 +- 1.47 | +0.76 +- 0.33 |
| P: 64 worlds, deal 256 | **+8.94 +- 1.56** | **+2.96 +- 1.39** | +0.97 +- 0.31 |

**E4** (the same 10000 seeds, the knobs of P over level 7, paired with level 8; level 8 reads +10.05 +- 1.50 over Normal here):

| Player | Points over Normal | Points against level 8, paired | Wins % against level 8 |
|--------|--------------------|--------------------------------|------------------------|
| Q: `7:` with the knobs of P | +11.12 +- 1.62 | +1.07 +- 1.36 | -1.22 +- 0.31 |

The exploration took about 2.5 hours; no seed and no cell was cut. Its points are read as the upper side of the truth: P was picked
as the best of the cells on the range it was explored on.

### The rule, written before any judged number

**The candidates** (each with margin 0, `planSearchKeepChanged=50`, no fade, no pungs):

- **P** = `normal:planSearchWorlds=64,searchMargin=0,planSearchKeepChanged=50,planSearchDealWorlds=256`, the E3 cell of the most points
  over Normal; its reference is **level 6**.
- **Q** = the same knobs over level 7; its reference is **level 8**.

A candidate goes to the judged ranges only if its exploration points against its reference are at least +1.0 a hand: P (+2.96) and Q
(+1.07, an interval that includes 0) both do.

**The ranges:** decision `--first=80000000`, confirmation `--first=90000000`. Before they were fixed, no page or test of this branch,
of the base branch or of another local branch named a seed from 80 000 000 or from 90 000 000 on (the highest range spent then ended
at 72 019 999).

**N = 19 000** seeds (76 000 hands a player) on each range. A half-width is to be at most half the exploration gain or 1.0 point,
whichever is larger; Q asks for 10000 x 1.36² = 18 500 seeds, P for fewer. Expected half-widths: P 1.01, Q 0.99 points a hand. The
judged runs are expected to take about 7 hours of wall time on this machine under the load of the exploration.

**The commands,** the arena of the commit `f20a430`, three Normal seats but the last, each played once:

```bash
P=normal:planSearchWorlds=64,searchMargin=0,planSearchKeepChanged=50,planSearchDealWorlds=256
Q=7:planSearchWorlds=64,searchMargin=0,planSearchKeepChanged=50,planSearchDealWorlds=256
$A --focus=6,$P --others=normal --first=80000000 --seeds=19000 --jobs=0           # P, decision
$A --focus=8,$Q --others=normal --first=80000000 --seeds=19000 --jobs=0           # Q, decision
$A --focus=6,$P --others=normal --first=90000000 --seeds=19000 --jobs=0           # P, confirmation
$A --focus=8,$Q --others=normal --first=90000000 --seeds=19000 --jobs=0           # Q, confirmation
$A --focus=normal,$P,$Q --others=random --first=80000000 --seeds=3800 --jobs=0    # against random seats
```

**The rule:**

1. A candidate **passes** when its paired points a hand against its reference are above 0 and significant on **both** ranges. P also
   has to be not significantly below Normal in points against three random seats.
2. Wins %, the speed and Q against random seats are reported, not gates (the criterion is points a hand, owner 2026-12-01).
3. No range is replayed and no knob changed after a number. There is no pooled reading: a candidate that misses one range does not pass.
4. A pass moves no level in this entry: which levels take a candidate is the owner's decision.

### The judged runs

**Which machine played which run** (the rule, the ranges, the cells and N are as written above). The two decision runs and P's
confirmation: the Mac of the exploration (Apple M4 Pro, 14 logical cores shared with other sessions, 85 to 108 minutes each), the arena of
the commit `f20a430`. Q's confirmation, the run against random seats, the shares per plan and the speed: the owner's Windows PC (Intel
i7-13700K), the Release preset `windows-clang-release` of the commit `4b4e2be`, whose arena sources and config are those of `f20a430`
(2026-12-03 and 04, one run after another). The share run is `ArenaPlanSearchShareTest` with the constants of the commit `79b42a3` (P,
30 000 seeds from 80 000 000). Before these the PC played the check command below on 50 seeds from 4000 and, by the owner's note, got the
Mac's digits; the Mac's raw reports are not on the PC, so its rows here are as recorded when they came in.

**The commands** of the PC's reports, from the repository root (on macOS the preset is `macos-release`):

```bash
cmake --preset windows-clang-release
cmake --build --preset windows-clang-release --target BagiMahjongArena MahjongToolsTests
B=build/windows-clang-release/bin
P=normal:planSearchWorlds=64,searchMargin=0,planSearchKeepChanged=50,planSearchDealWorlds=256
Q=7:planSearchWorlds=64,searchMargin=0,planSearchKeepChanged=50,planSearchDealWorlds=256
$B/BagiMahjongArena --focus=6,$P,8,$Q --others=normal --first=4000 --seeds=50 --jobs=0             # the check
$B/BagiMahjongArena --focus=8,$Q --others=normal --first=90000000 --seeds=19000 --jobs=0           # Q, confirmation
$B/BagiMahjongArena --focus=normal,$P,$Q --others=random --first=80000000 --seeds=3800 --jobs=0    # against random seats
$B/MahjongToolsTests --gtest_also_run_disabled_tests --gtest_filter='ArenaPlanSearchShareTest.DISABLED*'   # shares
$B/BagiMahjongArena --focus=6,$P,8,$Q --others=normal --first=4000 --seeds=300 --jobs=1 --time     # speed
```

**Replayed after the merge** (2026-12-04, the same PC, the Release preset of the merge commit `9ab2ca884`, which brings `main` and the
faster own-draws value `b88f32fb` into the branch): the check command gave the PC's earlier report byte for byte. No judged, share or
speed run was played again.

**Three Normal seats,** 19 000 seeds, 76 000 hands a player; the paired columns are the candidate against its reference:

| Run | Machine | Seeds | Reference, points over Normal / wins % | Candidate, points over Normal / wins % | Paired, points a hand | Paired, wins % |
|-----|---------|-------|----------------------------------------|----------------------------------------|-----------------------|----------------|
| P, decision | Mac | 80 000 000 .. 80 018 999 | level 6: +6.43 +- 1.04 / 20.38 | +8.82 +- 1.11 / 21.49 | +2.40 +- 0.98, significant | +1.11 +- 0.23 |
| P, confirmation | Mac | 90 000 000 .. 90 018 999 | level 6: +7.08 +- 1.06 / 20.51 | +9.14 +- 1.13 / 21.55 | +2.06 +- 1.01, significant | +1.04 +- 0.23 |
| Q, decision | Mac | 80 000 000 .. 80 018 999 | level 8: +9.48 +- 1.05 / 22.02 | +10.71 +- 1.16 / 20.91 | +1.24 +- 0.97, significant | -1.10 +- 0.22 |
| Q, confirmation | Windows PC | 90 000 000 .. 90 018 999 | level 8: +10.39 +- 1.08 / 22.15 | +11.42 +- 1.19 / 21.10 | +1.02 +- 1.00, significant | -1.05 +- 0.22 |

In Q's confirmation the seat gives away as many wins as level 8 (paired +0.20 +- 0.25 %) and the hands it loses cost it less (its
points a lost hand -51.46 against -55.38).

**Against three random seats** (Windows PC, 3800 seeds from 80 000 000, 15 200 hands a player; paired with Normal):

| Player | Wins % | Points a hand | Mean win score | Gave win % | Paired, points a hand | Paired, wins % |
|--------|--------|---------------|----------------|------------|-----------------------|----------------|
| Normal | 83.08 +- 0.60 | +158.11 +- 2.49 | 43.55 | 1.76 +- 0.21 | | |
| P | 75.41 +- 0.66 | +217.96 +- 5.35 | 64.90 | 2.23 +- 0.24 | +59.85 +- 5.19, significant | -7.67 +- 0.70 |
| Q | 74.80 +- 0.68 | +222.08 +- 5.40 | 66.65 | 2.26 +- 0.24 | +63.97 +- 5.36, significant | -8.28 +- 0.79 |

**Ranges spent by this entry:** `80 000 000 .. 80 029 999` (the decision runs the first 19 000 seeds, the random seats the first 3800,
the share run all of it) and `90 000 000 .. 90 018 999`. Each judged run was played once and no knob changed after a number; the share
run below, planned beside them, plays P over the decision range again and 11 000 seeds past it, and judges nothing.

### The verdict

**Both candidates pass the rule.**

| Candidate | Against | Decision | Confirmation | Against random seats, against Normal | By the rule |
|-----------|---------|----------|--------------|--------------------------------------|-------------|
| P | level 6 | +2.40 +- 0.98 | +2.06 +- 1.01 | +59.85 +- 5.19 (a gate: not significantly below) | **passes** |
| Q | level 8 | +1.24 +- 0.97 | +1.02 +- 1.00 | +63.97 +- 5.36 (reported) | **passes** |

So the plan search is stronger than the fixed chooser in points a hand, which the entry asked, and over level 7 it is stronger than
level 8. Q is the narrow one: on the confirmation the lower end of its interval is +0.02, and the rule has no pooled reading to lean on.
The judged gains are below the exploration's for P (+2.96) and about the exploration's for Q (+1.07). The price differs: against its
reference P gains about 1 point of wins %, Q loses about 1; against random seats both win less than Normal for far more points. Only
the classic rules were measured.

### Where the gain comes from: the shares per plan

P, 30 000 seeds from 80 000 000, every seat in turn against three Normal seats (120 000 hands; Windows PC), each hand paired with
Normal's and with level 6's on the same seat and wall. "Suits" is `HandSuitsThePlan` on the tiles as dealt; "first" is the plan of the
first thinking decision of the hand.

| Hands of P | Dealt tiles | Hands | Share | Points against Normal | Points against level 6 |
|------------|-------------|-------|-------|-----------------------|------------------------|
| all | any | 120 000 | 100 % | +9.17 +- 0.88 | +2.76 +- 0.78 |
| all | suit | 16 021 | 13.35 % | +40.53 +- 4.65 | +0.07 +- 2.81 |
| all | do not | 103 979 | 86.65 % | +4.34 +- 0.78 | +3.17 +- 0.79 |
| one suit first | any | 35 967 | 29.97 % | +28.61 +- 2.67 | +3.91 +- 1.92 |
| one suit first | suit | 13 569 | 11.31 % | +47.12 +- 5.37 | -1.25 +- 2.79 |
| one suit first | do not | 22 398 | 18.66 % | +17.40 +- 2.93 | +7.04 +- 2.58 |
| speed first | any | 84 026 | 70.02 % | +0.84 +- 0.65 | +2.26 +- 0.77 |
| speed first | suit | 2 451 | 2.04 % | +4.05 +- 6.26 | +7.39 +- 9.86 |
| speed first | do not | 81 575 | 67.98 % | +0.75 +- 0.65 | +2.11 +- 0.73 |
| never thought | any | 7 | 0.01 % | +0.00 | +0.00 |
| one suit at some decision | any | 43 441 | 36.20 % | +25.18 +- 2.31 | +3.69 +- 1.76 |
| one suit at some decision | suit | 14 361 | 11.97 % | +45.18 +- 5.16 | -0.87 +- 2.82 |
| one suit at some decision | do not | 29 080 | 24.23 % | +15.30 +- 2.47 | +5.94 +- 2.24 |
| one suit never | any | 76 559 | 63.80 % | +0.08 +- 0.59 | +2.23 +- 0.72 |
| one suit never | suit | 1 660 | 1.38 % | +0.30 +- 4.24 | +8.19 +- 11.70 |
| one suit never | do not | 74 899 | 62.42 % | +0.08 +- 0.60 | +2.10 +- 0.69 |

- **Over Normal** the points are the one-suit plan's: the hands that chose it at the first thinking, 30 % of all, carry about 8.6 of the
  9.17.
- **Over level 6** nothing is gained on the hands dealt into the fixed rule (+0.07 +- 2.81): there the search is level with it. The gain
  is on the other 87 %: about 1.3 of the 2.76 from the hands among them where the search takes one suit at once (18.66 % of all, +7.04
  each), about 1.4 from those where it starts in speed (68 %, +2.11 each).
- In the 64 % of hands that never took one suit P reads level with Normal (its speed plan is Normal, on an rng stream that the search's
  draws have moved), so its +2.23 there is most likely what level 6 loses when its rule turns the plan on in a hand where the search
  declines it.
- No group reads significantly below either reference. The plan groups are the player's own choices, made during the hand they are
  measured on: they split the total and are not the effect of choosing a plan. The range holds the 19 000 seeds of P's decision run, so
  this is no third judgment.

### Speed

Release, one thread, 300 seeds from 4000, the Windows PC; the mean is over every decision of the seat, thinking or not (wall clock,
reported, no bound):

**These times were measured before commit `b88f32fb`,** which came in with the merge after the runs: it makes the own-draws value of
level 8 3.4 times faster and also changes `HandShape.cpp`, whose win shapes the other players read too. Level 8 took 367 us a decision
here and takes about 105 us with that commit, a number of the session that made it (`mahjong-arena-speed`), not measured here. No row
was measured again: do not set a time of this table beside one of the tree after the merge.

| Player | Decisions | Mean, us a decision | Slowest, us |
|--------|-----------|---------------------|-------------|
| level 6 | 13 576 | 14 | 52 707 (most likely its first decision, which builds the tables) |
| P | 13 613 | 55 484 | 418 946 |
| level 8 | 13 569 | 367 | 3 839 |
| Q | 13 550 | 55 959 | 350 874 |

In these runs a decision of Q cost about 150 times level 8's on average, and its slowest took 0.35 s; P's took 0.42 s. **Not
measured:** the browser build, a phone, and the room server, which pays the rollouts synchronously.

### For the owner: the level mapping

**Recommendation: no level takes P or Q; the knobs stay for the arena.** No entry of `kLevelProfiles` changes.

- **The owner's statement** (2026-12-04, after these numbers; a decision about the scale, not a measured result): level 8 is the maximum,
  every other level is normalised to it, and levels 9 and 10 are to be removed from the game. The removal is not part of this entry.
  (`mahjong-levels-nine-ten-remove` removed them.)
- **Q** is the one candidate above level 8: +1.24 and +1.02 points a hand, about a tenth of what level 8 makes over Normal on the same
  walls, for 1.1 points of wins % and the time of "Speed". With level 8 the maximum there is no level above it to take.
- **P** is above level 6 (+2.40 and +2.06 points a hand, about 1 point more of wins %) at a mean of 55.5 ms against 14 us a decision.
  Over Normal it reads below level 8 on both ranges (+8.82 against +9.48, +9.14 against +10.39; the two were not paired), and it was
  not measured against level 7.
- The owner confirms this at the gate. Giving a level the search (the entry's second slice) is not started without that.

## The network in the rollouts (`mahjong-bot-net-rollouts`)

The search of this page plays its rollouts with Normal's choosers. The entry asks whether the trained network of level 8 (`docs/bot-net.md`)
in their place makes a search stronger. The code is a seam of `SearchRun` (`UseRolloutNet`, `RankByNet`: no level, no hint, no
`TableSession` sets it) and the arena player `netsearch:<base>:<rollouts>:<worlds>:<candidates>:<margin>:<path>` (`docs/bot-arena.md`, "The
search with the network's rollouts"). In this section `N` is `netsearch:net:net:2:3:30:data/level8-classic.bin` (the network proposes the
best 3 actions and plays the rollouts of 2 worlds), `E` is `netsearch:net:normal:<W_e>:3:30:data/level8-classic.bin` (the same proposal, the
rollouts played by Normal's choosers, as many worlds as cost the same time as N), and `R` is the search of this page over Normal,
`normal:searchWorlds=2,searchCandidates=3,searchMargin=30`. The network file is level 8's own, so "the network alone" is level 8 (`8`).

### The price

Written before any strength number is read; the points and wins of these runs are explored seeds (4000 ..) and are neither recorded nor
used for a decision.

The tree is `e7fd6449` (the arena of the entry), Release (`windows-clang-release`), one i7-13700K, Windows 11, the machine otherwise idle,
2026-12-06. Every run is `--focus=<rows> --others=8 --first=4000 --seeds=40 --jobs=1 --time` (the three others are level 8; one thread,
because the mean per decision of the table is one thread's and the worlds of a decision run serially). Each row was run twice and the lower
mean is kept (the two runs differ by up to 2 %). A decision is every decision the player took, searched or not; it includes its worlds.

| Player | Decisions | Mean, us a decision | Slowest, us |
|--------|-----------|---------------------|-------------|
| `8`, the network alone | 1891 | 105 (70 without the one load of the file: 35 us of the mean are its 65 ms) | 65 410 (the load) |
| `R`, the search with Normal's rollouts, 2 x 3 | 1954 | 692 | 2137 |
| `netsearch:normal:net:2:3:30:<file>` (explored only: Normal proposes, the network plays the rollouts) | 1920 | 11 542 | 41 418 |
| `netsearch:net:normal:2:3:30:<file>` (the network proposes, Normal rolls out) | 1875 | 902 | 2710 |
| `N`, `netsearch:net:net:2:3:30:<file>` | 1927 | 13 098 | 46 017 |
| `netsearch:net:normal:4:3:30:<file>` | 1893 | 1737 | 60 858 (the load) |
| `netsearch:net:normal:8:3:30:<file>` | 1873 | 3331 | 8632 |
| `netsearch:net:normal:16:3:30:<file>` | 1884 | 6567 | 19 951 |
| `netsearch:net:normal:31:3:30:<file>` = `E` | 1891 | 12 690 | 73 108 (the load) |
| `netsearch:net:normal:32:3:30:<file>` | 1891 | 13 181 | 26 186 |
| `netsearch:net:normal:64:3:30:<file>` | 1884 | 26 130 | 62 928 |
| `netsearch:net:normal:128:3:30:<file>` | 1877 | 52 201 | 109 458 |

- **The ratio at the same budget** (2 worlds x 3 candidates): `N` costs 18.9 times `R` and 14.5 times the same proposal with Normal's rollouts;
  the explored player over Normal costs 16.7 times `R`. A world of `N` is about 16 times a world of `E` (a world is 3 rollouts, one a candidate;
  Normal's cost about 410 us a world, the slope of the rows 4 .. 128, the network's about 6.5 ms).
- **`W_e = 31`**: the largest W whose mean is at most `N`'s (12 690 against 13 098 us; 32 worlds read 13 181, 0.6 % over, inside the
  2 % that two runs of one row differ by, so the grid's 32 is not `W_e` and 31 is the integer the rule asks for). At equal time `E` has
  15.5 times the worlds of `N`.
- **The speed of one hand over many cores:** the run `--focus=8,N,E --others=8 --first=4000 --jobs=24` took 24 s for 200 seeds and 114 s
  for 1000 seeds (0.114 s a seed, the three focus players together: 4 rotations of each). **`S` = 50 000**: the largest multiple of 500
  that costs at most 2 hours is 63 000 seeds (0.114 s a seed), above the cap of 50 000, which costs 95 minutes a range. Even 2000 seeds cost
  under 4 minutes, so the fall-back (`N` and `E` at 1 world) does not apply and the budget stays 2 x 3, margin 30.
- **Estimate of the judged runs** (WP 6 of the plan): two ranges of 50 000 seeds, about 95 minutes each, one after the other.

```bash
export PATH="$PWD/engine/.venv/Scripts:$PATH"
cmake --build --preset windows-clang-release --target BagiMahjongArena --parallel 24
B=build/windows-clang-release/bin/BagiMahjongArena.exe; F=data/level8-classic.bin
$B --focus="8,normal:searchWorlds=2,searchCandidates=3,searchMargin=30,netsearch:normal:net:2:3:30:$F,netsearch:net:normal:2:3:30:$F,netsearch:net:net:2:3:30:$F" --others=8 --first=4000 --seeds=40 --jobs=1 --time
$B --focus="netsearch:net:normal:4:3:30:$F,netsearch:net:normal:8:3:30:$F,netsearch:net:normal:16:3:30:$F,netsearch:net:normal:32:3:30:$F,netsearch:net:normal:64:3:30:$F,netsearch:net:normal:128:3:30:$F" --others=8 --first=4000 --seeds=40 --jobs=1 --time
$B --focus="netsearch:net:normal:31:3:30:$F" --others=8 --first=4000 --seeds=40 --jobs=1 --time
$B --focus="8,netsearch:net:net:2:3:30:$F,netsearch:net:normal:31:3:30:$F" --others=8 --first=4000 --seeds=1000 --jobs=24
```

### The rule (written before any judged hand)

Committed before one hand of a judged range is played; no knob, range or verdict word below changes after a number of them is seen. The
price above fixed the budget (2 worlds x 3 candidates, margin 30, no fall-back to 1 world), `W_e` and the size of the ranges `S`.

**The players**, the network file being `data/level8-classic.bin` (level 8's own, byte for byte):

- `8`, the reference: the network alone.
- `N` = `netsearch:net:net:2:3:30:data/level8-classic.bin`: the network proposes its best 3 actions, its own rollouts judge them (2 worlds).
- `E` = `netsearch:net:normal:31:3:30:data/level8-classic.bin`: the same proposal, Normal's rollouts, 31 worlds (`W_e`: the same mean time a
  decision as `N`, "The price").
- The ruler: three level 8 (`--others=8`), the classic rules (the default of the arena). The search over Normal's choosers with the
  network's rollouts (`netsearch:normal:net:...`) is **explored only**, in no verdict: it starts a whole level below the network, so it
  cannot answer the judged question; it answers the entry's literal one, whether the network's rollouts lift the search over Normal.

**The ranges**, `S` = 50 000 seeds each, each played once, as it stands (in `tools/arena_project/seed_ranges.json` as judged):

| Range | First seed | Seeds |
|-------|-----------|-------|
| decision | 1 000 000 000 | 50 000 |
| confirmation | 1 010 000 000 | 50 000 |

**The run** of each range, one a range, one after the other:

```bash
B=build/windows-clang-release/bin/BagiMahjongArena.exe; F=data/level8-classic.bin
$B --focus="8,netsearch:net:net:2:3:30:$F,netsearch:net:normal:31:3:30:$F" --others=8 --first=1000000000 --seeds=50000 --jobs=24
$B --focus="8,netsearch:net:net:2:3:30:$F,netsearch:net:normal:31:3:30:$F" --others=8 --first=1010000000 --seeds=50000 --jobs=24
```

The rows of the report are read against the first focus player, `8` (paired: the same seeds and walls); the points a hand over the three
level 8 seats are the main table, the rating column of the report (`--others=8`) is read beside them.

**Verdict of `N`**, on the paired points a hand of `N` minus `8`, with the half of its 95 % interval (`h`):

- **Stronger than the network alone:** the difference is above 0 by more than `h` on both ranges.
- **As strong:** not that, and not below 0 by more than `h` on either range.
- **Weaker:** the rest.

**Verdict of the rollouts at equal time**, the difference of the paired rows on each range, `(N minus 8) - (E minus 8)`, with the half of
its interval the two halves added in quadrature (wider than a paired one, never narrower):

- **The network's rollouts are better at equal time:** the difference is above 0 by more than that half on both ranges.
- **Worse:** below 0 by more than it on both ranges.
- **No better:** the rest.

The wins % is reported and decides nothing: the match is scored by points. Reported with the verdicts, whichever way they fall: the time a
decision of `N`, `E` and `8` ("The price") and the wall time of each run; the record is written also when the search gains nothing.
**Explored, decides nothing** (played after this commit, on the explored seeds from 4000):
`--focus=normal,normal:searchWorlds=2,searchCandidates=4,searchMargin=30,netsearch:normal:net:2:4:30:<file> --others=normal --first=4000`,
as many seeds as 90 minutes allow and at least 500.

### The judged runs and the verdicts

Played once each on 2026-12-06 with the command of the rule, on the tree `e7fd6449` (no source changed after it), Release, 24 threads,
the machine otherwise idle; the text reports are kept outside the repository (`.../mahjong-bot-net-rollouts-runs/decision.txt` and
`confirmation.txt` of the worker's plans folder), each with an empty error file. The decision range took 5804 s (96.7 minutes), the
confirmation 5823 s (97.1), the estimate of "The price" being 95. 50 000 seeds a range, 200 000 hands a player. Points a hand are over the
three level 8 seats; `+-` is the half of the 95 % interval; "paired" is against the first focus player `8` over the same seeds and walls.

| Range | Player | Wins % | Points a hand | Rating | Paired points a hand | Paired wins % |
|-------|--------|--------|---------------|--------|----------------------|---------------|
| decision, 1 000 000 000 | `8` | 24.73 +- 0.02 | 0.00 | 2000.00 | | |
| | `N` | 23.44 +- 0.12 | -4.82 +- 0.62 | 1938.98 +- 7.80 | -4.82 +- 0.62 (below) | -1.29 +- 0.12 (below) |
| | `E` | 24.73 +- 0.05 | +0.69 +- 0.27 | 2008.73 +- 3.41 | +0.69 +- 0.27 (above) | -0.01 +- 0.04 |
| confirmation, 1 010 000 000 | `8` | 24.71 +- 0.02 | 0.00 | 2000.00 | | |
| | `N` | 23.42 +- 0.12 | -5.29 +- 0.60 | 1932.98 +- 7.58 | -5.29 +- 0.60 (below) | -1.29 +- 0.12 (below) |
| | `E` | 24.72 +- 0.05 | +0.71 +- 0.27 | 2009.02 +- 3.38 | +0.71 +- 0.27 (above) | +0.01 +- 0.04 |

Both reports have the three players as typed, 50 000 seeds, no `error` line. `N` also gives more of its hands away on its own discard than
`8` (+0.30 +- 0.13 and +0.41 +- 0.13 points of "gave win %", significant) and its standing score over its lost hands is 0.23 +- 0.07 lower on
both ranges: the loss is not only in the wins.

- **Verdict of `N`: weaker than the network alone.** The paired difference is below 0 by far more than its interval on both ranges (-4.82 and
  -5.29 points a hand, intervals 0.62 and 0.60); the wins % agree (-1.29 on both). In the scale of the arena that is 61 and 67 rating points
  under level 8 (one level is 100).
- **Verdict of the rollouts at equal time: worse.** `(N - 8) - (E - 8)` is -5.51 +- 0.68 on the decision range and -6.00 +- 0.66 on the
  confirmation (the half-interval of the two added in quadrature), below 0 on both beyond it. At the time a decision of `N` takes (12 to
  13 ms against `8`'s 70 us, 105 with the load of the file), the search with Normal's rollouts is the stronger player by a margin that has nothing to do with the
  noise.
- **`E` is outside the rule's verdict, and above `8` on both ranges** (+0.69 and +0.71 points a hand, paired, significant; the wins % are the
  network's own). It is the same proposal and Normal's rollouts with 31 worlds, at about 180 times the network's time a decision: a fact
  about the search over the network (`mahjong-bot-net-rollouts` did not ask for it, and the rule gave it no verdict word), not a level the
  game can afford; a hint or a level that plays it is a new entry with a time budget ("Left for the owner" of the plan).

### The exploration over Normal (decides nothing)

The question of the entry taken literally: does the network's rollout lift the search over Normal's choosers? Played once on 2026-12-06, after
the rule's commit, on the explored seeds 4000 .. 78 999 (75 000 seeds, 300 000 hands a player), 5320 s on 24 threads, `--others=normal`:
`--focus=normal,normal:searchWorlds=2,searchCandidates=4,searchMargin=30,netsearch:normal:net:2:4:30:data/level8-classic.bin`.

| Player (rollouts by) | Wins % | Paired points a hand against `normal` | Paired wins % |
|----------------------|--------|---------------------------------------|---------------|
| `normal` | 24.96 +- 0.01 | | |
| the search over Normal, 2 x 4, margin 30 (Normal's rollouts) | 23.77 +- 0.11 | -2.37 +- 0.39 (below) | -1.19 +- 0.11 |
| the same, the rollouts by the network (`netsearch:normal:net:2:4:30`) | 23.67 +- 0.12 | -2.93 +- 0.40 (below) | -1.28 +- 0.12 |

Both searches are below Normal, as the page's budget table says of this budget. The network's rollouts do not lift it: the two rows differ by
-0.56 points a hand, within the 0.56 of their intervals added in quadrature (the two are paired with Normal, not with each other), at about
17 times the time a decision ("The price"). No verdict word is given to this row.

### The repeat on explored seeds against level 8 (2026-12-08, decides nothing)

The task `net-vs-netsearch` of the arena runner (`docs/arena-lab.md`), started from build.bagiz.dev on the tree `c68f0a7f`, Release, 24
threads, 7244 s: `--focus=8,N,netsearch:normal:net:2:3:30:data/level8-classic.bin --others=8` on the explored seeds 4000 .. 59 999 in three
tables (from 4000, 13 000 and 31 000: 8000, 17 000 and 29 000 seeds), which step over the judged ranges from 12 000 and 30 000. Pooled by the
seeds (8 : 17 : 29; the halves of the three disjoint tables added in quadrature), 54 000 seeds, 216 000 hands a player, paired with `8`:

| Player | Paired points a hand | Paired wins % |
|--------|----------------------|---------------|
| `N`, the network proposes and rolls out | -4.76 +- 0.58 | -1.29 +- 0.11 |
| Normal proposes, the network rolls out (`netsearch:normal:net:2:3:30`) | -13.33 +- 0.70 | +4.38 +- 0.18 |

- **`N` repeats the judged numbers** (-4.82 and -5.29): each table alone is below 0 beyond its interval (-5.06, -4.88, -4.61).
- **Normal's proposal with the network's rollouts** had no number against level 8 before. It wins more hands than level 8 and smaller
  ones, and stands where Normal itself stands against level 8 (-11.80 +- 0.69 on the same seeds, `docs/bot-levels.md`, "A check on explored
  seeds"): against level 8 too the network's rollouts do not lift the search over Normal.

### What the record says

**The network in the rollouts does not make the search stronger: at 2 worlds a candidate it is weaker than the network alone, by 4.8 and 5.3
points a hand on two fresh ranges, and, at the time it costs, the search with Normal's rollouts is 5.5 and 6.0 points a hand better.**
The same proposal judged by Normal's rollouts (`E`) is above the network alone by 0.7 points a hand on both ranges; over Normal's own
proposal the network's rollouts add nothing the interval can tell from 0. Nothing here is used in the game: no level, hint or analyzer
plays a network rollout, and the build of the game is unchanged (the entry changed `Game/` by the seam only, which no level sets).

What the numbers do not show:

- **The budget is one point.** 2 worlds x 3 candidates, margin 30, fixed before any number from the page's own plateau for Normal's
  rollouts. A world of the network costs about 16 times a world of Normal's rollouts ("The price"), so a larger
  budget is paid for dearly; nothing says the gap closes there, and the runs do not say it does not.
- **The sample of the opponents' hands is the search's own approximation** (`ComputerWorld`: a whole hand consistent with what the seat sees,
  drawn at random); a rollout by the network plays that hand with its own best choice on all four seats, a table the network was not trained
  on (it was trained under the classic rules, on single hands, first by imitating level 8, then by playing, `docs/bot-net.md`). That the sampled
  table is not a table it knows is a reason the runs do not test, and not one they exclude.
- **The reason of the loss is not measured.** The rows give the points and how the hands end (`N` gives more wins away, its lost hands are
  slightly worse); they do not say whether the cause is noise at 2 worlds, a bias of the network's rollouts against the actions it did not
  rank first, or the margin 30 letting a noisy advantage override the network's own choice.
- **`E` against the network alone is a small gain at a large price** (+0.7 points a hand for about 180 times the time); the rule gave no verdict
  word to it, the ranges were not sized for it, and no run here asks whether a smaller `E` keeps it.
- The ranges are the classic rules, level 8 on the other three seats; the other presets and other opponents were not played.
