# The search player

The entry `mahjong-bot-search` built a computer player that looks ahead by playing out sampled hands, and measured it head to head
against Normal with the bot arena (`docs/bot-arena.md`). This page is the record: the design in a page, the budget and how it was
found, the numbers, the decision rule applied to them, and the verdict. The code is `src/Mahjong/Game/ComputerSearch.{h,cpp}` (the
chooser), `ComputerWorld.{h,cpp}` (the sample of a hand) and `HandModel::Capture` / `Restore` (a hand rebuilt from plain data); the
search is a set of knobs of `LevelProfile` (`searchWorlds`, `searchCandidates`, `searchMargin`) that the arena can set
(`normal:searchWorlds=2`); no level of the scale turns it on.

**VERDICT: no switch**

The search player does not beat Normal. At the budget the time rule allowed it is slightly worse (-3 points a hand, -1.5 points of
wins, wins significantly below Normal's on both ranges); with 4 times and 16 times the worlds it is level with Normal, within
intervals that are wide. Section "The rule applied" has the arithmetic, section "What the numbers do and do not show" the limits.

**Verdict of the entry `mahjong-search-levels` (the scale 1..10): no level searches.** No search profile inside the time rule is
stronger than Normal, and none is a better ladder for levels 2..4 than the skip knobs. So 1..4 are skip-knob profiles (each step
significantly above the one below on both ranges), 5 is Normal, and 6..10 are Normal placeholders: the scale of strength ends at 5.
Section "Levels" has the measurements; the top of the scale is the owner's decision.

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
slowest decision (the first discard of 14 tiles with the full candidate count) took at most 0.3 s in a Debug build. The table
thinks in the background and waits for the answer (the pause is a floor, never a ceiling), and this was the reference for a pause
that is not stretched; `kComputerStepSeconds` is 1.0 s. A budget is a count of rollouts, never a clock, so a seed stays one match.
Measured with a Debug `BagiMahjongArena` at `--jobs=1` (summed thread time over-counts, see `docs/bot-arena.md`),
`--others=normal`, seeds 4000 .. 4015 (margin 0: the cost of a decision is the same at any margin; 727 search decisions for 2 x 4, 724, 710, 706 and 723 for the
other shapes of the table, so the means are of slightly different samples), each decision timed with a temporary stderr print (not committed) in two runs, and the table gives the
smaller of the two times of each decision (the machine was shared with other sessions, so a single run has contention spikes):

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
refused). The scale has since become 1..10 (`mahjong-search-levels`, "Levels" below), and still no level searches. The search stays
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
"not significantly above". All runs below are Release, `--jobs=14`, `A=build/macos-release/bin/BagiMahjongArena`, on a machine shared with
other sessions (the wall times are indicative).

The weights tuned by self-play (`docs/bot-weights.md`) were judged by this rule on these two ranges and are **not stronger than Normal**: more points a hand, no more wins ("The judged run (stage 4)" there).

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
`planFromDiscard` (the seat plays Normal until it has made this many discards). No level has a plan. A plan is active when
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
