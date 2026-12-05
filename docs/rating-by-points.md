# The rating by points

A proposed rating of online players read from the points of a match, to replace the Elo by places of `docs/online-rating.md`. **The measurement below has not been run to its end yet: this page holds no number, no verdict and no answer.**

## The formula

`src/Mahjong/Online/PointRating.h`; the numbers are the named constants there. **No room uses it**: the live rating is `docs/online-rating.md`.

**The scale** is one for computers and people: level 8 under the classic rules is 2000 by definition and one level is 100, so level 1 is meant to be 1300 and level 3 the 1500 an account starts with. `U` is the number of points a hand, against three equal opponents, that is worth 100 rating; under the classic rules it is 8. (The even levels of that scale do not exist yet: today's levels sit where they are measured.)

Which seats are counted, which move and which deserted is what it is today (`docs/online-rating.md`, "What counts"). For an account seat `i`, over every other counted seat `j`:

1. `seen = 100 * 3/4 * (points_i - points_j) / hands / U`, `hands` being the `handsPerMatch` of the match. The 3/4: against three equal opponents, what a seat stands above one of them is 4/3 of what it stands above the mean of the table.
2. `correction = clamp(seen - (R_i - R_j), -cap, +cap)`, `cap` = 1000.
3. `step = k * (hands / 16) * sum(correction) / 3`. The divisor is 3 whatever the number of counted pairs.
4. `change = round(step)`, a half away from zero, the rating held in 100..9999. `k` is 0.10 over the first 20 rated matches, then 0.03. All changes of a match come from the ratings before it.

**A deserter** gets `correction = -cap` against every other counted seat, another deserter too, whatever points and ratings: leaving is never better than finishing. A seat that stayed is read by its real points against everybody, deserters too.

**Where an account comes to rest.** Without the cap, the mean of a seat's three `seen` is `100 x / U` for its margin `x` a hand over the mean of the table. So against three computers rated `C` an account stays where it is on average at `C + 100 x / U`: against three level-8 computers, at the number of whoever has its margin. The cap, other tables and the spread of single matches are what the measurement is about.

## Fixed before the run

Written before the first match of the measurement was played; nothing was added or dropped after a number was seen. A row added later is marked as such.

**Matches.** Whole matches of computers (`ComputerTable::PlayMatch`) with the settings a room starts, per rule preset of a room (`kRulesByCode`) and length (8 and 16 hands). Each seed plays the table's arrangement rotated over the four seats; **the seed is the unit of every interval** (95 percent). A seat's **margin** is its points over the mean of the four seats, per `handsPerMatch`, as the formula reads it (not per dealt hand).

**Two seed ranges**, so that no rating is compared with the matches that made it; neither is judged: the **numbers** of the levels from seed 13000000, 2000 seeds a cell; the **matches the accounts are simulated from** (the pool) from seed 14000000, 1000 seeds a cell. Every cell starts at the same seed. If the whole run takes much more than 2 hours, the seeds are cut and that is said.

**Players:** today's levels 1..8, and under the classic rules `8:classicNet=0` (level 8 by its knobs) as a ninth.

**The number of a level** under rules and a length: `x(N)` is the mean margin a hand of level N against three level-8 computers, `number(N) = 2000 + 100 x(N) / U`. Level 8 is 2000 by definition. The classic `U` is 8. Under another preset a **provisional** `U_r = 8 x_r(1) / x_classic(1)`, both read from the 16-hand matches: one `U` a preset for both lengths (what 8 hands would give is shown beside). A computer at a simulated table has the rounded number of its level under those rules and that length.

**The spread of one match** is the standard deviation over matches of the margin of the measured seat divided by `U`: the mean of what its three pairs show, in levels.

**Convergence.** 2000 histories of 320 matches of an account that plays like level N at a table of three level-8 computers: it starts at 1500 with no rated match, and history `h` draws its matches from the pool, with replacement, by `MahjongRng(1 + h)`; each goes through `RateMatchByPoints`.

| Number | Meaning |
|--------|---------|
| fixed point | the rating at which the mean unrounded step of a settled account over the pool is 0, found through `RateMatchByPoints` (a straight line between the two whole ratings around it); `+-` from the seeds of the pool through the slope of the mean step over 50 to either side |
| mean (sd) | over the histories, after 5, 10, 20, 40, 80, 160 and 320 matches |
| settled | matches 161..320 of all histories: the bias is their mean rating less the number, the sd that of all those ratings |
| within 100 / 50 from | the first match after which the mean rating of the histories is that near the number |
| within 100 at 40, 160 | the histories whose rating is that near after that many matches |
| at the cap | the pair corrections of the account that are at the cap, in matches 1..20 and in 161..320 |
| change | the median and the 95th percentile of the size of a match's change, in the same two windows |

**Mixed tables.** An account in one seat against three computers; the **miss** is its fixed point less its number, also as a percent of the difference between its number and the mean number of the three (shown only where that difference is at least 100, one level). Its `+-` joins in quadrature the intervals of the fixed point, of the account's number and (their mean) of the computers' numbers; at a table of the account's own level it is the fixed point's alone. Classic, both lengths: every level 1..8 against three computers of every level, and accounts 3 and 6 against {1,5,8}, {3,5,7}, {1,1,8}; the other presets, 16 hands: accounts 1, 3, 5, 8 against three of 1 and of 5. **Farming:** for each level of account the largest miss over the tables measured for it.

**Four accounts**, classic, both lengths, tables {1,3,5,8}, {5,6,7,8}, {1,1,8,8}, all start at 1500, 2000 histories: the mean over matches 161..320 of an account's rating less the table's mean, beside what the formula would give without the cap, `75 x_i / U` with `x_i` its margin at that table in the same pool, and beside the difference of the numbers. A percent of the first is shown where it is at least 50, of the second where it is at least 100.

**The numbers under test**, one moved at a time from the proposal, classic, both lengths, accounts 1, 3, 5 and 8 against three level-8 computers: first `k` 0.05 and 0.15, settled `k` 0.02 and 0.05, first matches 10 and 30, cap 600, 1500 and none. One row beside the plan's list, fixed here with the others: **a short match counted whole** (8 hands with both `k` doubled, which undoes the weight of a half). The windows stay 1..20 and 161..320 in every row.

**How the numbers are read** (for the owner; no code depends on them): in the classic a settled bias within 25 rating; from 1500 the mean within 100 of the number by match 40; a settled standard deviation of at most 50; a mixed table whose difference is more than 20 percent off is named a defect of the formula.

## The method and the command

`tests/ArenaPointRatingTest.cpp`, three disabled cases, run in a Release build; the same seeds give the same numbers on any number of threads:

```bash
cmake --preset macos-release                    # windows-clang-release on Windows
cmake --build --preset macos-release --target MahjongToolsTests
build/macos-release/bin/MahjongToolsTests --gtest_also_run_disabled_tests --gtest_filter='ArenaPointRatingTest.DISABLED_*'
```

| Case (`ArenaPointRatingTest.`) | Tables |
|------|------|
| `DISABLED_TheNumberOfEveryLevelAndHowAnAccountComesToIt` | `U`, the numbers, the two lengths, the convergence |
| `DISABLED_MixedTablesAndFourAccounts` | the mixed tables, farming, the defects, the four accounts |
| `DISABLED_TheNumbersOfTheFormulaOneMovedAtATime` | the sweep |

A case run alone plays the matches it needs. It plays on 12 threads.

**What is not evidence.** Level 8 against three level 8 under the classic rules is exact by symmetry (the four rotations of a seed are one match), so its row says how fast an account gets there and how far it wanders, not whether the formula puts it right. The same holds for every table of one level.
