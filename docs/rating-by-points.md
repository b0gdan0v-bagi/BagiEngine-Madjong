# The rating by points

The record of the measurement of the rating of online players, which **every room uses since the entry `mahjong-bot-levels-elo`** (slice 2): `docs/online-rating.md` says what the rating does and why, in a page; this one is how it was measured. There are two measurements. **The first, of slice 1 (2026-12-05), is every table up to "The pair measured on the new levels"**: whole matches of the levels as they were before the even steps, with the first proposal's constants (settled `k` 0.03, cap 1000), a rating that no room used; its "For the owner" below is what the owner was told and what was decided of it. **The second (2026-12-06) is "The pair measured on the new levels" and what follows**: the levels 1..8 of `docs/bot-levels.md` and the owner's pair, which is what the room runs, and the limit on far weaker computers.

## For the owner (the first measurement, slice 1)

The formula was measured on whole matches of **the computer levels as they were before the even steps** (the numbers below are those levels'; the second measurement redoes them on the new ones). The code kept the first proposal's constants: `k` 0.10 over the first 20 matches, then 0.03, cap 1000 (**the owner's answers below changed them: 0.02, 1500, a deserter's loss 1000**). On the scale level 8 is 2000 and 100 is one level (8 points a hand, classic). The **number** of a level is where its points against three level-8 computers put it; an account that plays like level N and starts at 1500 should come to that number.

**Classic, an account against three level-8 computers** (cells with two values: 16 hands / 8 hands)

| plays like level | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | reading fixed before the run |
|---|---|---|---|---|---|---|---|---|---|
| number of the level (16 hands) | 1074 | 1367 | 1577 | 1724 | 1879 | 1939 | 1950 | 2000 | |
| **settles at it?** settled rating less the number | +34 / +98 | +46 / +98 | +46 / +75 | +59 / +53 | +29 / +51 | +11 / +21 | +1 / +4 | -2 / -27 | within 25: **not met** for levels 1..5 (and 8 at 8 hands) |
| **after how many?** the mean is within one level from match | 20 / 219 | 6 / 137 | 1 / 1 | 7 / 17 | 13 / 39 | 17 / 65 | 18 / 75 | 20 / 107 | by 40: met at 16 hands, **not met** at 8 for 1, 2, 6..8 |
| **how far it wanders** once settled (sd) | 48 / 42 | 55 / 48 | 58 / 51 | 62 / 55 | 62 / 55 | 66 / 59 | 68 / 57 | 69 / 59 | at most 50: **not met**, but for 1 (and 2 at 8 hands) |
| what one match says (sd, in **levels**) | 4.7 / 6.6 | 5.1 / 7.1 | 5.4 / 7.6 | 5.7 / 7.9 | 5.7 / 8.1 | 6.9 / 9.5 | 7.0 / 9.6 | 6.7 / 9.9 | your guess was 3 to 4 |
| **farming:** most gained over the number by choosing the computers | +200 / +184 | +208 / +196 | +310 / +299 | +345 / +314 | +355 / +340 | +513 / +438 | +530 / +461 | +563 / +480 | a mixed table over 20% off is a defect: **17 of 51** and **18 of 51** |

- **One match moves** a new account by 30..38 (median; 19 of 20 by at most 77..100, one level), later by 7..11 (at most 22..30); at 8 hands 17..21 (42..50), later 4..6 (12..15). After 160 matches of 16 hands 75..91% of accounts are within one level of their number.
- "Settled" is matches 161..320. At 8 hands level 8 is still climbing there (it rests at exactly 2000, by symmetry); levels 1..7 rest +86, +97, +83, +68, +72, +46, +28 above.
- **Mixed tables are the largest defect.** Three level-1 computers lift a strong account far above its number (level 8 comes to 2563). At every other classic table of 16 hands the miss is at most 200 rating (-31..+35% of the difference of the numbers); against three level-2 computers at most +150. Four accounts with no computer, starting together, keep a mean of 1500 whatever their strength; their settled differences are 73..135% of those of the numbers.

**Other presets** (16 hands; `U` = points a hand worth 100 rating, provisional then, the second measurement sets it; farming measured only at three level-1 or level-5 computers)

| rules | `U` | numbers of levels 1..8 | one match, levels | settled less number | settled sd | within one level from match, slowest | farming, up to |
|---|---|---|---|---|---|---|---|
| classic | 8 | 1074 1367 1577 1724 1879 1939 1950 2000 | 4.7..7.0 | -2..+59 | 48..69 | 20 | +563 |
| classic-flowers | 14.6 | 1074 1367 1586 1743 1865 1967 1983 2000 | 5.7..7.7 | -10..+37 | 60..80 | 27 | +629 |
| hong-kong | 0.86 | 1074 1106 1160 1176 1214 1963 2000 2000 | 8.1..11.9 | -3..+89 | 74..99 | 93 | +208 |
| no-one-suit | 5.7 | 1074 1366 1606 1786 1931 1931 2000 2000 | 4.6..6.9 | -1..+25 | 49..71 | 20 | +753 |
| no-east-factor | 4.9 | 1074 1377 1575 1727 1862 1952 1985 2000 | 4.5..7.0 | -7..+43 | 47..71 | 22 | +517 |
| no-calling | 3.9 | 1074 1248 1433 1588 1748 1927 1939 2000 | 10.4..13.4 | -25..+102 | 88..106 | 232 | +92 |

Equal numbers are the same players under those rules, as the code means them ("The full tables"). At 8 hands every preset settles further off (up to +167 under `hong-kong`, +213 under `no-calling`) and later. **A short match needs no computer table of its own:** the numbers from 8 and 16 hands differ by at most 20 rating for every level and preset, never beyond the interval of the difference.

**The constants** (one moved at a time; classic, accounts 1, 3, 5, 8; figures of 16 hands unless said)

| constant | verdict | why |
|---|---|---|
| first `k` 0.10 | keep | 0.05 misses match 40 (levels 1 and 8: 55, 54); 0.15 saves a few matches but a new account's large change grows to 1.1..1.5 levels |
| first 20 matches | keep | 10 misses match 40 (44); 30 brings nobody within one level sooner, only within half a level |
| settled `k` 0.03 | **recommended: 0.02** | sd 40..56 instead of 48..69, a settled match moves at most 14..20 (19 of 20). Cost: within half a level later (levels 1, 8: match 94, 62 instead of 70, 48); at 8 hands levels 1, 8 are within one level from 318, 150 instead of 219, 107, settle +113, -56 off instead of +98, -27, and at match 160 level 8 is within one level in 54% of histories instead of 78% |
| cap 1000 | **recommended: 1500, a deserter's loss staying at 1000** | the cap is what lifts settled ratings: levels 1, 3, 5, 8 +6, +30, +16, -1 instead of +34, +46, +29, -2. Without a cap -18..+16, but sd 57..87. Cost of 1500: sd 53..77, and a new account's large change 91..136 instead of 77..100 |

No row meets both the 25 and the 50. The two recommendations together were **not measured**; scaling one row by the other suggests an sd of about 44..63.

**Decided (2026-12-05)** by the owner, to the seven open questions of this section, and where each is now:

1. **The two constants:** settled `k` **0.02**, cap **1500**, **a deserter's loss a constant of its own, 1000**; first `k` 0.10 over the first 20 matches. The pair was measured, the mixed tables included, before the rating went live: "The pair measured on the new levels".
2. **A short match counts half**, and the first 20 matches are **counted in full-match units** (a short one is half: 40 short matches); the record carries the count (`matchHalves`, `docs/online-rating.md`, "The record"). Measured in the second measurement, question (3).
3. **Two deserters at one table** keep the full loss against each other; the loss is the smaller of -1000 and what staying would have given, so that leaving is never better than finishing with a cap above the loss.
4. **The margin stays divided by the match's 8 or 16 hands**, not by the hands dealt.
5. **`U` of the other presets** stayed provisional until the new level 1 set it: classic 7.90, `classic-flowers` 14.07, `hong-kong` 1.21, `no-one-suit` 5.42, `no-east-factor` 4.77, `no-calling` 6.08 (second measurement, question (5); `RatingUnitOf`).
6. **Farming:** the mixed tables were measured again on the new levels (+238 / +170, above a level) and the declaration skip of the new low levels is capped at 45 (`docs/bot-levels.md`, rule (f)); **a computer rated 300 or more below an account is in no pair** (`kFarComputerGap`, "Computers far below an account count for less").
7. **`hong-kong` and `no-calling`** are noisier and slower: accepted, written as it is (`docs/online-rating.md`, "What is not promised"; the scale of `hong-kong` has its own entry, `mahjong-levels-hong-kong-scale`).

The questions as they were put, with the recommendations of the first measurement, are in the history of this file; the reasons for each constant are in `docs/online-rating.md`, "The formula".

## The formula

`src/Mahjong/Online/PointRating.h`; the numbers are the named constants there.

**The scale** is one for computers and people: level 8 under the classic rules is 2000 by definition and one level is 100, so level 1 is meant to be 1300 and level 3 the 1500 an account starts with. `U` is the number of points a hand, against three equal opponents, that is worth 100 rating; under the classic rules it is 7.90 (8 in the first measurement, of the levels before the even steps, which are the ones this section's numbers were read from).

Which seats are counted, which move and which deserted is what it is today (`docs/online-rating.md`, "What counts"). For an account seat `i`, over every other counted seat `j`:

1. `seen = 100 * 3/4 * (points_i - points_j) / hands / U`, `hands` being the `handsPerMatch` of the match. The 3/4: against three equal opponents, what a seat stands above one of them is 4/3 of what it stands above the mean of the table.
2. `correction = clamp(seen - (R_i - R_j), -cap, +cap)`, `cap` = 1000 in the first proposal, **1500 in the room**.
3. `step = k * (hands / 16) * sum(correction) / 3`. The divisor is 3 whatever the number of counted pairs.
4. `change = round(step)`, a half away from zero, the rating held in 100..9999. `k` is 0.10 over the first 20 rated matches (in full-match units, `docs/online-rating.md`), then 0.03 in the first proposal and **0.02 in the room**. All changes of a match come from the ratings before it.

**A deserter** gets `correction = -cap` against every other counted seat in the first proposal, another deserter too, whatever points and ratings: leaving is never better than finishing. **In the room it is the smaller of -1000 and what staying would have given** (a cap of 1500 above the loss). A seat that stayed is read by its real points against everybody, deserters too.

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

`tests/ArenaPointRatingTest.cpp`, disabled cases (the first three of the first measurement, the two last of the second; the first measurement's variants differ from the second's, see "The pair measured on the new levels"), run in a Release build; the same seeds give the same numbers on any number of threads:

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
| `DISABLED_TheUnitOfEveryPreset` | `U` of every preset (the second run; the first table of the first case, by itself 9 minutes) |
| `DISABLED_TheLimitOnFarComputers` | the limit on computers far below an account (WP 9; 13 minutes) |

A case run alone plays the matches it needs. It plays on 12 threads.

**The run of the tables below:** 2026-12-05, the Release build of commit `50526c18` (`windows-clang-release`) on an i7-13700K under Windows, 12 threads at below-normal priority, all three cases in one process, exit 0. It took 11228 s (3 h 7 min): 2 h 47 min the first case, 20 min the mixed tables and four accounts, seconds the sweep, whose matches the first case had played. That is well past the 2 hours of "Fixed before the run"; the seeds were **not** cut, the run was let finish at the full sizes. No row was added after it.

**What is not evidence.** Level 8 against three level 8 under the classic rules is exact by symmetry (the four rotations of a seed are one match), so its row says how fast an account gets there and how far it wanders, not whether the formula puts it right. The same holds for every table of one level.

## The full tables

As the run printed them. Its first line: numbers: seeds from 13000000, 2000 a cell; matches the accounts are drawn from: seeds from 14000000, 1000 a cell; four matches a seed; 2000 histories of 320 matches.

**Rows that are equal are the same players.** Under `hong-kong` level 8 plays as level 7 (the one-suit line lifts a hand to the minimum there, so level 8 never refuses its plan: `src/Mahjong/Game/CLAUDE.md`, "Computer player"). Under `no-one-suit` the one-suit plan never pays: level 6 plays as Normal (5) and level 8 as level 7. Their matches are the same seed for seed, and 7 against three of 8 is a table of four equal players there, so its margin is exactly 0. Level 1 has the number 1074 over 16 hands under every preset by the definition of the provisional `U`.

### `U`

| rules | level 1, margin a hand, 16 hands | U | U if read from 8 hands |
|-------|----------------------------------|---|------------------------|
| classic | -74.10 | 8.00 | 8.00 |
| classic-flowers | -135.35 | 14.61 | 14.91 |
| hong-kong | -7.97 | 0.86 | 0.86 |
| no-one-suit | -52.75 | 5.70 | 5.78 |
| no-east-factor | -45.64 | 4.93 | 4.97 |
| no-calling | -36.12 | 3.90 | 3.91 |

### The numbers of the levels

| rules | hands | level | margin a hand | +- | a dealt hand | number | +- | hands won, % | hands dealt | drawn and replayed, % | sd of a match, levels |
|-------|-------|-------|---------------|----|--------------|--------|----|--------------|-------------|-----------------------|-------------------------|
| classic | 8 | 1 | -73.32 | 1.26 | -71.92 | 1083 | 16 | 9.3 | 8.16 | 1.9 | 6.57 |
| classic | 8 | 2 | -50.78 | 1.29 | -50.17 | 1365 | 16 | 17.0 | 8.10 | 1.2 | 7.12 |
| classic | 8 | 3 | -33.96 | 1.39 | -33.64 | 1575 | 17 | 22.2 | 8.08 | 1.0 | 7.61 |
| classic | 8 | 4 | -21.23 | 1.46 | -21.06 | 1735 | 18 | 26.5 | 8.06 | 0.8 | 7.90 |
| classic | 8 | 5 | -10.41 | 1.64 | -10.34 | 1870 | 20 | 30.1 | 8.06 | 0.7 | 8.14 |
| classic | 8 | 6 | -6.36 | 1.94 | -6.29 | 1920 | 24 | 24.9 | 8.08 | 1.0 | 9.48 |
| classic | 8 | 7 | -5.62 | 2.00 | -5.56 | 1930 | 25 | 23.8 | 8.09 | 1.1 | 9.59 |
| classic | 8 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.7 | 8.09 | 1.1 | 9.87 |
| classic | 8 | 8:classicNet=0 | -2.30 | 1.87 | -2.28 | 1971 | 23 | 26.8 | 8.07 | 0.9 | 9.23 |
| classic | 16 | 1 | -74.10 | 0.91 | -72.74 | 1074 | 11 | 9.2 | 16.30 | 1.8 | 4.67 |
| classic | 16 | 2 | -50.62 | 0.97 | -50.00 | 1367 | 12 | 17.0 | 16.20 | 1.2 | 5.14 |
| classic | 16 | 3 | -33.84 | 1.00 | -33.52 | 1577 | 13 | 22.2 | 16.15 | 0.9 | 5.43 |
| classic | 16 | 4 | -22.08 | 1.09 | -21.90 | 1724 | 14 | 26.4 | 16.13 | 0.8 | 5.66 |
| classic | 16 | 5 | -9.65 | 1.27 | -9.59 | 1879 | 16 | 30.2 | 16.11 | 0.7 | 5.74 |
| classic | 16 | 6 | -4.91 | 1.55 | -4.86 | 1939 | 19 | 25.1 | 16.16 | 1.0 | 6.88 |
| classic | 16 | 7 | -4.04 | 1.59 | -3.99 | 1950 | 20 | 23.9 | 16.17 | 1.1 | 6.97 |
| classic | 16 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.7 | 16.17 | 1.0 | 6.70 |
| classic | 16 | 8:classicNet=0 | -1.85 | 1.53 | -1.84 | 1977 | 19 | 26.7 | 16.14 | 0.9 | 6.78 |
| classic-flowers | 8 | 1 | -136.63 | 2.76 | -135.42 | 1065 | 19 | 8.0 | 8.07 | 0.9 | 8.11 |
| classic-flowers | 8 | 2 | -92.69 | 2.96 | -92.16 | 1366 | 20 | 15.3 | 8.05 | 0.6 | 9.10 |
| classic-flowers | 8 | 3 | -57.72 | 3.10 | -57.44 | 1605 | 21 | 20.5 | 8.04 | 0.5 | 9.70 |
| classic-flowers | 8 | 4 | -39.97 | 3.02 | -39.82 | 1726 | 21 | 24.2 | 8.03 | 0.4 | 9.85 |
| classic-flowers | 8 | 5 | -20.85 | 3.14 | -20.78 | 1857 | 21 | 27.4 | 8.03 | 0.3 | 9.99 |
| classic-flowers | 8 | 6 | -5.29 | 3.12 | -5.26 | 1964 | 21 | 22.9 | 8.04 | 0.4 | 10.93 |
| classic-flowers | 8 | 7 | -3.08 | 2.45 | -3.06 | 1979 | 17 | 22.3 | 8.04 | 0.5 | 10.99 |
| classic-flowers | 8 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.9 | 8.03 | 0.3 | 10.94 |
| classic-flowers | 16 | 1 | -135.35 | 1.97 | -134.07 | 1074 | 14 | 8.1 | 16.15 | 0.9 | 5.67 |
| classic-flowers | 16 | 2 | -92.48 | 2.09 | -91.89 | 1367 | 14 | 15.4 | 16.10 | 0.6 | 6.25 |
| classic-flowers | 16 | 3 | -60.48 | 2.20 | -60.19 | 1586 | 15 | 20.1 | 16.08 | 0.5 | 6.74 |
| classic-flowers | 16 | 4 | -37.54 | 2.23 | -37.40 | 1743 | 15 | 24.3 | 16.06 | 0.4 | 6.87 |
| classic-flowers | 16 | 5 | -19.70 | 2.34 | -19.64 | 1865 | 16 | 27.6 | 16.05 | 0.3 | 7.07 |
| classic-flowers | 16 | 6 | -4.77 | 2.44 | -4.75 | 1967 | 17 | 23.0 | 16.07 | 0.4 | 7.67 |
| classic-flowers | 16 | 7 | -2.51 | 2.03 | -2.50 | 1983 | 14 | 22.4 | 16.08 | 0.5 | 7.67 |
| classic-flowers | 16 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.9 | 16.07 | 0.4 | 7.53 |
| hong-kong | 8 | 1 | -7.92 | 0.24 | -5.75 | 1080 | 28 | 11.7 | 11.01 | 27.3 | 12.17 |
| hong-kong | 8 | 2 | -7.69 | 0.22 | -5.63 | 1106 | 26 | 12.2 | 10.93 | 26.8 | 11.43 |
| hong-kong | 8 | 3 | -7.07 | 0.23 | -5.21 | 1178 | 26 | 13.0 | 10.86 | 26.3 | 11.67 |
| hong-kong | 8 | 4 | -6.92 | 0.23 | -5.12 | 1195 | 27 | 13.6 | 10.81 | 26.0 | 11.76 |
| hong-kong | 8 | 5 | -6.90 | 0.23 | -5.12 | 1198 | 27 | 13.7 | 10.77 | 25.7 | 11.54 |
| hong-kong | 8 | 6 | -0.23 | 0.22 | -0.18 | 1973 | 25 | 18.6 | 10.41 | 23.2 | 16.15 |
| hong-kong | 8 | 7 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 19.3 | 10.36 | 22.8 | 16.48 |
| hong-kong | 8 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 19.3 | 10.36 | 22.8 | 16.48 |
| hong-kong | 16 | 1 | -7.97 | 0.17 | -5.78 | 1074 | 19 | 11.6 | 22.05 | 27.4 | 8.34 |
| hong-kong | 16 | 2 | -7.69 | 0.16 | -5.62 | 1106 | 19 | 12.1 | 21.91 | 27.0 | 8.10 |
| hong-kong | 16 | 3 | -7.22 | 0.16 | -5.31 | 1160 | 19 | 12.9 | 21.77 | 26.5 | 8.16 |
| hong-kong | 16 | 4 | -7.09 | 0.17 | -5.25 | 1176 | 20 | 13.4 | 21.61 | 25.9 | 8.36 |
| hong-kong | 16 | 5 | -6.77 | 0.17 | -5.03 | 1214 | 19 | 13.7 | 21.53 | 25.7 | 8.22 |
| hong-kong | 16 | 6 | -0.32 | 0.18 | -0.25 | 1963 | 21 | 18.6 | 20.76 | 22.9 | 11.44 |
| hong-kong | 16 | 7 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 19.4 | 20.64 | 22.5 | 11.94 |
| hong-kong | 16 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 19.4 | 20.64 | 22.5 | 11.94 |
| no-one-suit | 8 | 1 | -52.98 | 0.86 | -52.69 | 1070 | 15 | 6.9 | 8.04 | 0.6 | 6.50 |
| no-one-suit | 8 | 2 | -35.43 | 1.00 | -35.30 | 1378 | 18 | 13.6 | 8.03 | 0.4 | 7.82 |
| no-one-suit | 8 | 3 | -22.49 | 1.01 | -22.42 | 1605 | 18 | 18.2 | 8.02 | 0.3 | 8.53 |
| no-one-suit | 8 | 4 | -11.85 | 1.10 | -11.82 | 1792 | 19 | 22.0 | 8.02 | 0.2 | 9.12 |
| no-one-suit | 8 | 5 | -3.63 | 1.11 | -3.62 | 1936 | 19 | 25.2 | 8.02 | 0.2 | 9.36 |
| no-one-suit | 8 | 6 | -3.63 | 1.11 | -3.62 | 1936 | 19 | 25.2 | 8.02 | 0.2 | 9.36 |
| no-one-suit | 8 | 7 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.9 | 8.02 | 0.2 | 9.67 |
| no-one-suit | 8 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.9 | 8.02 | 0.2 | 9.67 |
| no-one-suit | 16 | 1 | -52.75 | 0.61 | -52.43 | 1074 | 11 | 7.2 | 16.10 | 0.6 | 4.57 |
| no-one-suit | 16 | 2 | -36.11 | 0.69 | -35.96 | 1366 | 12 | 13.6 | 16.07 | 0.4 | 5.47 |
| no-one-suit | 16 | 3 | -22.46 | 0.76 | -22.38 | 1606 | 13 | 18.1 | 16.05 | 0.3 | 6.12 |
| no-one-suit | 16 | 4 | -12.17 | 0.79 | -12.14 | 1786 | 14 | 22.0 | 16.04 | 0.3 | 6.46 |
| no-one-suit | 16 | 5 | -3.92 | 0.81 | -3.91 | 1931 | 14 | 25.1 | 16.04 | 0.2 | 6.72 |
| no-one-suit | 16 | 6 | -3.92 | 0.81 | -3.91 | 1931 | 14 | 25.1 | 16.04 | 0.2 | 6.72 |
| no-one-suit | 16 | 7 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.9 | 16.05 | 0.3 | 6.87 |
| no-one-suit | 16 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.9 | 16.05 | 0.3 | 6.87 |
| no-east-factor | 8 | 1 | -45.57 | 0.73 | -45.09 | 1075 | 15 | 8.1 | 8.09 | 1.1 | 6.21 |
| no-east-factor | 8 | 2 | -30.81 | 0.79 | -30.58 | 1375 | 16 | 15.5 | 8.06 | 0.7 | 7.12 |
| no-east-factor | 8 | 3 | -21.23 | 0.81 | -21.12 | 1569 | 17 | 20.3 | 8.04 | 0.5 | 7.42 |
| no-east-factor | 8 | 4 | -13.07 | 0.84 | -13.01 | 1735 | 17 | 24.5 | 8.04 | 0.5 | 7.78 |
| no-east-factor | 8 | 5 | -6.99 | 0.87 | -6.96 | 1858 | 18 | 27.8 | 8.04 | 0.5 | 7.89 |
| no-east-factor | 8 | 6 | -2.25 | 0.97 | -2.24 | 1954 | 20 | 23.1 | 8.05 | 0.6 | 9.82 |
| no-east-factor | 8 | 7 | -1.59 | 0.76 | -1.58 | 1968 | 16 | 22.1 | 8.05 | 0.6 | 9.71 |
| no-east-factor | 8 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.9 | 8.04 | 0.5 | 9.42 |
| no-east-factor | 16 | 1 | -45.64 | 0.54 | -45.14 | 1074 | 11 | 8.2 | 16.18 | 1.1 | 4.50 |
| no-east-factor | 16 | 2 | -30.71 | 0.59 | -30.51 | 1377 | 12 | 15.7 | 16.11 | 0.7 | 5.05 |
| no-east-factor | 16 | 3 | -20.92 | 0.61 | -20.80 | 1575 | 12 | 20.4 | 16.09 | 0.6 | 5.35 |
| no-east-factor | 16 | 4 | -13.45 | 0.61 | -13.39 | 1727 | 12 | 24.4 | 16.07 | 0.4 | 5.51 |
| no-east-factor | 16 | 5 | -6.79 | 0.63 | -6.76 | 1862 | 13 | 27.9 | 16.06 | 0.4 | 5.64 |
| no-east-factor | 16 | 6 | -2.39 | 0.73 | -2.37 | 1952 | 15 | 23.1 | 16.08 | 0.5 | 6.87 |
| no-east-factor | 16 | 7 | -0.72 | 0.66 | -0.72 | 1985 | 13 | 22.3 | 16.10 | 0.6 | 7.01 |
| no-east-factor | 16 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.9 | 16.08 | 0.5 | 6.68 |
| no-calling | 8 | 1 | -35.80 | 1.25 | -35.56 | 1082 | 32 | 18.7 | 8.05 | 0.7 | 14.34 |
| no-calling | 8 | 2 | -29.32 | 1.30 | -29.15 | 1248 | 33 | 21.2 | 8.05 | 0.6 | 14.64 |
| no-calling | 8 | 3 | -22.45 | 1.32 | -22.33 | 1424 | 34 | 23.3 | 8.04 | 0.5 | 15.32 |
| no-calling | 8 | 4 | -16.74 | 1.35 | -16.65 | 1571 | 35 | 25.6 | 8.04 | 0.5 | 15.60 |
| no-calling | 8 | 5 | -10.34 | 1.37 | -10.30 | 1735 | 35 | 28.0 | 8.03 | 0.4 | 15.44 |
| no-calling | 8 | 6 | -3.50 | 1.51 | -3.48 | 1910 | 39 | 23.1 | 8.05 | 0.6 | 18.86 |
| no-calling | 8 | 7 | -1.82 | 1.23 | -1.81 | 1953 | 31 | 22.2 | 8.05 | 0.6 | 19.12 |
| no-calling | 8 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.9 | 8.04 | 0.6 | 18.94 |
| no-calling | 16 | 1 | -36.12 | 0.95 | -35.87 | 1074 | 24 | 18.7 | 16.11 | 0.7 | 10.39 |
| no-calling | 16 | 2 | -29.33 | 0.91 | -29.16 | 1248 | 23 | 21.3 | 16.09 | 0.6 | 10.41 |
| no-calling | 16 | 3 | -22.12 | 0.96 | -22.01 | 1433 | 25 | 23.4 | 16.08 | 0.5 | 10.91 |
| no-calling | 16 | 4 | -16.06 | 0.97 | -15.99 | 1588 | 25 | 25.7 | 16.07 | 0.4 | 11.04 |
| no-calling | 16 | 5 | -9.84 | 0.98 | -9.80 | 1748 | 25 | 27.9 | 16.06 | 0.4 | 10.92 |
| no-calling | 16 | 6 | -2.85 | 1.14 | -2.84 | 1927 | 29 | 23.3 | 16.09 | 0.5 | 13.37 |
| no-calling | 16 | 7 | -2.40 | 0.97 | -2.38 | 1939 | 25 | 22.1 | 16.10 | 0.6 | 13.20 |
| no-calling | 16 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.9 | 16.08 | 0.5 | 12.94 |

### 8 hands against 16

| rules | level | margin a hand, 8 hands | 16 hands | number, 8 hands | 16 hands | 8 less 16 | +- |
|-------|-------|------------------------|----------|-----------------|----------|-----------|----|
| classic | 1 | -73.32 | -74.10 | 1083 | 1074 | +10 | 19 |
| classic | 2 | -50.78 | -50.62 | 1365 | 1367 | -2 | 20 |
| classic | 3 | -33.96 | -33.84 | 1575 | 1577 | -1 | 21 |
| classic | 4 | -21.23 | -22.08 | 1735 | 1724 | +11 | 23 |
| classic | 5 | -10.41 | -9.65 | 1870 | 1879 | -10 | 26 |
| classic | 6 | -6.36 | -4.91 | 1920 | 1939 | -18 | 31 |
| classic | 7 | -5.62 | -4.04 | 1930 | 1950 | -20 | 32 |
| classic | 8 | +0.00 | +0.00 | 2000 | 2000 | +0 | 0 |
| classic | 8:classicNet=0 | -2.30 | -1.85 | 1971 | 1977 | -6 | 30 |
| classic-flowers | 1 | -136.63 | -135.35 | 1065 | 1074 | -9 | 23 |
| classic-flowers | 2 | -92.69 | -92.48 | 1366 | 1367 | -1 | 25 |
| classic-flowers | 3 | -57.72 | -60.48 | 1605 | 1586 | +19 | 26 |
| classic-flowers | 4 | -39.97 | -37.54 | 1726 | 1743 | -17 | 26 |
| classic-flowers | 5 | -20.85 | -19.70 | 1857 | 1865 | -8 | 27 |
| classic-flowers | 6 | -5.29 | -4.77 | 1964 | 1967 | -4 | 27 |
| classic-flowers | 7 | -3.08 | -2.51 | 1979 | 1983 | -4 | 22 |
| classic-flowers | 8 | +0.00 | +0.00 | 2000 | 2000 | +0 | 0 |
| hong-kong | 1 | -7.92 | -7.97 | 1080 | 1074 | +6 | 34 |
| hong-kong | 2 | -7.69 | -7.69 | 1106 | 1106 | +1 | 32 |
| hong-kong | 3 | -7.07 | -7.22 | 1178 | 1160 | +17 | 33 |
| hong-kong | 4 | -6.92 | -7.09 | 1195 | 1176 | +20 | 33 |
| hong-kong | 5 | -6.90 | -6.77 | 1198 | 1214 | -15 | 33 |
| hong-kong | 6 | -0.23 | -0.32 | 1973 | 1963 | +11 | 33 |
| hong-kong | 7 | +0.00 | +0.00 | 2000 | 2000 | +0 | 0 |
| hong-kong | 8 | +0.00 | +0.00 | 2000 | 2000 | +0 | 0 |
| no-one-suit | 1 | -52.98 | -52.75 | 1070 | 1074 | -4 | 19 |
| no-one-suit | 2 | -35.43 | -36.11 | 1378 | 1366 | +12 | 21 |
| no-one-suit | 3 | -22.49 | -22.46 | 1605 | 1606 | -0 | 22 |
| no-one-suit | 4 | -11.85 | -12.17 | 1792 | 1786 | +6 | 24 |
| no-one-suit | 5 | -3.63 | -3.92 | 1936 | 1931 | +5 | 24 |
| no-one-suit | 6 | -3.63 | -3.92 | 1936 | 1931 | +5 | 24 |
| no-one-suit | 7 | +0.00 | +0.00 | 2000 | 2000 | +0 | 0 |
| no-one-suit | 8 | +0.00 | +0.00 | 2000 | 2000 | +0 | 0 |
| no-east-factor | 1 | -45.57 | -45.64 | 1075 | 1074 | +1 | 19 |
| no-east-factor | 2 | -30.81 | -30.71 | 1375 | 1377 | -2 | 20 |
| no-east-factor | 3 | -21.23 | -20.92 | 1569 | 1575 | -6 | 21 |
| no-east-factor | 4 | -13.07 | -13.45 | 1735 | 1727 | +8 | 21 |
| no-east-factor | 5 | -6.99 | -6.79 | 1858 | 1862 | -4 | 22 |
| no-east-factor | 6 | -2.25 | -2.39 | 1954 | 1952 | +3 | 25 |
| no-east-factor | 7 | -1.59 | -0.72 | 1968 | 1985 | -17 | 20 |
| no-east-factor | 8 | +0.00 | +0.00 | 2000 | 2000 | +0 | 0 |
| no-calling | 1 | -35.80 | -36.12 | 1082 | 1074 | +8 | 40 |
| no-calling | 2 | -29.32 | -29.33 | 1248 | 1248 | +0 | 41 |
| no-calling | 3 | -22.45 | -22.12 | 1424 | 1433 | -9 | 42 |
| no-calling | 4 | -16.74 | -16.06 | 1571 | 1588 | -17 | 43 |
| no-calling | 5 | -10.34 | -9.84 | 1735 | 1748 | -13 | 43 |
| no-calling | 6 | -3.50 | -2.85 | 1910 | 1927 | -17 | 48 |
| no-calling | 7 | -1.82 | -2.40 | 1953 | 1939 | +15 | 40 |
| no-calling | 8 | +0.00 | +0.00 | 2000 | 2000 | +0 | 0 |

### Convergence: where an account comes to rest and how it gets there

| rules | hands | like | number | fixed point | +- | mean (sd) after 5 | 10 | 20 | 40 | 80 | 160 | 320 |
|-------|-------|------|--------|-------------|----|-------------------|----|----|----|----|-----|-----|
| classic | 8 | 1 | 1083 | 1169 | 17 | 1439 (42) | 1390 (54) | 1316 (66) | 1285 (58) | 1242 (48) | 1198 (43) | 1173 (41) |
| classic | 8 | 2 | 1365 | 1462 | 20 | 1494 (49) | 1489 (65) | 1478 (75) | 1473 (67) | 1468 (56) | 1464 (49) | 1463 (47) |
| classic | 8 | 3 | 1575 | 1658 | 21 | 1527 (51) | 1550 (67) | 1583 (80) | 1598 (71) | 1620 (60) | 1641 (52) | 1656 (52) |
| classic | 8 | 4 | 1735 | 1803 | 23 | 1551 (52) | 1595 (66) | 1656 (82) | 1685 (73) | 1728 (61) | 1771 (54) | 1798 (54) |
| classic | 8 | 5 | 1870 | 1942 | 25 | 1573 (51) | 1637 (67) | 1730 (83) | 1773 (74) | 1832 (63) | 1897 (56) | 1935 (53) |
| classic | 8 | 6 | 1920 | 1966 | 28 | 1573 (52) | 1636 (70) | 1734 (86) | 1780 (76) | 1843 (66) | 1913 (58) | 1957 (59) |
| classic | 8 | 7 | 1930 | 1958 | 29 | 1573 (53) | 1635 (69) | 1731 (86) | 1776 (77) | 1837 (66) | 1906 (57) | 1950 (56) |
| classic | 8 | 8 | 2000 | 2000 | 0 | 1580 (52) | 1648 (71) | 1750 (87) | 1797 (79) | 1867 (66) | 1944 (58) | 1990 (58) |
| classic | 8 | 8:classicNet=0 | 1971 | 2003 | 29 | 1580 (52) | 1649 (70) | 1753 (85) | 1802 (76) | 1870 (66) | 1944 (58) | 1995 (57) |
| classic | 16 | 1 | 1074 | 1106 | 15 | 1359 (67) | 1271 (80) | 1173 (88) | 1145 (65) | 1120 (50) | 1110 (48) | 1106 (48) |
| classic | 16 | 2 | 1367 | 1413 | 16 | 1470 (78) | 1448 (93) | 1428 (100) | 1421 (74) | 1416 (58) | 1412 (54) | 1412 (55) |
| classic | 16 | 3 | 1577 | 1623 | 17 | 1540 (85) | 1569 (100) | 1598 (108) | 1609 (80) | 1617 (60) | 1623 (57) | 1623 (58) |
| classic | 16 | 4 | 1724 | 1783 | 18 | 1596 (83) | 1665 (101) | 1733 (110) | 1753 (82) | 1773 (64) | 1782 (60) | 1782 (61) |
| classic | 16 | 5 | 1879 | 1909 | 21 | 1643 (82) | 1739 (100) | 1837 (109) | 1867 (82) | 1894 (65) | 1907 (62) | 1909 (62) |
| classic | 16 | 6 | 1939 | 1950 | 23 | 1652 (86) | 1755 (105) | 1866 (117) | 1898 (89) | 1932 (72) | 1947 (67) | 1952 (67) |
| classic | 16 | 7 | 1950 | 1952 | 25 | 1652 (89) | 1756 (109) | 1866 (118) | 1900 (91) | 1932 (72) | 1946 (67) | 1953 (67) |
| classic | 16 | 8 | 2000 | 2000 | 0 | 1666 (87) | 1779 (109) | 1902 (124) | 1939 (96) | 1975 (74) | 1996 (69) | 1999 (69) |
| classic | 16 | 8:classicNet=0 | 1977 | 1985 | 24 | 1663 (86) | 1774 (109) | 1893 (121) | 1930 (91) | 1964 (73) | 1980 (68) | 1988 (67) |
| classic-flowers | 8 | 1 | 1065 | 1172 | 23 | 1450 (50) | 1406 (67) | 1338 (82) | 1308 (73) | 1262 (63) | 1212 (53) | 1181 (52) |
| classic-flowers | 8 | 2 | 1366 | 1414 | 26 | 1489 (55) | 1478 (74) | 1457 (89) | 1448 (80) | 1436 (68) | 1425 (60) | 1418 (57) |
| classic-flowers | 8 | 3 | 1605 | 1611 | 26 | 1518 (57) | 1533 (74) | 1552 (92) | 1562 (84) | 1576 (73) | 1596 (62) | 1608 (60) |
| classic-flowers | 8 | 4 | 1726 | 1756 | 27 | 1540 (57) | 1571 (73) | 1619 (93) | 1641 (85) | 1677 (72) | 1721 (64) | 1749 (62) |
| classic-flowers | 8 | 5 | 1857 | 1861 | 28 | 1553 (56) | 1598 (75) | 1668 (92) | 1701 (83) | 1753 (73) | 1812 (64) | 1849 (63) |
| classic-flowers | 8 | 6 | 1964 | 1973 | 28 | 1568 (57) | 1623 (78) | 1713 (97) | 1755 (89) | 1822 (78) | 1901 (69) | 1956 (67) |
| classic-flowers | 8 | 7 | 1979 | 1995 | 22 | 1569 (58) | 1630 (78) | 1724 (98) | 1768 (89) | 1837 (79) | 1920 (69) | 1977 (66) |
| classic-flowers | 8 | 8 | 2000 | 2000 | 0 | 1572 (60) | 1634 (79) | 1729 (97) | 1774 (88) | 1843 (76) | 1925 (68) | 1981 (66) |
| classic-flowers | 16 | 1 | 1074 | 1110 | 18 | 1368 (82) | 1283 (99) | 1184 (107) | 1155 (81) | 1125 (63) | 1113 (60) | 1112 (60) |
| classic-flowers | 16 | 2 | 1367 | 1396 | 20 | 1466 (91) | 1447 (109) | 1415 (121) | 1409 (92) | 1399 (71) | 1395 (65) | 1397 (69) |
| classic-flowers | 16 | 3 | 1586 | 1601 | 21 | 1534 (97) | 1557 (117) | 1580 (129) | 1588 (99) | 1594 (73) | 1601 (69) | 1601 (71) |
| classic-flowers | 16 | 4 | 1743 | 1755 | 21 | 1585 (99) | 1640 (121) | 1703 (134) | 1721 (104) | 1742 (78) | 1753 (76) | 1755 (75) |
| classic-flowers | 16 | 5 | 1865 | 1875 | 22 | 1623 (98) | 1705 (121) | 1794 (130) | 1823 (99) | 1856 (76) | 1873 (74) | 1876 (74) |
| classic-flowers | 16 | 6 | 1967 | 1958 | 23 | 1643 (98) | 1738 (122) | 1855 (136) | 1891 (105) | 1930 (84) | 1952 (78) | 1958 (78) |
| classic-flowers | 16 | 7 | 1983 | 1979 | 20 | 1650 (99) | 1751 (119) | 1872 (139) | 1908 (108) | 1949 (85) | 1974 (80) | 1982 (80) |
| classic-flowers | 16 | 8 | 2000 | 2000 | 0 | 1655 (99) | 1763 (122) | 1894 (138) | 1931 (107) | 1969 (83) | 1993 (79) | 2000 (80) |
| hong-kong | 8 | 1 | 1080 | 1213 | 30 | 1465 (56) | 1432 (76) | 1376 (95) | 1351 (88) | 1312 (76) | 1265 (68) | 1226 (65) |
| hong-kong | 8 | 2 | 1106 | 1244 | 33 | 1470 (58) | 1440 (76) | 1395 (98) | 1373 (89) | 1338 (78) | 1292 (70) | 1258 (65) |
| hong-kong | 8 | 3 | 1178 | 1316 | 35 | 1479 (60) | 1460 (78) | 1425 (98) | 1409 (91) | 1383 (79) | 1351 (68) | 1324 (63) |
| hong-kong | 8 | 4 | 1195 | 1324 | 31 | 1477 (56) | 1457 (72) | 1425 (95) | 1408 (88) | 1386 (76) | 1357 (67) | 1333 (65) |
| hong-kong | 8 | 5 | 1198 | 1352 | 33 | 1481 (58) | 1464 (76) | 1437 (96) | 1424 (88) | 1404 (79) | 1376 (69) | 1357 (66) |
| hong-kong | 8 | 6 | 1973 | 1960 | 31 | 1551 (67) | 1599 (87) | 1677 (113) | 1714 (105) | 1775 (94) | 1856 (87) | 1929 (81) |
| hong-kong | 8 | 7 | 2000 | 2000 | 0 | 1556 (65) | 1606 (87) | 1691 (112) | 1732 (106) | 1798 (95) | 1885 (87) | 1964 (78) |
| hong-kong | 8 | 8 | 2000 | 2000 | 0 | 1556 (65) | 1606 (87) | 1691 (112) | 1732 (106) | 1798 (95) | 1885 (87) | 1964 (78) |
| hong-kong | 16 | 1 | 1074 | 1153 | 23 | 1401 (95) | 1328 (116) | 1244 (130) | 1214 (104) | 1180 (83) | 1156 (75) | 1150 (74) |
| hong-kong | 16 | 2 | 1106 | 1173 | 24 | 1406 (95) | 1339 (118) | 1255 (130) | 1229 (103) | 1200 (82) | 1177 (74) | 1173 (74) |
| hong-kong | 16 | 3 | 1160 | 1230 | 26 | 1421 (98) | 1364 (125) | 1298 (140) | 1276 (109) | 1249 (85) | 1236 (80) | 1232 (77) |
| hong-kong | 16 | 4 | 1176 | 1263 | 24 | 1432 (96) | 1379 (119) | 1322 (130) | 1301 (103) | 1279 (80) | 1265 (74) | 1264 (75) |
| hong-kong | 16 | 5 | 1214 | 1278 | 24 | 1438 (97) | 1393 (116) | 1332 (131) | 1314 (104) | 1291 (82) | 1278 (74) | 1277 (75) |
| hong-kong | 16 | 6 | 1963 | 1971 | 28 | 1620 (114) | 1710 (141) | 1829 (167) | 1870 (138) | 1919 (109) | 1955 (98) | 1970 (99) |
| hong-kong | 16 | 7 | 2000 | 2000 | 0 | 1626 (117) | 1725 (146) | 1849 (172) | 1891 (140) | 1947 (108) | 1984 (99) | 1999 (100) |
| hong-kong | 16 | 8 | 2000 | 2000 | 0 | 1626 (117) | 1725 (146) | 1849 (172) | 1891 (140) | 1947 (108) | 1984 (99) | 1999 (100) |
| no-one-suit | 8 | 1 | 1070 | 1131 | 18 | 1437 (45) | 1383 (60) | 1303 (70) | 1269 (61) | 1219 (52) | 1168 (45) | 1137 (42) |
| no-one-suit | 8 | 2 | 1378 | 1410 | 21 | 1481 (52) | 1470 (66) | 1451 (83) | 1444 (73) | 1434 (62) | 1420 (53) | 1414 (52) |
| no-one-suit | 8 | 3 | 1605 | 1630 | 25 | 1520 (55) | 1539 (70) | 1563 (88) | 1576 (80) | 1593 (69) | 1613 (58) | 1628 (56) |
| no-one-suit | 8 | 4 | 1792 | 1801 | 26 | 1546 (55) | 1586 (72) | 1650 (91) | 1677 (82) | 1719 (70) | 1766 (61) | 1795 (60) |
| no-one-suit | 8 | 5 | 1936 | 1958 | 25 | 1569 (55) | 1628 (74) | 1722 (92) | 1764 (83) | 1828 (71) | 1901 (65) | 1949 (61) |
| no-one-suit | 8 | 6 | 1936 | 1958 | 25 | 1569 (55) | 1628 (74) | 1722 (92) | 1764 (83) | 1828 (71) | 1901 (65) | 1949 (61) |
| no-one-suit | 8 | 7 | 2000 | 2000 | 0 | 1575 (55) | 1640 (72) | 1743 (91) | 1789 (83) | 1858 (70) | 1939 (64) | 1988 (60) |
| no-one-suit | 8 | 8 | 2000 | 2000 | 0 | 1575 (55) | 1640 (72) | 1743 (91) | 1789 (83) | 1858 (70) | 1939 (64) | 1988 (60) |
| no-one-suit | 16 | 1 | 1074 | 1098 | 14 | 1357 (69) | 1260 (85) | 1164 (88) | 1138 (66) | 1113 (53) | 1101 (48) | 1099 (49) |
| no-one-suit | 16 | 2 | 1366 | 1381 | 16 | 1457 (81) | 1426 (98) | 1398 (104) | 1392 (79) | 1386 (62) | 1383 (60) | 1382 (57) |
| no-one-suit | 16 | 3 | 1606 | 1620 | 18 | 1540 (85) | 1565 (103) | 1593 (112) | 1602 (82) | 1614 (65) | 1618 (63) | 1620 (64) |
| no-one-suit | 16 | 4 | 1786 | 1798 | 19 | 1601 (92) | 1669 (112) | 1742 (125) | 1763 (91) | 1785 (71) | 1796 (68) | 1799 (69) |
| no-one-suit | 16 | 5 | 1931 | 1947 | 19 | 1651 (91) | 1751 (112) | 1863 (126) | 1896 (95) | 1928 (75) | 1944 (71) | 1947 (70) |
| no-one-suit | 16 | 6 | 1931 | 1947 | 19 | 1651 (91) | 1751 (112) | 1863 (126) | 1896 (95) | 1928 (75) | 1944 (71) | 1947 (70) |
| no-one-suit | 16 | 7 | 2000 | 2000 | 0 | 1663 (90) | 1772 (112) | 1904 (127) | 1941 (95) | 1977 (76) | 1998 (73) | 2000 (71) |
| no-one-suit | 16 | 8 | 2000 | 2000 | 0 | 1663 (90) | 1772 (112) | 1904 (127) | 1941 (95) | 1977 (76) | 1998 (73) | 2000 (71) |
| no-east-factor | 8 | 1 | 1075 | 1163 | 17 | 1438 (42) | 1389 (55) | 1315 (68) | 1283 (59) | 1239 (48) | 1192 (41) | 1168 (41) |
| no-east-factor | 8 | 2 | 1375 | 1442 | 21 | 1490 (51) | 1482 (65) | 1469 (80) | 1464 (70) | 1457 (59) | 1449 (52) | 1443 (50) |
| no-east-factor | 8 | 3 | 1569 | 1633 | 21 | 1522 (52) | 1542 (68) | 1567 (81) | 1581 (72) | 1601 (58) | 1620 (54) | 1631 (52) |
| no-east-factor | 8 | 4 | 1735 | 1805 | 23 | 1551 (54) | 1592 (68) | 1655 (84) | 1685 (74) | 1730 (64) | 1775 (55) | 1800 (54) |
| no-east-factor | 8 | 5 | 1858 | 1925 | 24 | 1568 (54) | 1626 (69) | 1718 (85) | 1758 (76) | 1817 (65) | 1882 (58) | 1917 (56) |
| no-east-factor | 8 | 6 | 1954 | 1947 | 23 | 1570 (56) | 1628 (72) | 1721 (90) | 1763 (80) | 1826 (68) | 1895 (60) | 1940 (60) |
| no-east-factor | 8 | 7 | 1968 | 1961 | 19 | 1575 (53) | 1636 (70) | 1733 (90) | 1776 (80) | 1840 (69) | 1911 (59) | 1953 (59) |
| no-east-factor | 8 | 8 | 2000 | 2000 | 0 | 1580 (52) | 1647 (69) | 1751 (87) | 1797 (79) | 1866 (69) | 1944 (61) | 1991 (58) |
| no-east-factor | 16 | 1 | 1074 | 1116 | 13 | 1361 (63) | 1272 (79) | 1175 (84) | 1150 (62) | 1129 (48) | 1119 (47) | 1116 (45) |
| no-east-factor | 16 | 2 | 1377 | 1392 | 15 | 1461 (77) | 1434 (89) | 1410 (97) | 1404 (73) | 1397 (58) | 1392 (54) | 1393 (55) |
| no-east-factor | 16 | 3 | 1575 | 1617 | 17 | 1544 (83) | 1567 (99) | 1595 (107) | 1604 (80) | 1614 (62) | 1619 (58) | 1617 (60) |
| no-east-factor | 16 | 4 | 1727 | 1760 | 17 | 1593 (84) | 1650 (105) | 1716 (110) | 1733 (82) | 1751 (63) | 1760 (62) | 1760 (63) |
| no-east-factor | 16 | 5 | 1862 | 1890 | 18 | 1637 (83) | 1726 (103) | 1822 (112) | 1849 (83) | 1875 (66) | 1890 (62) | 1888 (61) |
| no-east-factor | 16 | 6 | 1952 | 1963 | 19 | 1657 (89) | 1758 (110) | 1876 (124) | 1912 (91) | 1945 (72) | 1958 (69) | 1964 (69) |
| no-east-factor | 16 | 7 | 1985 | 1978 | 18 | 1659 (90) | 1767 (112) | 1887 (123) | 1923 (95) | 1958 (73) | 1977 (70) | 1980 (70) |
| no-east-factor | 16 | 8 | 2000 | 2000 | 0 | 1671 (85) | 1785 (110) | 1911 (123) | 1945 (92) | 1979 (72) | 1998 (67) | 2002 (68) |
| no-calling | 8 | 1 | 1082 | 1263 | 39 | 1472 (65) | 1445 (88) | 1405 (113) | 1386 (105) | 1356 (97) | 1316 (83) | 1279 (77) |
| no-calling | 8 | 2 | 1248 | 1382 | 39 | 1484 (64) | 1470 (86) | 1451 (108) | 1443 (102) | 1429 (92) | 1408 (80) | 1395 (77) |
| no-calling | 8 | 3 | 1424 | 1581 | 41 | 1508 (66) | 1516 (88) | 1528 (115) | 1535 (109) | 1547 (98) | 1561 (87) | 1575 (82) |
| no-calling | 8 | 4 | 1571 | 1738 | 44 | 1526 (68) | 1547 (92) | 1586 (116) | 1605 (110) | 1640 (98) | 1683 (88) | 1719 (84) |
| no-calling | 8 | 5 | 1735 | 1905 | 46 | 1541 (66) | 1580 (88) | 1648 (116) | 1679 (109) | 1734 (100) | 1807 (89) | 1872 (85) |
| no-calling | 8 | 6 | 1910 | 1905 | 44 | 1542 (66) | 1579 (89) | 1642 (117) | 1674 (108) | 1729 (100) | 1802 (91) | 1871 (87) |
| no-calling | 8 | 7 | 1953 | 1935 | 34 | 1546 (66) | 1586 (88) | 1652 (116) | 1686 (107) | 1742 (98) | 1821 (90) | 1898 (86) |
| no-calling | 8 | 8 | 2000 | 2000 | 0 | 1553 (65) | 1598 (88) | 1676 (115) | 1716 (108) | 1782 (98) | 1871 (91) | 1956 (89) |
| no-calling | 16 | 1 | 1074 | 1174 | 29 | 1418 (111) | 1352 (133) | 1265 (156) | 1236 (127) | 1202 (101) | 1179 (92) | 1176 (89) |
| no-calling | 16 | 2 | 1248 | 1319 | 31 | 1450 (112) | 1415 (140) | 1368 (155) | 1355 (125) | 1336 (102) | 1321 (92) | 1319 (88) |
| no-calling | 16 | 3 | 1433 | 1501 | 32 | 1498 (114) | 1494 (145) | 1496 (163) | 1497 (133) | 1502 (107) | 1500 (93) | 1500 (94) |
| no-calling | 16 | 4 | 1588 | 1682 | 33 | 1546 (118) | 1577 (147) | 1621 (167) | 1641 (138) | 1662 (107) | 1678 (99) | 1683 (98) |
| no-calling | 16 | 5 | 1748 | 1815 | 33 | 1572 (114) | 1629 (143) | 1709 (166) | 1741 (137) | 1778 (108) | 1807 (99) | 1814 (97) |
| no-calling | 16 | 6 | 1927 | 1909 | 37 | 1600 (121) | 1670 (150) | 1770 (178) | 1809 (147) | 1853 (119) | 1894 (108) | 1907 (103) |
| no-calling | 16 | 7 | 1939 | 1953 | 31 | 1610 (121) | 1692 (151) | 1794 (180) | 1839 (150) | 1894 (119) | 1938 (108) | 1955 (105) |
| no-calling | 16 | 8 | 2000 | 2000 | 0 | 1621 (118) | 1714 (148) | 1827 (170) | 1876 (141) | 1937 (118) | 1987 (103) | 2001 (105) |

### Convergence: the settled ratings, the cap and the changes

| rules | hands | like | settled bias | settled sd | mean within 100 from match | within 50 from | histories within 100 at 40, % | at 160, % | pairs at the cap, matches 1..20, % | 161..320, % | change, 1..20: median / 95% | 161..320 |
|-------|-------|------|--------------|------------|----------------------------|----------------|-------------------------------|-----------|------------------------------------|-------------|-----------------------------|----------|
| classic | 8 | 1 | +98 | 42 | 219 | never | 3 | 38 | 23.9 | 22.9 | 17 / 42 | 4 / 12 |
| classic | 8 | 2 | +98 | 48 | 137 | never | 45 | 51 | 24.6 | 24.5 | 18 / 46 | 5 / 14 |
| classic | 8 | 3 | +75 | 51 | 1 | 5 | 82 | 75 | 26.3 | 25.3 | 19 / 50 | 6 / 15 |
| classic | 8 | 4 | +53 | 55 | 17 | 40 | 74 | 87 | 28.4 | 26.2 | 19 / 50 | 6 / 15 |
| classic | 8 | 5 | +51 | 55 | 39 | 70 | 52 | 90 | 29.9 | 26.1 | 21 / 50 | 6 / 15 |
| classic | 8 | 6 | +21 | 59 | 65 | 103 | 30 | 91 | 32.9 | 29.8 | 21 / 50 | 6 / 15 |
| classic | 8 | 7 | +4 | 57 | 75 | 121 | 24 | 89 | 33.2 | 30.0 | 21 / 50 | 6 / 15 |
| classic | 8 | 8 | -27 | 59 | 107 | 173 | 10 | 78 | 33.9 | 29.7 | 21 / 50 | 6 / 15 |
| classic | 8 | 8:classicNet=0 | +5 | 58 | 81 | 128 | 18 | 88 | 34.0 | 29.9 | 21 / 50 | 7 / 15 |
| classic | 16 | 1 | +34 | 48 | 20 | 70 | 67 | 91 | 16.4 | 14.5 | 30 / 77 | 7 / 22 |
| classic | 16 | 2 | +46 | 55 | 6 | 73 | 71 | 84 | 14.8 | 14.5 | 30 / 81 | 9 / 24 |
| classic | 16 | 3 | +46 | 58 | 1 | 4 | 75 | 83 | 15.5 | 15.0 | 31 / 86 | 9 / 25 |
| classic | 16 | 4 | +59 | 62 | 7 | 11 | 76 | 75 | 17.0 | 15.5 | 34 / 93 | 10 / 26 |
| classic | 16 | 5 | +29 | 62 | 13 | 19 | 77 | 86 | 17.3 | 14.9 | 36 / 96 | 10 / 27 |
| classic | 16 | 6 | +11 | 66 | 17 | 33 | 68 | 86 | 21.2 | 19.3 | 36 / 100 | 11 / 29 |
| classic | 16 | 7 | +1 | 68 | 18 | 40 | 64 | 87 | 22.1 | 19.9 | 37 / 100 | 11 / 29 |
| classic | 16 | 8 | -2 | 69 | 20 | 48 | 60 | 86 | 23.1 | 20.5 | 38 / 100 | 11 / 30 |
| classic | 16 | 8:classicNet=0 | +8 | 68 | 19 | 38 | 66 | 86 | 21.6 | 18.6 | 37 / 100 | 11 / 29 |
| classic-flowers | 8 | 1 | +127 | 52 | never | never | 2 | 18 | 33.6 | 33.4 | 20 / 49 | 5 / 15 |
| classic-flowers | 8 | 2 | +54 | 58 | 16 | never | 58 | 75 | 34.9 | 35.0 | 20 / 50 | 6 / 15 |
| classic-flowers | 8 | 3 | -2 | 60 | 2 | 27 | 70 | 89 | 36.8 | 36.3 | 21 / 50 | 6 / 15 |
| classic-flowers | 8 | 4 | +12 | 63 | 27 | 80 | 54 | 87 | 37.2 | 36.4 | 22 / 50 | 7 / 15 |
| classic-flowers | 8 | 5 | -23 | 64 | 84 | 153 | 25 | 79 | 38.6 | 36.5 | 22 / 50 | 7 / 15 |
| classic-flowers | 8 | 6 | -29 | 69 | 116 | 181 | 11 | 70 | 41.7 | 39.3 | 24 / 50 | 7 / 15 |
| classic-flowers | 8 | 7 | -23 | 68 | 114 | 174 | 11 | 71 | 42.6 | 39.4 | 24 / 50 | 7 / 15 |
| classic-flowers | 8 | 8 | -41 | 68 | 130 | 205 | 8 | 63 | 41.6 | 38.7 | 24 / 50 | 7 / 15 |
| classic-flowers | 16 | 1 | +37 | 60 | 27 | 82 | 58 | 83 | 22.0 | 20.7 | 35 / 86 | 9 / 25 |
| classic-flowers | 16 | 2 | +29 | 67 | 5 | 20 | 68 | 85 | 22.6 | 22.4 | 37 / 91 | 11 / 27 |
| classic-flowers | 16 | 3 | +16 | 72 | 1 | 6 | 69 | 84 | 24.5 | 23.8 | 39 / 97 | 12 / 29 |
| classic-flowers | 16 | 4 | +10 | 75 | 11 | 18 | 65 | 82 | 25.8 | 24.6 | 41 / 100 | 12 / 30 |
| classic-flowers | 16 | 5 | +8 | 73 | 16 | 34 | 65 | 82 | 25.8 | 23.8 | 41 / 100 | 12 / 29 |
| classic-flowers | 16 | 6 | -10 | 78 | 27 | 65 | 53 | 79 | 28.5 | 26.3 | 43 / 100 | 13 / 30 |
| classic-flowers | 16 | 7 | -5 | 80 | 26 | 61 | 54 | 80 | 30.0 | 27.2 | 44 / 100 | 13 / 30 |
| classic-flowers | 16 | 8 | -2 | 79 | 23 | 56 | 55 | 80 | 29.6 | 26.6 | 43 / 100 | 13 / 30 |
| hong-kong | 8 | 1 | +161 | 67 | never | never | 3 | 10 | 45.7 | 45.6 | 20 / 50 | 6 / 15 |
| hong-kong | 8 | 2 | +165 | 68 | never | never | 3 | 11 | 46.9 | 47.3 | 20 / 50 | 6 / 15 |
| hong-kong | 8 | 3 | +157 | 66 | never | never | 7 | 14 | 46.8 | 47.1 | 20 / 50 | 6 / 15 |
| hong-kong | 8 | 4 | +146 | 66 | never | never | 10 | 18 | 45.0 | 45.5 | 19 / 50 | 6 / 15 |
| hong-kong | 8 | 5 | +167 | 67 | never | never | 8 | 13 | 45.9 | 45.9 | 20 / 50 | 6 / 15 |
| hong-kong | 8 | 6 | -73 | 86 | 184 | 291 | 6 | 41 | 54.4 | 52.8 | 26 / 50 | 8 / 15 |
| hong-kong | 8 | 7 | -68 | 87 | 179 | 275 | 6 | 43 | 54.2 | 52.1 | 27 / 50 | 8 / 15 |
| hong-kong | 8 | 8 | -68 | 87 | 179 | 275 | 6 | 43 | 54.2 | 52.1 | 27 / 50 | 8 / 15 |
| hong-kong | 16 | 1 | +80 | 75 | 91 | never | 33 | 58 | 33.4 | 33.2 | 37 / 99 | 11 / 29 |
| hong-kong | 16 | 2 | +69 | 74 | 69 | never | 38 | 63 | 33.8 | 33.2 | 38 / 97 | 11 / 28 |
| hong-kong | 16 | 3 | +72 | 79 | 63 | never | 41 | 61 | 34.9 | 35.2 | 38 / 100 | 11 / 30 |
| hong-kong | 16 | 4 | +89 | 75 | 93 | never | 39 | 55 | 33.3 | 33.1 | 36 / 98 | 11 / 29 |
| hong-kong | 16 | 5 | +63 | 75 | 41 | never | 48 | 68 | 33.1 | 33.1 | 37 / 98 | 11 / 29 |
| hong-kong | 16 | 6 | +6 | 99 | 36 | 73 | 45 | 69 | 44.1 | 42.3 | 50 / 100 | 15 / 30 |
| hong-kong | 16 | 7 | -3 | 98 | 45 | 82 | 42 | 70 | 44.0 | 41.8 | 52 / 100 | 15 / 30 |
| hong-kong | 16 | 8 | -3 | 98 | 45 | 82 | 42 | 70 | 44.0 | 41.8 | 52 / 100 | 15 / 30 |
| no-one-suit | 8 | 1 | +78 | 44 | 155 | never | 4 | 52 | 27.0 | 25.3 | 20 / 43 | 5 / 13 |
| no-one-suit | 8 | 2 | +38 | 51 | 6 | 105 | 66 | 86 | 28.7 | 28.6 | 20 / 47 | 6 / 14 |
| no-one-suit | 8 | 3 | +16 | 57 | 2 | 17 | 76 | 92 | 31.7 | 31.1 | 21 / 50 | 6 / 15 |
| no-one-suit | 8 | 4 | -8 | 61 | 52 | 111 | 43 | 87 | 34.1 | 32.8 | 22 / 50 | 7 / 15 |
| no-one-suit | 8 | 5 | -6 | 63 | 86 | 137 | 20 | 82 | 36.2 | 33.6 | 23 / 50 | 7 / 15 |
| no-one-suit | 8 | 6 | -6 | 63 | 86 | 137 | 20 | 82 | 36.2 | 33.6 | 23 / 50 | 7 / 15 |
| no-one-suit | 8 | 7 | -31 | 64 | 113 | 181 | 9 | 72 | 36.9 | 33.5 | 22 / 50 | 7 / 15 |
| no-one-suit | 8 | 8 | -31 | 64 | 113 | 181 | 9 | 72 | 36.9 | 33.5 | 22 / 50 | 7 / 15 |
| no-one-suit | 16 | 1 | +25 | 49 | 19 | 57 | 70 | 92 | 15.4 | 13.6 | 32 / 77 | 8 / 22 |
| no-one-suit | 16 | 2 | +16 | 58 | 4 | 14 | 77 | 89 | 16.4 | 16.2 | 32 / 83 | 9 / 25 |
| no-one-suit | 16 | 3 | +14 | 63 | 1 | 9 | 77 | 89 | 17.9 | 17.6 | 33 / 91 | 10 / 27 |
| no-one-suit | 16 | 4 | +11 | 68 | 12 | 19 | 70 | 86 | 20.9 | 19.8 | 38 / 99 | 11 / 29 |
| no-one-suit | 16 | 5 | +17 | 70 | 16 | 30 | 68 | 84 | 23.0 | 19.9 | 41 / 100 | 12 / 29 |
| no-one-suit | 16 | 6 | +17 | 70 | 16 | 30 | 68 | 84 | 23.0 | 19.9 | 41 / 100 | 12 / 29 |
| no-one-suit | 16 | 7 | -1 | 71 | 20 | 46 | 62 | 84 | 23.5 | 20.6 | 40 / 100 | 12 / 30 |
| no-one-suit | 16 | 8 | -1 | 71 | 20 | 46 | 62 | 84 | 23.5 | 20.6 | 40 / 100 | 12 / 30 |
| no-east-factor | 8 | 1 | +101 | 42 | 238 | never | 3 | 35 | 23.6 | 22.2 | 18 / 42 | 4 / 12 |
| no-east-factor | 8 | 2 | +71 | 50 | 15 | never | 57 | 69 | 24.9 | 25.1 | 18 / 47 | 5 / 14 |
| no-east-factor | 8 | 3 | +58 | 51 | 1 | 5 | 82 | 82 | 27.1 | 26.4 | 19 / 49 | 6 / 14 |
| no-east-factor | 8 | 4 | +56 | 55 | 17 | 40 | 72 | 86 | 28.9 | 27.1 | 21 / 50 | 6 / 15 |
| no-east-factor | 8 | 5 | +46 | 57 | 41 | 73 | 49 | 88 | 31.7 | 28.1 | 22 / 50 | 7 / 15 |
| no-east-factor | 8 | 6 | -31 | 61 | 104 | 177 | 13 | 75 | 34.2 | 31.2 | 22 / 50 | 7 / 15 |
| no-east-factor | 8 | 7 | -30 | 60 | 105 | 171 | 12 | 76 | 33.8 | 31.0 | 21 / 50 | 7 / 15 |
| no-east-factor | 8 | 8 | -28 | 61 | 108 | 171 | 10 | 77 | 34.5 | 31.5 | 22 / 50 | 7 / 15 |
| no-east-factor | 16 | 1 | +43 | 47 | 22 | 107 | 65 | 88 | 13.9 | 12.2 | 29 / 73 | 7 / 21 |
| no-east-factor | 16 | 2 | +15 | 54 | 3 | 13 | 79 | 93 | 14.0 | 14.0 | 29 / 80 | 9 / 24 |
| no-east-factor | 16 | 3 | +43 | 58 | 1 | 3 | 77 | 83 | 15.1 | 14.6 | 32 / 87 | 10 / 25 |
| no-east-factor | 16 | 4 | +32 | 61 | 8 | 14 | 78 | 84 | 16.4 | 15.2 | 34 / 92 | 10 / 26 |
| no-east-factor | 16 | 5 | +28 | 61 | 13 | 19 | 76 | 86 | 17.6 | 14.9 | 35 / 95 | 10 / 27 |
| no-east-factor | 16 | 6 | +10 | 68 | 18 | 34 | 67 | 85 | 21.4 | 18.5 | 38 / 100 | 11 / 29 |
| no-east-factor | 16 | 7 | -7 | 71 | 20 | 50 | 60 | 84 | 22.4 | 19.9 | 39 / 100 | 12 / 30 |
| no-east-factor | 16 | 8 | +1 | 68 | 19 | 46 | 63 | 86 | 21.6 | 18.3 | 38 / 100 | 11 / 29 |
| no-calling | 8 | 1 | +213 | 81 | never | never | 3 | 5 | 52.9 | 53.0 | 26 / 50 | 7 / 15 |
| no-calling | 8 | 2 | +151 | 79 | never | never | 17 | 22 | 52.6 | 52.9 | 25 / 50 | 7 / 15 |
| no-calling | 8 | 3 | +145 | 83 | 1 | never | 45 | 34 | 55.1 | 55.0 | 26 / 50 | 8 / 15 |
| no-calling | 8 | 4 | +134 | 85 | 1 | 4 | 63 | 44 | 55.5 | 55.0 | 26 / 50 | 8 / 15 |
| no-calling | 8 | 5 | +110 | 88 | 18 | 44 | 57 | 59 | 56.8 | 55.2 | 27 / 50 | 8 / 15 |
| no-calling | 8 | 6 | -68 | 91 | 172 | 285 | 11 | 46 | 58.1 | 56.7 | 26 / 50 | 8 / 15 |
| no-calling | 8 | 7 | -88 | 89 | 211 | never | 6 | 36 | 57.6 | 56.5 | 26 / 50 | 8 / 15 |
| no-calling | 8 | 8 | -80 | 91 | 199 | 305 | 5 | 37 | 57.2 | 56.0 | 27 / 50 | 8 / 15 |
| no-calling | 16 | 1 | +102 | 88 | 232 | never | 30 | 46 | 42.2 | 41.9 | 47 / 100 | 13 / 30 |
| no-calling | 16 | 2 | +72 | 90 | 52 | never | 43 | 58 | 42.1 | 41.9 | 45 / 100 | 13 / 30 |
| no-calling | 16 | 3 | +70 | 94 | 1 | never | 50 | 60 | 43.7 | 43.3 | 46 / 100 | 14 / 30 |
| no-calling | 16 | 4 | +94 | 96 | 1 | 4 | 52 | 51 | 44.4 | 43.4 | 48 / 100 | 14 / 30 |
| no-calling | 16 | 5 | +65 | 98 | 12 | 19 | 56 | 62 | 44.7 | 43.4 | 48 / 100 | 15 / 30 |
| no-calling | 16 | 6 | -25 | 103 | 54 | 113 | 37 | 62 | 48.3 | 47.3 | 51 / 100 | 16 / 30 |
| no-calling | 16 | 7 | +9 | 106 | 40 | 75 | 42 | 65 | 47.7 | 46.5 | 52 / 100 | 16 / 30 |
| no-calling | 16 | 8 | -6 | 103 | 53 | 95 | 38 | 67 | 47.1 | 45.4 | 51 / 100 | 16 / 30 |

### Mixed tables, classic

classic, 8 hands: the fixed point less the account's number, +- (of the difference of the two numbers)

| like \ three computers of | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|----|----|----|----|----|----|----|----|----|
| 1 | -0 +-0 (-) | -50 +-27 (+18%) | +22 +-28 (-4%) | +112 +-28 (-17%) | +184 +-29 (-23%) | +96 +-34 (-11%) | +54 +-34 (-6%) | +86 +-23 (-9%) |
| 2 | +196 +-33 (+69%) | -0 +-0 (-) | +9 +-29 (-4%) | +61 +-29 (-17%) | +118 +-30 (-23%) | +72 +-35 (-13%) | +61 +-36 (-11%) | +97 +-26 (-15%) |
| 3 | +299 +-34 (+61%) | +31 +-31 (+15%) | -0 +-0 (-) | +38 +-30 (-24%) | +68 +-32 (-23%) | +60 +-36 (-17%) | +54 +-37 (-15%) | +83 +-27 (-20%) |
| 4 | +314 +-35 (+48%) | +46 +-33 (+12%) | -15 +-32 (-9%) | +0 +-0 (-) | +25 +-32 (-18%) | +37 +-37 (-20%) | +67 +-39 (-35%) | +68 +-29 (-26%) |
| 5 | +340 +-37 (+43%) | +27 +-35 (+5%) | -16 +-34 (-5%) | -23 +-33 (-17%) | +0 +-0 (-) | +34 +-38 (-) | +27 +-40 (-) | +72 +-32 (-55%) |
| 6 | +438 +-46 (+52%) | +54 +-40 (+10%) | -19 +-38 (-6%) | -34 +-37 (-18%) | -16 +-38 (-) | -0 +-0 (-) | +13 +-41 (-) | +46 +-37 (-) |
| 7 | +461 +-47 (+54%) | +80 +-41 (+14%) | +7 +-38 (+2%) | +1 +-39 (+0%) | +5 +-39 (-) | -32 +-41 (-) | +0 +-0 (-) | +28 +-38 (-) |
| 8 | +480 +-40 (+52%) | +78 +-34 (+12%) | -9 +-31 (-2%) | -50 +-29 (-19%) | -59 +-30 (-46%) | -36 +-34 (-) | +7 +-36 (-) | +0 +-0 (-) |

classic, 16 hands: the fixed point less the account's number, +- (of the difference of the two numbers)

| like \ three computers of | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|----|----|----|----|----|----|----|----|----|
| 1 | +0 +-0 (-) | -52 +-21 (+18%) | +11 +-20 (-2%) | +91 +-20 (-14%) | +200 +-22 (-25%) | +48 +-26 (-5%) | +34 +-27 (-4%) | +32 +-19 (-3%) |
| 2 | +208 +-25 (+71%) | -0 +-0 (-) | +4 +-22 (-2%) | +47 +-22 (-13%) | +110 +-23 (-22%) | +32 +-28 (-6%) | +26 +-28 (-4%) | +46 +-20 (-7%) |
| 3 | +310 +-25 (+62%) | +20 +-23 (+10%) | +0 +-0 (-) | +12 +-23 (-8%) | +68 +-24 (-22%) | +24 +-28 (-7%) | +26 +-29 (-7%) | +46 +-21 (-11%) |
| 4 | +345 +-27 (+53%) | +41 +-24 (+12%) | -4 +-24 (-3%) | -0 +-0 (-) | +48 +-25 (-31%) | +36 +-29 (-17%) | +38 +-30 (-17%) | +59 +-23 (-21%) |
| 5 | +355 +-28 (+44%) | +27 +-26 (+5%) | -21 +-26 (-7%) | -44 +-25 (-29%) | -0 +-0 (-) | +1 +-30 (-) | +6 +-31 (-) | +30 +-26 (-25%) |
| 6 | +513 +-37 (+59%) | +110 +-32 (+19%) | +5 +-30 (+1%) | -20 +-30 (-9%) | +8 +-30 (-) | +0 +-0 (-) | +8 +-34 (-) | +12 +-30 (-) |
| 7 | +530 +-37 (+61%) | +116 +-33 (+20%) | +19 +-31 (+5%) | -6 +-30 (-3%) | +10 +-31 (-) | -14 +-33 (-) | +0 +-0 (-) | +2 +-32 (-) |
| 8 | +563 +-32 (+61%) | +150 +-27 (+24%) | +26 +-24 (+6%) | -11 +-23 (-4%) | -10 +-24 (-8%) | +9 +-29 (-) | -9 +-30 (-) | +0 +-0 (-) |

| rules | hands | like | computers | number | their mean number | fixed point | miss | +- | of the difference |
|-------|-------|------|-----------|--------|-------------------|-------------|------|----|-------------------|
| classic | 8 | 3 | 1,5,8 | 1575 | 1651 | 1597 | +22 | 29 | - |
| classic | 8 | 3 | 3,5,7 | 1575 | 1792 | 1617 | +41 | 33 | -19% |
| classic | 8 | 3 | 1,1,8 | 1575 | 1389 | 1664 | +89 | 32 | +48% |
| classic | 8 | 6 | 1,5,8 | 1920 | 1651 | 1929 | +9 | 38 | +3% |
| classic | 8 | 6 | 3,5,7 | 1920 | 1792 | 1922 | +2 | 40 | +1% |
| classic | 8 | 6 | 1,1,8 | 1920 | 1389 | 2056 | +135 | 39 | +25% |
| classic | 16 | 3 | 1,5,8 | 1577 | 1651 | 1567 | -10 | 22 | - |
| classic | 16 | 3 | 3,5,7 | 1577 | 1802 | 1613 | +36 | 25 | -16% |
| classic | 16 | 3 | 1,1,8 | 1577 | 1383 | 1645 | +68 | 23 | +35% |
| classic | 16 | 6 | 1,5,8 | 1939 | 1651 | 1965 | +27 | 30 | +9% |
| classic | 16 | 6 | 3,5,7 | 1939 | 1802 | 1946 | +8 | 31 | +6% |
| classic | 16 | 6 | 1,1,8 | 1939 | 1383 | 2112 | +173 | 32 | +31% |

### Mixed tables, the other presets

| rules | hands | like | computers | number | their mean number | fixed point | miss | +- | of the difference |
|-------|-------|------|-----------|--------|-------------------|-------------|------|----|-------------------|
| classic-flowers | 16 | 1 | 1,1,1 | 1074 | 1074 | 1074 | +0 | 0 | - |
| classic-flowers | 16 | 1 | 5,5,5 | 1074 | 1865 | 1213 | +139 | 26 | -18% |
| classic-flowers | 16 | 3 | 1,1,1 | 1586 | 1074 | 2000 | +414 | 35 | +81% |
| classic-flowers | 16 | 3 | 5,5,5 | 1586 | 1865 | 1619 | +32 | 28 | -12% |
| classic-flowers | 16 | 5 | 1,1,1 | 1865 | 1074 | 2341 | +476 | 35 | +60% |
| classic-flowers | 16 | 5 | 5,5,5 | 1865 | 1865 | 1865 | -0 | 0 | - |
| classic-flowers | 16 | 8 | 1,1,1 | 2000 | 1074 | 2629 | +629 | 36 | +68% |
| classic-flowers | 16 | 8 | 5,5,5 | 2000 | 1865 | 2001 | +1 | 27 | +1% |
| hong-kong | 16 | 1 | 1,1,1 | 1074 | 1074 | 1074 | +0 | 0 | - |
| hong-kong | 16 | 1 | 5,5,5 | 1074 | 1214 | 1095 | +21 | 32 | -15% |
| hong-kong | 16 | 3 | 1,1,1 | 1160 | 1074 | 1159 | -2 | 32 | - |
| hong-kong | 16 | 3 | 5,5,5 | 1160 | 1214 | 1163 | +2 | 32 | - |
| hong-kong | 16 | 5 | 1,1,1 | 1214 | 1074 | 1183 | -30 | 33 | -22% |
| hong-kong | 16 | 5 | 5,5,5 | 1214 | 1214 | 1214 | +0 | 0 | - |
| hong-kong | 16 | 8 | 1,1,1 | 2000 | 1074 | 2208 | +208 | 38 | +22% |
| hong-kong | 16 | 8 | 5,5,5 | 2000 | 1214 | 2130 | +130 | 39 | +17% |
| no-one-suit | 16 | 1 | 1,1,1 | 1074 | 1074 | 1074 | +0 | 0 | - |
| no-one-suit | 16 | 1 | 5,5,5 | 1074 | 1931 | 1096 | +22 | 22 | -3% |
| no-one-suit | 16 | 3 | 1,1,1 | 1606 | 1074 | 2206 | +600 | 31 | +113% |
| no-one-suit | 16 | 3 | 5,5,5 | 1606 | 1931 | 1606 | +1 | 27 | -0% |
| no-one-suit | 16 | 5 | 1,1,1 | 1931 | 1074 | 2684 | +753 | 33 | +88% |
| no-one-suit | 16 | 5 | 5,5,5 | 1931 | 1931 | 1931 | -0 | 0 | - |
| no-one-suit | 16 | 8 | 1,1,1 | 2000 | 1074 | 2704 | +704 | 31 | +76% |
| no-one-suit | 16 | 8 | 5,5,5 | 2000 | 1931 | 1980 | -20 | 24 | - |
| no-east-factor | 16 | 1 | 1,1,1 | 1074 | 1074 | 1074 | +0 | 0 | - |
| no-east-factor | 16 | 1 | 5,5,5 | 1074 | 1862 | 1196 | +122 | 20 | -15% |
| no-east-factor | 16 | 3 | 1,1,1 | 1575 | 1074 | 1923 | +347 | 25 | +69% |
| no-east-factor | 16 | 3 | 5,5,5 | 1575 | 1862 | 1609 | +33 | 23 | -12% |
| no-east-factor | 16 | 5 | 1,1,1 | 1862 | 1074 | 2250 | +388 | 25 | +49% |
| no-east-factor | 16 | 5 | 5,5,5 | 1862 | 1862 | 1862 | -0 | 0 | - |
| no-east-factor | 16 | 8 | 1,1,1 | 2000 | 1074 | 2517 | +517 | 29 | +56% |
| no-east-factor | 16 | 8 | 5,5,5 | 2000 | 1862 | 1987 | -13 | 22 | -10% |
| no-calling | 16 | 1 | 1,1,1 | 1074 | 1074 | 1074 | +0 | 0 | - |
| no-calling | 16 | 1 | 5,5,5 | 1074 | 1748 | 1166 | +92 | 44 | -14% |
| no-calling | 16 | 3 | 1,1,1 | 1433 | 1074 | 1445 | +12 | 47 | +3% |
| no-calling | 16 | 3 | 5,5,5 | 1433 | 1748 | 1461 | +29 | 44 | -9% |
| no-calling | 16 | 5 | 1,1,1 | 1748 | 1074 | 1769 | +21 | 47 | +3% |
| no-calling | 16 | 5 | 5,5,5 | 1748 | 1748 | 1748 | +0 | 0 | - |
| no-calling | 16 | 8 | 1,1,1 | 2000 | 1074 | 2017 | +17 | 47 | +2% |
| no-calling | 16 | 8 | 5,5,5 | 2000 | 1748 | 1946 | -54 | 42 | -21% |

### Farming

| rules | hands | like | most above its number | at computers | of the difference | most below | at computers | of the difference |
|-------|-------|------|-----------------------|--------------|-------------------|------------|--------------|-------------------|
| classic | 8 | 1 | +184 | 5,5,5 | -23% | -50 | 2,2,2 | +18% |
| classic | 8 | 2 | +196 | 1,1,1 | +69% | -0 | 2,2,2 | - |
| classic | 8 | 3 | +299 | 1,1,1 | +61% | -0 | 3,3,3 | - |
| classic | 8 | 4 | +314 | 1,1,1 | +48% | -15 | 3,3,3 | -9% |
| classic | 8 | 5 | +340 | 1,1,1 | +43% | -23 | 4,4,4 | -17% |
| classic | 8 | 6 | +438 | 1,1,1 | +52% | -34 | 4,4,4 | -18% |
| classic | 8 | 7 | +461 | 1,1,1 | +54% | -32 | 6,6,6 | - |
| classic | 8 | 8 | +480 | 1,1,1 | +52% | -59 | 5,5,5 | -46% |
| classic | 16 | 1 | +200 | 5,5,5 | -25% | -52 | 2,2,2 | +18% |
| classic | 16 | 2 | +208 | 1,1,1 | +71% | -0 | 2,2,2 | - |
| classic | 16 | 3 | +310 | 1,1,1 | +62% | -10 | 1,5,8 | - |
| classic | 16 | 4 | +345 | 1,1,1 | +53% | -4 | 3,3,3 | -3% |
| classic | 16 | 5 | +355 | 1,1,1 | +44% | -44 | 4,4,4 | -29% |
| classic | 16 | 6 | +513 | 1,1,1 | +59% | -20 | 4,4,4 | -9% |
| classic | 16 | 7 | +530 | 1,1,1 | +61% | -14 | 6,6,6 | - |
| classic | 16 | 8 | +563 | 1,1,1 | +61% | -11 | 4,4,4 | -4% |
| classic-flowers | 16 | 1 | +139 | 5,5,5 | -18% | +0 | 1,1,1 | - |
| classic-flowers | 16 | 3 | +414 | 1,1,1 | +81% | +32 | 5,5,5 | -12% |
| classic-flowers | 16 | 5 | +476 | 1,1,1 | +60% | -0 | 5,5,5 | - |
| classic-flowers | 16 | 8 | +629 | 1,1,1 | +68% | +1 | 5,5,5 | +1% |
| hong-kong | 16 | 1 | +21 | 5,5,5 | -15% | +0 | 1,1,1 | - |
| hong-kong | 16 | 3 | +2 | 5,5,5 | - | -2 | 1,1,1 | - |
| hong-kong | 16 | 5 | +0 | 5,5,5 | - | -30 | 1,1,1 | -22% |
| hong-kong | 16 | 8 | +208 | 1,1,1 | +22% | +130 | 5,5,5 | +17% |
| no-one-suit | 16 | 1 | +22 | 5,5,5 | -3% | +0 | 1,1,1 | - |
| no-one-suit | 16 | 3 | +600 | 1,1,1 | +113% | +1 | 5,5,5 | -0% |
| no-one-suit | 16 | 5 | +753 | 1,1,1 | +88% | -0 | 5,5,5 | - |
| no-one-suit | 16 | 8 | +704 | 1,1,1 | +76% | -20 | 5,5,5 | - |
| no-east-factor | 16 | 1 | +122 | 5,5,5 | -15% | +0 | 1,1,1 | - |
| no-east-factor | 16 | 3 | +347 | 1,1,1 | +69% | +33 | 5,5,5 | -12% |
| no-east-factor | 16 | 5 | +388 | 1,1,1 | +49% | -0 | 5,5,5 | - |
| no-east-factor | 16 | 8 | +517 | 1,1,1 | +56% | -13 | 5,5,5 | -10% |
| no-calling | 16 | 1 | +92 | 5,5,5 | -14% | +0 | 1,1,1 | - |
| no-calling | 16 | 3 | +29 | 5,5,5 | -9% | +12 | 1,1,1 | +3% |
| no-calling | 16 | 5 | +21 | 1,1,1 | +3% | +0 | 5,5,5 | - |
| no-calling | 16 | 8 | +17 | 1,1,1 | +2% | -54 | 5,5,5 | -21% |

### Mixed tables off by more than 20 percent

| rules | hands | tables with a difference of a level or more | off by more than 20% | lowest miss of those, % | highest |
|-------|-------|---------------------------------------------|----------------------|-------------------------|---------|
| classic | 8 | 51 | 18 | -55 | +69 |
| classic | 16 | 51 | 17 | -31 | +71 |
| classic-flowers | 16 | 6 | 3 | -18 | +81 |
| hong-kong | 16 | 4 | 2 | -22 | +22 |
| no-one-suit | 16 | 5 | 3 | -3 | +113 |
| no-east-factor | 16 | 6 | 3 | -15 | +69 |
| no-calling | 16 | 6 | 1 | -21 | +3 |

### Four accounts

The four rotations keep the order round the table, so two accounts of one level differ by who sits before and after each of them (a chow is claimed from the previous seat only).

| hands | table | like | number less the table's mean number | margin at this table | +- | 75 margin / U | settled rating less the table's mean | sd | of 75 margin / U | of the numbers |
|-------|-------|------|-------------------------------------|----------------------|----|---------------|--------------------------------------|----|------------------|----------------|
| 8 | 1,3,5,8 | 1 | -549 | -53.72 | 1.38 | -504 | -457 | 33 | 91% | 83% |
| 8 | 1,3,5,8 | 3 | -57 | -12.81 | 1.98 | -120 | -98 | 45 | 81% | - |
| 8 | 1,3,5,8 | 5 | +238 | +19.48 | 2.11 | +183 | +197 | 48 | 108% | 83% |
| 8 | 1,3,5,8 | 8 | +368 | +47.04 | 2.66 | +441 | +358 | 55 | 81% | 97% |
| 8 | 5,6,7,8 | 5 | -60 | -7.44 | 2.21 | -70 | -25 | 47 | 36% | - |
| 8 | 5,6,7,8 | 6 | -10 | -1.58 | 2.60 | -15 | -23 | 49 | - | - |
| 8 | 5,6,7,8 | 7 | -0 | +0.38 | 2.52 | +4 | -12 | 47 | - | - |
| 8 | 5,6,7,8 | 8 | +70 | +8.64 | 2.54 | +81 | +60 | 48 | 74% | - |
| 8 | 1,1,8,8 | 1 | -458 | -59.38 | 1.95 | -557 | -473 | 39 | 85% | 103% |
| 8 | 1,1,8,8 | 1 | -458 | -64.90 | 1.80 | -608 | -519 | 39 | 85% | 113% |
| 8 | 1,1,8,8 | 8 | +458 | +53.21 | 3.03 | +499 | +432 | 60 | 87% | 94% |
| 8 | 1,1,8,8 | 8 | +458 | +71.07 | 3.41 | +666 | +560 | 63 | 84% | 122% |
| 16 | 1,3,5,8 | 1 | -559 | -54.03 | 1.05 | -507 | -488 | 38 | 96% | 87% |
| 16 | 1,3,5,8 | 3 | -56 | -11.89 | 1.32 | -112 | -101 | 50 | 90% | - |
| 16 | 1,3,5,8 | 5 | +247 | +18.25 | 1.54 | +171 | +181 | 55 | 106% | 73% |
| 16 | 1,3,5,8 | 8 | +367 | +47.67 | 1.94 | +447 | +408 | 66 | 91% | 111% |
| 16 | 5,6,7,8 | 5 | -63 | -7.14 | 1.58 | -67 | -45 | 54 | 67% | - |
| 16 | 5,6,7,8 | 6 | -3 | -3.65 | 1.71 | -34 | -33 | 56 | - | - |
| 16 | 5,6,7,8 | 7 | +8 | +1.92 | 1.85 | +18 | +6 | 58 | - | - |
| 16 | 5,6,7,8 | 8 | +58 | +8.86 | 1.89 | +83 | +72 | 59 | 86% | - |
| 16 | 1,1,8,8 | 1 | -463 | -60.79 | 1.31 | -570 | -534 | 45 | 94% | 115% |
| 16 | 1,1,8,8 | 1 | -463 | -65.36 | 1.29 | -613 | -575 | 44 | 94% | 124% |
| 16 | 1,1,8,8 | 8 | +463 | +54.74 | 2.10 | +513 | +485 | 71 | 94% | 105% |
| 16 | 1,1,8,8 | 8 | +463 | +71.41 | 2.41 | +669 | +625 | 76 | 93% | 135% |

- 8 hands, 1,3,5,8: the mean rating of the table over matches 161..320 is 1500
- 8 hands, 5,6,7,8: the mean rating of the table over matches 161..320 is 1500
- 8 hands, 1,1,8,8: the mean rating of the table over matches 161..320 is 1500
- 16 hands, 1,3,5,8: the mean rating of the table over matches 161..320 is 1500
- 16 hands, 5,6,7,8: the mean rating of the table over matches 161..320 is 1500
- 16 hands, 1,1,8,8: the mean rating of the table over matches 161..320 is 1500

### The numbers of the formula, one moved at a time

| numbers | hands | like | fixed point less the number | settled bias | settled sd | mean within 100 from match | within 50 from | within 100 at 40, % | at 160, % | at the cap, 1..20, % | 161..320, % | change, 1..20: median / 95% | 161..320 |
|---------|-------|------|-----------------------------|--------------|------------|----------------------------|----------------|---------------------|-----------|----------------------|-------------|-----------------------------|----------|
| proposed: k 0.10 / 0.03, 20 matches, cap 1000 | 8 | 1 | +86 | +98 | 42 | 219 | never | 3 | 38 | 23.9 | 22.9 | 17 / 42 | 4 / 12 |
| proposed: k 0.10 / 0.03, 20 matches, cap 1000 | 8 | 3 | +83 | +75 | 51 | 1 | 5 | 82 | 75 | 26.3 | 25.3 | 19 / 50 | 6 / 15 |
| proposed: k 0.10 / 0.03, 20 matches, cap 1000 | 8 | 5 | +72 | +51 | 55 | 39 | 70 | 52 | 90 | 29.9 | 26.1 | 21 / 50 | 6 / 15 |
| proposed: k 0.10 / 0.03, 20 matches, cap 1000 | 8 | 8 | +0 | -27 | 59 | 107 | 173 | 10 | 78 | 33.9 | 29.7 | 21 / 50 | 6 / 15 |
| proposed: k 0.10 / 0.03, 20 matches, cap 1000 | 16 | 1 | +32 | +34 | 48 | 20 | 70 | 67 | 91 | 16.4 | 14.5 | 30 / 77 | 7 / 22 |
| proposed: k 0.10 / 0.03, 20 matches, cap 1000 | 16 | 3 | +46 | +46 | 58 | 1 | 4 | 75 | 83 | 15.5 | 15.0 | 31 / 86 | 9 / 25 |
| proposed: k 0.10 / 0.03, 20 matches, cap 1000 | 16 | 5 | +30 | +29 | 62 | 13 | 19 | 77 | 86 | 17.3 | 14.9 | 36 / 96 | 10 / 27 |
| proposed: k 0.10 / 0.03, 20 matches, cap 1000 | 16 | 8 | +0 | -2 | 69 | 20 | 48 | 60 | 86 | 23.1 | 20.5 | 38 / 100 | 11 / 30 |
| first k 0.05 | 8 | 1 | +86 | +105 | 42 | 251 | never | 0 | 24 | 24.4 | 22.9 | 9 / 21 | 4 / 12 |
| first k 0.05 | 8 | 3 | +83 | +72 | 51 | 1 | 10 | 96 | 80 | 26.5 | 25.3 | 9 / 25 | 6 / 15 |
| first k 0.05 | 8 | 5 | +72 | +42 | 56 | 73 | 104 | 7 | 94 | 31.0 | 26.2 | 11 / 25 | 6 / 15 |
| first k 0.05 | 8 | 8 | +0 | -39 | 59 | 140 | 206 | 0 | 64 | 35.1 | 29.7 | 11 / 25 | 6 / 15 |
| first k 0.05 | 16 | 1 | +32 | +34 | 48 | 55 | 107 | 27 | 90 | 17.2 | 14.5 | 16 / 39 | 7 / 22 |
| first k 0.05 | 16 | 3 | +46 | +46 | 58 | 1 | 7 | 88 | 84 | 15.4 | 15.0 | 15 / 43 | 9 / 25 |
| first k 0.05 | 16 | 5 | +30 | +29 | 62 | 32 | 50 | 65 | 87 | 18.5 | 14.9 | 18 / 49 | 10 / 27 |
| first k 0.05 | 16 | 8 | +0 | -3 | 69 | 54 | 84 | 29 | 85 | 24.4 | 20.5 | 20 / 50 | 11 / 30 |
| first k 0.15 | 8 | 1 | +86 | +94 | 42 | 180 | never | 21 | 47 | 23.7 | 22.9 | 25 / 62 | 4 / 12 |
| first k 0.15 | 8 | 3 | +83 | +77 | 52 | 1 | 4 | 69 | 72 | 26.3 | 25.3 | 28 / 75 | 6 / 15 |
| first k 0.15 | 8 | 5 | +72 | +58 | 55 | 17 | 36 | 66 | 84 | 29.2 | 26.1 | 31 / 75 | 6 / 15 |
| first k 0.15 | 8 | 8 | +0 | -19 | 59 | 74 | 137 | 33 | 84 | 33.2 | 29.6 | 32 / 75 | 6 / 15 |
| first k 0.15 | 16 | 1 | +32 | +33 | 48 | 14 | 33 | 73 | 91 | 16.1 | 14.5 | 43 / 114 | 7 / 22 |
| first k 0.15 | 16 | 3 | +46 | +47 | 58 | 1 | 2 | 68 | 83 | 15.6 | 15.0 | 48 / 131 | 9 / 25 |
| first k 0.15 | 16 | 5 | +30 | +30 | 62 | 9 | 13 | 72 | 86 | 16.9 | 14.9 | 53 / 142 | 10 / 27 |
| first k 0.15 | 16 | 8 | +0 | -1 | 69 | 13 | 19 | 60 | 86 | 22.7 | 20.5 | 57 / 150 | 11 / 30 |
| settled k 0.02 | 8 | 1 | +86 | +113 | 37 | 318 | never | 2 | 19 | 23.9 | 22.8 | 17 / 42 | 3 / 8 |
| settled k 0.02 | 8 | 3 | +83 | +67 | 45 | 1 | 5 | 83 | 83 | 26.3 | 25.3 | 19 / 50 | 4 / 10 |
| settled k 0.02 | 8 | 5 | +72 | +28 | 49 | 49 | 95 | 46 | 95 | 29.9 | 26.2 | 21 / 50 | 4 / 10 |
| settled k 0.02 | 8 | 8 | +0 | -56 | 52 | 150 | 250 | 8 | 54 | 33.9 | 29.7 | 21 / 50 | 4 / 10 |
| settled k 0.02 | 16 | 1 | +32 | +35 | 40 | 20 | 94 | 61 | 93 | 16.4 | 14.5 | 30 / 77 | 5 / 14 |
| settled k 0.02 | 16 | 3 | +46 | +46 | 48 | 1 | 4 | 74 | 88 | 15.5 | 14.9 | 31 / 86 | 6 / 17 |
| settled k 0.02 | 16 | 5 | +30 | +28 | 50 | 13 | 19 | 75 | 92 | 17.3 | 14.8 | 36 / 96 | 7 / 18 |
| settled k 0.02 | 16 | 8 | +0 | -5 | 56 | 20 | 62 | 56 | 92 | 23.1 | 20.5 | 38 / 100 | 7 / 20 |
| settled k 0.05 | 8 | 1 | +86 | +88 | 53 | 137 | never | 7 | 53 | 23.9 | 22.9 | 17 / 42 | 7 / 21 |
| settled k 0.05 | 8 | 3 | +83 | +80 | 66 | 1 | 5 | 79 | 66 | 26.3 | 25.3 | 19 / 50 | 9 / 24 |
| settled k 0.05 | 8 | 5 | +72 | +67 | 69 | 32 | 50 | 64 | 72 | 29.9 | 26.2 | 21 / 50 | 10 / 25 |
| settled k 0.05 | 8 | 8 | +0 | -7 | 74 | 73 | 112 | 18 | 81 | 33.9 | 29.7 | 21 / 50 | 11 / 25 |
| settled k 0.05 | 16 | 1 | +32 | +33 | 63 | 20 | 50 | 72 | 84 | 16.4 | 14.6 | 30 / 77 | 13 / 36 |
| settled k 0.05 | 16 | 3 | +46 | +47 | 75 | 1 | 4 | 73 | 75 | 15.5 | 15.1 | 31 / 86 | 16 / 42 |
| settled k 0.05 | 16 | 5 | +30 | +30 | 80 | 13 | 19 | 76 | 76 | 17.3 | 15.0 | 36 / 96 | 17 / 45 |
| settled k 0.05 | 16 | 8 | +0 | -1 | 89 | 20 | 37 | 63 | 74 | 23.1 | 20.6 | 38 / 100 | 19 / 50 |
| first 10 matches | 8 | 1 | +86 | +103 | 42 | 239 | never | 0 | 29 | 24.0 | 22.9 | 8 / 37 | 4 / 12 |
| first 10 matches | 8 | 3 | +83 | +73 | 51 | 1 | 5 | 91 | 78 | 26.4 | 25.3 | 9 / 43 | 6 / 15 |
| first 10 matches | 8 | 5 | +72 | +45 | 56 | 63 | 93 | 22 | 92 | 30.2 | 26.2 | 10 / 49 | 6 / 15 |
| first 10 matches | 8 | 8 | +0 | -35 | 59 | 129 | 196 | 1 | 69 | 34.2 | 29.7 | 11 / 50 | 6 / 15 |
| first 10 matches | 16 | 1 | +32 | +34 | 48 | 44 | 94 | 44 | 90 | 16.5 | 14.5 | 15 / 69 | 7 / 22 |
| first 10 matches | 16 | 3 | +46 | +46 | 58 | 1 | 4 | 83 | 84 | 15.5 | 15.0 | 16 / 75 | 9 / 25 |
| first 10 matches | 16 | 5 | +30 | +29 | 62 | 21 | 40 | 74 | 87 | 17.4 | 14.9 | 17 / 88 | 10 / 27 |
| first 10 matches | 16 | 8 | +0 | -2 | 69 | 44 | 74 | 45 | 85 | 23.3 | 20.5 | 19 / 96 | 11 / 30 |
| first 30 matches | 8 | 1 | +86 | +95 | 42 | 191 | never | 14 | 44 | 23.9 | 22.9 | 17 / 42 | 4 / 12 |
| first 30 matches | 8 | 3 | +83 | +77 | 52 | 1 | 5 | 74 | 72 | 26.3 | 25.3 | 19 / 50 | 6 / 15 |
| first 30 matches | 8 | 5 | +72 | +56 | 55 | 26 | 46 | 65 | 85 | 29.9 | 26.1 | 21 / 50 | 6 / 15 |
| first 30 matches | 8 | 8 | +0 | -21 | 59 | 85 | 147 | 25 | 83 | 33.9 | 29.7 | 21 / 50 | 6 / 15 |
| first 30 matches | 16 | 1 | +32 | +34 | 48 | 20 | 44 | 72 | 91 | 16.4 | 14.5 | 30 / 77 | 7 / 22 |
| first 30 matches | 16 | 3 | +46 | +47 | 58 | 1 | 4 | 69 | 83 | 15.5 | 15.0 | 31 / 86 | 9 / 25 |
| first 30 matches | 16 | 5 | +30 | +30 | 62 | 13 | 19 | 68 | 86 | 17.3 | 14.9 | 36 / 96 | 10 / 27 |
| first 30 matches | 16 | 8 | +0 | -1 | 69 | 20 | 28 | 61 | 86 | 23.1 | 20.5 | 38 / 100 | 11 / 30 |
| cap 600 | 8 | 1 | +118 | +145 | 36 | never | never | 0 | 3 | 43.5 | 43.9 | 13 / 30 | 3 / 9 |
| cap 600 | 8 | 3 | +96 | +76 | 44 | 1 | 7 | 92 | 81 | 48.9 | 47.3 | 14 / 30 | 4 / 9 |
| cap 600 | 8 | 5 | +84 | +31 | 50 | 73 | 114 | 18 | 96 | 53.9 | 48.3 | 16 / 30 | 5 / 9 |
| cap 600 | 8 | 8 | +0 | -63 | 51 | 172 | 265 | 0 | 43 | 55.9 | 50.0 | 16 / 30 | 5 / 9 |
| cap 600 | 16 | 1 | +62 | +65 | 41 | 66 | never | 32 | 77 | 36.3 | 35.1 | 24 / 57 | 6 / 16 |
| cap 600 | 16 | 3 | +63 | +62 | 50 | 1 | 4 | 79 | 79 | 37.1 | 36.2 | 25 / 60 | 8 / 18 |
| cap 600 | 16 | 5 | +45 | +42 | 53 | 18 | 33 | 78 | 89 | 41.9 | 35.7 | 29 / 60 | 8 / 18 |
| cap 600 | 16 | 8 | +0 | -5 | 57 | 45 | 84 | 45 | 91 | 46.2 | 40.7 | 31 / 60 | 9 / 18 |
| cap 1500 | 8 | 1 | +49 | +57 | 47 | 97 | never | 19 | 72 | 12.3 | 11.0 | 20 / 52 | 5 / 15 |
| cap 1500 | 8 | 3 | +65 | +61 | 57 | 1 | 5 | 77 | 78 | 11.8 | 11.6 | 21 / 64 | 6 / 19 |
| cap 1500 | 8 | 5 | +58 | +47 | 61 | 28 | 57 | 60 | 85 | 13.7 | 11.9 | 24 / 71 | 7 / 20 |
| cap 1500 | 8 | 8 | +0 | -14 | 67 | 81 | 132 | 24 | 81 | 18.0 | 16.4 | 24 / 75 | 7 / 22 |
| cap 1500 | 16 | 1 | +5 | +6 | 53 | 16 | 28 | 79 | 94 | 6.8 | 5.3 | 33 / 91 | 8 / 25 |
| cap 1500 | 16 | 3 | +29 | +30 | 63 | 1 | 4 | 75 | 86 | 5.1 | 5.1 | 34 / 100 | 10 / 30 |
| cap 1500 | 16 | 5 | +16 | +16 | 67 | 13 | 19 | 75 | 85 | 5.4 | 5.2 | 38 / 114 | 11 / 31 |
| cap 1500 | 16 | 8 | +0 | -1 | 77 | 17 | 35 | 61 | 82 | 9.6 | 8.1 | 41 / 136 | 12 / 37 |
| no cap | 8 | 1 | -30 | -24 | 58 | 32 | 64 | 57 | 90 | 0.0 | 0.0 | 22 / 75 | 6 / 21 |
| no cap | 8 | 3 | +18 | +15 | 67 | 1 | 7 | 71 | 85 | 0.0 | 0.0 | 23 / 78 | 7 / 23 |
| no cap | 8 | 5 | +11 | +6 | 72 | 33 | 75 | 50 | 82 | 0.0 | 0.0 | 26 / 86 | 7 / 25 |
| no cap | 8 | 8 | +0 | -8 | 88 | 60 | 105 | 33 | 73 | 0.0 | 0.0 | 27 / 107 | 8 / 30 |
| no cap | 16 | 1 | -20 | -18 | 57 | 13 | 18 | 81 | 91 | 0.0 | 0.0 | 33 / 108 | 9 / 28 |
| no cap | 16 | 3 | +15 | +16 | 67 | 1 | 4 | 74 | 86 | 0.0 | 0.0 | 35 / 110 | 10 / 33 |
| no cap | 16 | 5 | +3 | +2 | 71 | 13 | 20 | 72 | 83 | 0.0 | 0.0 | 39 / 122 | 11 / 35 |
| no cap | 16 | 8 | +0 | -1 | 87 | 16 | 27 | 57 | 76 | 0.0 | 0.0 | 43 / 154 | 12 / 42 |
| a short match counted whole | 8 | 1 | +86 | +86 | 58 | 82 | never | 38 | 58 | 23.6 | 23.0 | 33 / 83 | 8 / 25 |
| a short match counted whole | 8 | 3 | +83 | +82 | 72 | 1 | 3 | 61 | 63 | 26.3 | 25.4 | 38 / 100 | 11 / 29 |
| a short match counted whole | 8 | 5 | +72 | +71 | 76 | 13 | 18 | 64 | 65 | 28.8 | 26.2 | 41 / 100 | 12 / 30 |
| a short match counted whole | 8 | 8 | +0 | -2 | 81 | 30 | 63 | 49 | 79 | 32.7 | 29.7 | 42 / 100 | 13 / 30 |

## The pair measured on the new levels

The second measurement of the formula, on the levels 1..8 of `docs/bot-levels.md` (even steps, judged in WP 4), with the owner's pair: settled `k` 0.02, cap 1500, a deserter's loss 1000 (`PointRating.h`, as the room has them). What it answers, in the order of the owner's five questions, comes after the text below, which was **written before the run and not changed after a number was seen**. The tables above are the first measurement, of the levels before the even steps; they stay as its record.

### Fixed before the second run

Written in WP 8 before any number of the run was read. The only matches played before it were the case `DISABLED_TheUnitOfEveryPreset` once, to time them (518 s at 12 threads below normal priority); its output was not read until this text was written.

**What stays as in "Fixed before the run":** the matches (whole matches of computers with a room's settings, the four rotations of a seed, the seed the unit of every interval), the two seed ranges **13000000** (the numbers, 2000 seeds a cell) and **14000000** (the matches the accounts are simulated from, 1000 seeds a cell; both `judged: false` and in `seed_ranges.json` since slice 1, and not used to tune or judge the new levels, which were tuned on 15000000 and 16000000 and judged on 960000000 and 970000000), the margin of a seat per `handsPerMatch`, the convergence (2000 histories of 320 matches drawn from the pool by `MahjongRng(1 + h)`, the settled window 161..320), the mixed tables with their tables of computers, the four accounts, the interval of every number, and the readings: **a settled bias within 25 rating, the mean within 100 of the number by match 40, a settled sd of at most 50, a mixed table more than 20 percent off is a defect.** Level 8 against three level-8 computers is exact by symmetry and is no evidence, as before. The players are the levels 1..8 and, under the classic rules, `8:classicNet=0` (level 8 by its knobs, the network off) as a ninth.

**What is new:**

1. **The tuning** is `PointRatingTuning{}` as the room has it: first `k` 0.10 over 20 matches **counted in full-match units** (a short match is one half of a full one, so 40 short matches; the account carries what it had counted), settled `k` 0.02, cap 1500, deserter's loss 1000. There is no deserter in the measurement.
2. **The computers sit where the room puts them:** a computer of level N is rated `ComputerRatingOf` = 1300 + 100 (N - 1), the same under every preset and for both lengths. In the first measurement they sat at their measured numbers, as no table existed. The **number** of a level is still measured and still the aim of an account that plays like it: `number(N) = 2000 + 100 x(N) / U_r`, `x_r(N)` being the mean margin a hand (16 hands) of level N against three level-8 computers under the rules `r` (8 hands: its own `x`, the same `U_r`). A computer whose number differs from its table value (an uneven scale, `hong-kong`) therefore shows as a miss at mixed tables, which is what a room would show.
3. **`U_r = |x_r(1)| / 7`,** read from the 16-hand matches of the new level 1 against three level-8 computers under each preset, **the classic too** (so level 1 is 1300 and level 8 2000 by the definition, at 16 hands; seven levels are 700 rating). It is what `RatingUnitOf` is then set to, rounded to two decimals; the first measurement's 8.0 for the classic is expected to come out near the margin of 56 points a hand that WP 4 found for level 1 (`docs/bot-levels.md`, "The judged run"), and **if the classic's differs from 8.0 by more than 5 % the doc says so and says why.** One `U` a preset for both lengths.
4. **Lengths:** 16 and 8 hands under the classic, **only 16 hands under every other preset** (8 hands there is left out: the first measurement found the two lengths within 20 rating, and 8 hands under all presets cost most of its first case).
5. **The variants** (classic, both lengths, accounts 1, 3, 5, 8 against three level-8 computers): settled `k` {0.02, 0.03} x cap {1000, 1500}, the pair being (0.02, 1500) and (0.03, 1000) the first measurement's recommendation before the owner's answer; and, at 8 hands only, the pair with **a short match counted whole** towards the first 20 matches (20 short matches fast, the step still half) against the rule's full-match units (40 short matches fast). The first measurement's other rows (first `k`, first matches, no cap, a cap of 600) are not repeated: the owner took 0.10 over 20 matches as they were.
6. **Farming** is read as the most an account of any level gains over its number by choosing its table, over the classic tables of the mixed-table case (the 8 x 8 grid of levels and the six tables of accounts 3 and 6), **at each of the two lengths**; "stays above a level" means **above 100 rating** at either. The same figure is printed for the other presets as before.
7. **The readings of the five questions:** (1) met where a settled account is within 25 of its number, its mean is within 100 of it by match 40 and its sd is at most 50, per level and length; (2) met where no mixed table of the classic is a defect (more than 20 percent off) and the farming figure is 100 or less, the first measurement's numbers (17 and 18 of 51 tables, +563 and +480) beside it; (3) the full-match units are kept where the share of histories within 100 of the number at match 40 is not smaller than with a short match counted whole by more than 5 points for each of the four accounts at 8 hands; (4) met where every settled difference of four accounts, from a table with no computer, of at least half a level of what the formula gives without the cap (`75 x / U`) is 75..125 percent of it and the table's mean stays within 2 of 1500; (5) `U` of every preset is the answer, with its interval.

**What is not measured:** 8 hands under the presets other than the classic; deserters and the rating of a person (the formula's tests have them); players that are not computers; other seed ranges or sizes; the evenness of the scale under `hong-kong` and `no-calling` (`mahjong-levels-hong-kong-scale`); one `U` per length.

**The run.** The Release build of the working copy of WP 8 (the harness is committed with the numbers; no source of the game changes after this text), **24 threads at normal priority** (the owner allowed the whole CPU for this run; the numbers do not depend on the thread count), the disabled cases of `tests/ArenaPointRatingTest.cpp` in one process as in "The method and the command" (`DISABLED_TheUnitOfEveryPreset` is what the first case prints first, and can be run again by itself). **The estimate, from the timed case:** 48 000 matches of level 1 against three networks took 518 s at 12 threads below normal, 93 matches a second (the first measurement's old levels: 46); the first case holds about 392 000 matches of 16 hands, 72 000 of 8, and the pools a quarter of those again, so about 1.75 hours at that speed and **1.2 to 1.5 hours at 24 threads**, the mixed tables and four accounts about 10 minutes more, the variants seconds. The seeds are not cut whatever the time.

### What the run says

**The run.** 2026-12-06, the Release build (`windows-clang-release`) of the working copy of WP 8 on an i7-13700K under Windows, **24 threads at normal priority**, all four disabled cases in one process, exit 0, 4923 s (1 h 22 min): 4457 s the first case (the numbers, the lengths, the convergence), 12 s the unit case (its matches were played already), 454 s the mixed tables and four accounts, under a second the variants. Inside the 1.2 to 1.5 hours that "Fixed before the second run" estimated, a little over. The seeds were not cut and no row was added after a number was seen. The output as the run printed it is "The full tables of the second run" below; the cases are `ArenaPointRatingTest.DISABLED_*` (command: "The method and the command"), the unit alone `DISABLED_TheUnitOfEveryPreset`. Nothing was drawn from the seed ranges of the judged runs.

**For the owner.** Account against three level-8 computers, classic, with the pair (**k 0.02, cap 1500**, first `k` 0.10 over 20 matches counted in full-match units). Computers sit at 1300 + 100 (N - 1); cells with two values: 16 hands / 8 hands.

| plays like level | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | reading fixed before the run |
|---|---|---|---|---|---|---|---|---|---|
| number of the level (16 / 8 hands) | 1300 / 1303 | 1403 / 1406 | 1519 / 1500 | 1611 / 1621 | 1719 / 1710 | 1807 / 1805 | 1908 / 1888 | 2000 / 2000 | |
| **settles at it?** settled rating less the number | +16 / +75 | +20 / +45 | +13 / +53 | +32 / +56 | +28 / +53 | +38 / +40 | +16 / +29 | -3 / -19 | within 25: **met at 16 hands for 1, 2, 3, 7, 8, not for 4, 5, 6; at 8 hands met only for 8** |
| **after how many?** the mean is within 100 of it from match | 8 / 32 | 1 / 1 | 1 / 1 | 1 / 3 | 7 / 12 | 10 / 21 | 14 / 26 | 17 / 39 | by 40: **met at both lengths for every level** |
| **how far it wanders** once settled (sd) | 48 / 47 | 50 / 47 | 52 / 52 | 54 / 51 | 55 / 53 | 56 / 54 | 63 / 57 | 63 / 59 | at most 50: **met for 1 and 2, not for 3..8** at either length |
| histories within 100 of it at match 40, % | 75 / 53 | 74 / 63 | 72 / 62 | 73 / 64 | 72 / 64 | 71 / 62 | 62 / 59 | 56 / 46 | |
| what one match says (sd, in levels) | 5.2 / 7.3 | 5.3 / 7.6 | 5.5 / 7.6 | 5.6 / 7.9 | 5.7 / 7.9 | 5.8 / 8.2 | 7.0 / 9.7 | 6.8 / 10.0 | your guess was 3 to 4 |
| **farming:** most gained over the number by choosing the computers | +81 / +72 | +56 / +50 | +49 / +72 | +80 / +66 | +78 / +79 | +100 / +89 | +192 / +149 | +238 / +170 | **above 100 for levels 7 and 8: not met** (the first measurement: +200 .. +563 at 16 hands) |

- **Against the first measurement** (cap 1000, `k` 0.03, old levels): the settled bias at 16 hands is +13..+38 where it was +34..+59 for levels 1..5, the sd 48..63 where it was 48..69; **the new level 1 settles at +16 and is within 100 of its number from match 8** (+34 and match 20 before). At 8 hands the accounts settle further off (+29..+75 for levels 1..7): a short match counts half in the step and the account settles later and higher; level 1 at 8 hands is within 50 of its number never in 320 matches.
- **One match moves** a new account by 32..42 (median; 19 of 20 by at most 94..137 rating, one level and a third), later by 6..8 (at most 18..25); at 8 hands 21..24 (56..75), later 4..5 (11..15).
- **Mixed tables.** The tables of the grid (a difference of the numbers of at least a level) that are off by more than 20 percent of it: **9 of 54 at 16 hands** (the first measurement 17 of 51), **13 of 53 at 8 hands** (18 of 51); the worst at 16 hands are -20..+39 percent, at 8 hands -41..+49. A large part of the 16-hand misses is a level that stands above or below its table value (level 3 is 1519, its computers 1500): level 1 against three level-6 computers +81 (-16 percent), against three level-1 computers a level 8 account comes to +238 above its number. The accounts 3 and 6 at the three mixed tables: +2..+56 at 16 hands, +25..+57 at 8. At **three level-1 computers** an account gains over its number: level 3 +49, level 4 +80, level 5 +78, level 6 +100, level 7 +192, level 8 +238 at 16 hands (+149 and +170 at 8 hands). **The farming figure is 238 at 16 hands and 170 at 8 hands: above 100 rating at both**, so a limit on what computers far below an account count for is needed (WP 9, the owner's point 6). It fell from +563 / +480 of the first measurement, probably because the new low levels no longer pass up most of their calling declarations (`docs/bot-levels.md`; the cause is not proven).
- **Other presets (16 hands), farming:** `classic-flowers` +249, `no-one-suit` +336, `no-east-factor` +213, `no-calling` +161, `hong-kong` +421. Under `hong-kong` the levels 1..6 stand within 1300..1424 and 7 at 1966 (the same uneven scale as before, `mahjong-levels-hong-kong-scale`), so with computers at their table value an account of level 5 comes to +279 above its number at three level-5 computers (table 1700, number 1421) and level 1 to +285: that is the uneven scale, not the formula. Under `no-one-suit` level 1 against three level 5 is -119 (the computers are worth 1752 by their points, 1700 by the table: the same effect the other way). At 16 hands the settled bias is within 25 for all eight levels of `classic-flowers` and `no-one-suit`, for six of eight under `hong-kong` (+26, +29 off) and `no-east-factor` (+27, +28), for three of eight under `no-calling` (up to +41); the sd is 60..75, 52..72, 50..66, 50..65 and 57..74 in that order.
- **Four accounts with no computer** (16 hands): every settled difference of at least half a level is **88..98 percent of what the formula gives without the cap** (`75 x / U`, **met**), 90..140 percent of the difference of the numbers, and the mean of the table over matches 161..320 is 1500 at every table. At 8 hands 70..92 percent: **not met in one cell** (table 5,6,7,8, level 6: -56 against -80, 70 percent; 78 percent for level 5).

**The answers, in the order of the five questions.**

1. *Does an account settle at its number, how late, how far does it wander?* At 16 hands: yes, within 25 for levels 1, 2, 3, 7, 8 and within 38 for the rest; its mean is within 100 of the number from match 17 at the latest (level 1 from 8; at match 160, 87..94 percent of the histories are within 100 of it); it wanders 48..63, which meets "at most 50" for levels 1 and 2 only. At 8 hands: it settles +29..+75 above its number for levels 1..7 (met for level 8 only), within 100 from match 39 at the latest, sd 47..59.
2. *Mixed tables and the farming figure.* 9 and 13 defect tables (17 and 18 before); the farming figure falls from +563 / +480 to **+238 / +170, still above 100**. The limit of WP 9 is needed.
3. *The first 20 matches in full-match units at 8 hands, against counted whole.* In full-match units an account that has a long way to go gets there far sooner: level 8 is within 100 of its number from match 39 (113 counted whole) and 46 percent of its histories are within 100 at match 40 (20 percent); level 1 settles +75 (+79) with sd 47 (45), within 100 from match 32 (78). An account that starts near its place (levels 3 and 5) has fewer histories within 100 at match 40 (62 and 64 percent against 73 and 71): **the reading fixed before the run is not met for those two (11 and 7 points)**, and met for levels 1 and 8. The rule stays as the owner asked: full-match units help the accounts that need the help and cost the near ones a longer wander at the start.
4. *Four accounts with no computer:* met at 16 hands, one cell short at 8 hands.
5. *`U` of every preset* (from the level 1 of 16 hands against three level-8 computers, `U = |x(1)| / 7`): classic 7.90 (+-0.14), `classic-flowers` 14.07 (+-0.29), `hong-kong` 1.21 (+-0.02), `no-one-suit` 5.42 (+-0.10), `no-east-factor` 4.77 (+-0.08), `no-calling` 6.08 (+-0.13). **The classic is 1.2 percent under the 8.0 of the first measurement**, within the 5 percent the plan asks to explain; `RatingUnitOf` takes these (`ComputerRatings.cpp`; the classic's is `kClassicRatingUnit`, now 7.90). Under `hong-kong` and `no-calling` the unit is read from a level 1 that is far from the others (`hong-kong` has no even scale), so their numbers say less than the classic's.

**What the owner is told.** With the pair the rating works on the new levels: a new account is within one level of its place by match 17 at 16 hands and by 39 at 8, settles within 25 for five of eight levels and within 38 for all (8 hands: within 75), and wanders 48..63, up to two thirds of a level, so not the 50 that was asked for levels 3..8. What stays open is farming: **three level-1 computers lift a strong account 238 rating above its number** (170 at 8 hands), more than a level, so the limit of WP 9 is made and measured; the unevenness of `hong-kong`, and to a degree `no-one-suit` and `no-calling`, shows as misses at their mixed tables and is the scale's, not the formula's.

**What was not measured:** what the readings above leave out ("Fixed before the second run": 8 hands under the presets but the classic, deserters, other seeds, `hong-kong`'s scale), and the limit of WP 9.

### The full tables of the second run

As the run printed them (the first line of the output: numbers: seeds from 13000000, 2000 a cell; the pool: from 14000000, 1000 a cell; four matches a seed; 2000 histories of 320 matches). Computers sit at 1300 + 100 (N - 1); **a miss at an account's own table is the account's number less its table value**, so it is not zero where the scale is uneven.

#### `U`

| rules | level 1, margin a hand, 16 hands | +- | U | U / classic |
|-------|----------------------------------|----|---|-------------|
| classic | -55.33 | 0.98 | 7.904 | 1.000 |
| classic-flowers | -98.51 | 2.04 | 14.073 | 1.780 |
| hong-kong | -8.49 | 0.17 | 1.212 | 0.153 |
| no-one-suit | -37.94 | 0.72 | 5.420 | 0.686 |
| no-east-factor | -33.36 | 0.56 | 4.765 | 0.603 |
| no-calling | -42.56 | 0.89 | 6.080 | 0.769 |

#### The numbers of the levels

| rules | hands | level | margin a hand | +- | a dealt hand | number | +- | hands won, % | hands dealt | drawn and replayed, % | sd of a match, levels |
|-------|-------|-------|---------------|----|--------------|--------|----|--------------|-------------|-----------------------|-------------------------|
| classic | 8 | 1 | -55.07 | 1.33 | -54.20 | 1303 | 17 | 14.5 | 8.13 | 1.6 | 7.25 |
| classic | 8 | 2 | -46.96 | 1.41 | -46.37 | 1406 | 18 | 17.6 | 8.10 | 1.3 | 7.61 |
| classic | 8 | 3 | -39.48 | 1.34 | -39.06 | 1500 | 17 | 20.4 | 8.09 | 1.1 | 7.62 |
| classic | 8 | 4 | -29.98 | 1.41 | -29.70 | 1621 | 18 | 23.3 | 8.08 | 0.9 | 7.91 |
| classic | 8 | 5 | -22.90 | 1.44 | -22.73 | 1710 | 18 | 25.9 | 8.06 | 0.8 | 7.93 |
| classic | 8 | 6 | -15.44 | 1.54 | -15.33 | 1805 | 19 | 28.3 | 8.05 | 0.7 | 8.15 |
| classic | 8 | 7 | -8.89 | 1.85 | -8.80 | 1888 | 23 | 23.9 | 8.09 | 1.1 | 9.67 |
| classic | 8 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.7 | 8.09 | 1.1 | 9.99 |
| classic | 8 | 8:classicNet=0 | -2.30 | 1.87 | -2.28 | 1971 | 24 | 26.8 | 8.07 | 0.9 | 9.34 |
| classic | 16 | 1 | -55.33 | 0.98 | -54.48 | 1300 | 12 | 14.5 | 16.25 | 1.5 | 5.15 |
| classic | 16 | 2 | -47.21 | 0.99 | -46.62 | 1403 | 13 | 17.7 | 16.20 | 1.2 | 5.32 |
| classic | 16 | 3 | -38.04 | 1.01 | -37.63 | 1519 | 13 | 20.8 | 16.17 | 1.1 | 5.48 |
| classic | 16 | 4 | -30.73 | 1.03 | -30.45 | 1611 | 13 | 23.3 | 16.15 | 0.9 | 5.59 |
| classic | 16 | 5 | -22.23 | 1.08 | -22.05 | 1719 | 14 | 26.1 | 16.13 | 0.8 | 5.71 |
| classic | 16 | 6 | -15.23 | 1.13 | -15.11 | 1807 | 14 | 28.4 | 16.13 | 0.8 | 5.77 |
| classic | 16 | 7 | -7.31 | 1.45 | -7.23 | 1908 | 18 | 24.2 | 16.16 | 1.0 | 6.96 |
| classic | 16 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.7 | 16.17 | 1.0 | 6.78 |
| classic | 16 | 8:classicNet=0 | -1.85 | 1.53 | -1.84 | 1977 | 19 | 26.7 | 16.14 | 0.9 | 6.86 |
| classic-flowers | 16 | 1 | -98.51 | 2.04 | -97.78 | 1300 | 15 | 13.2 | 16.12 | 0.7 | 6.36 |
| classic-flowers | 16 | 2 | -85.68 | 2.19 | -85.15 | 1391 | 16 | 16.1 | 16.10 | 0.6 | 6.68 |
| classic-flowers | 16 | 3 | -69.79 | 2.13 | -69.41 | 1504 | 15 | 18.5 | 16.09 | 0.5 | 6.84 |
| classic-flowers | 16 | 4 | -56.07 | 2.23 | -55.84 | 1602 | 16 | 21.1 | 16.07 | 0.4 | 7.04 |
| classic-flowers | 16 | 5 | -42.34 | 2.34 | -42.18 | 1699 | 17 | 23.7 | 16.06 | 0.4 | 7.27 |
| classic-flowers | 16 | 6 | -26.99 | 2.35 | -26.90 | 1808 | 17 | 26.2 | 16.05 | 0.3 | 7.47 |
| classic-flowers | 16 | 7 | -8.24 | 2.41 | -8.20 | 1941 | 17 | 22.3 | 16.08 | 0.5 | 7.93 |
| classic-flowers | 16 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.9 | 16.07 | 0.4 | 7.82 |
| hong-kong | 16 | 1 | -8.49 | 0.17 | -6.09 | 1300 | 14 | 10.5 | 22.30 | 28.3 | 6.06 |
| hong-kong | 16 | 2 | -7.97 | 0.17 | -5.78 | 1343 | 14 | 11.6 | 22.05 | 27.4 | 5.92 |
| hong-kong | 16 | 3 | -7.35 | 0.16 | -5.39 | 1394 | 13 | 12.7 | 21.83 | 26.7 | 5.79 |
| hong-kong | 16 | 4 | -7.22 | 0.16 | -5.32 | 1405 | 13 | 12.9 | 21.72 | 26.3 | 5.81 |
| hong-kong | 16 | 5 | -7.02 | 0.16 | -5.20 | 1421 | 14 | 13.4 | 21.60 | 25.9 | 5.89 |
| hong-kong | 16 | 6 | -6.98 | 0.16 | -5.17 | 1424 | 13 | 13.3 | 21.59 | 25.9 | 5.76 |
| hong-kong | 16 | 7 | -0.42 | 0.21 | -0.32 | 1966 | 18 | 18.4 | 20.84 | 23.2 | 8.13 |
| hong-kong | 16 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 19.4 | 20.64 | 22.5 | 8.47 |
| no-one-suit | 16 | 1 | -37.94 | 0.72 | -37.74 | 1300 | 13 | 11.8 | 16.08 | 0.5 | 5.76 |
| no-one-suit | 16 | 2 | -33.36 | 0.71 | -33.22 | 1384 | 13 | 14.3 | 16.07 | 0.4 | 5.96 |
| no-one-suit | 16 | 3 | -25.36 | 0.74 | -25.27 | 1532 | 14 | 16.9 | 16.06 | 0.4 | 6.18 |
| no-one-suit | 16 | 4 | -18.97 | 0.76 | -18.91 | 1650 | 14 | 19.3 | 16.05 | 0.3 | 6.62 |
| no-one-suit | 16 | 5 | -13.47 | 0.78 | -13.43 | 1752 | 14 | 21.6 | 16.04 | 0.3 | 6.84 |
| no-one-suit | 16 | 6 | -6.21 | 0.82 | -6.20 | 1885 | 15 | 23.9 | 16.04 | 0.2 | 6.93 |
| no-one-suit | 16 | 7 | -4.86 | 0.83 | -4.85 | 1910 | 15 | 24.6 | 16.03 | 0.2 | 6.97 |
| no-one-suit | 16 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.9 | 16.05 | 0.3 | 7.22 |
| no-east-factor | 16 | 1 | -33.36 | 0.56 | -33.06 | 1300 | 12 | 13.2 | 16.15 | 0.9 | 5.04 |
| no-east-factor | 16 | 2 | -29.45 | 0.58 | -29.23 | 1382 | 12 | 16.0 | 16.12 | 0.7 | 5.31 |
| no-east-factor | 16 | 3 | -23.16 | 0.59 | -23.01 | 1514 | 12 | 18.9 | 16.10 | 0.6 | 5.49 |
| no-east-factor | 16 | 4 | -18.66 | 0.61 | -18.56 | 1608 | 13 | 21.5 | 16.09 | 0.5 | 5.60 |
| no-east-factor | 16 | 5 | -14.22 | 0.62 | -14.15 | 1702 | 13 | 24.0 | 16.08 | 0.5 | 5.67 |
| no-east-factor | 16 | 6 | -8.80 | 0.65 | -8.76 | 1815 | 14 | 26.5 | 16.07 | 0.4 | 5.84 |
| no-east-factor | 16 | 7 | -3.18 | 0.73 | -3.16 | 1933 | 15 | 22.5 | 16.09 | 0.6 | 6.98 |
| no-east-factor | 16 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.9 | 16.08 | 0.5 | 6.90 |
| no-calling | 16 | 1 | -42.56 | 0.89 | -42.21 | 1300 | 15 | 15.4 | 16.13 | 0.8 | 6.40 |
| no-calling | 16 | 2 | -36.09 | 0.95 | -35.84 | 1406 | 16 | 18.7 | 16.11 | 0.7 | 6.67 |
| no-calling | 16 | 3 | -27.01 | 0.97 | -26.86 | 1556 | 16 | 21.7 | 16.09 | 0.6 | 6.85 |
| no-calling | 16 | 4 | -20.72 | 0.96 | -20.62 | 1659 | 16 | 24.1 | 16.08 | 0.5 | 6.88 |
| no-calling | 16 | 5 | -17.05 | 0.96 | -16.98 | 1720 | 16 | 25.3 | 16.07 | 0.4 | 7.05 |
| no-calling | 16 | 6 | -13.31 | 0.98 | -13.25 | 1781 | 16 | 26.5 | 16.07 | 0.4 | 7.09 |
| no-calling | 16 | 7 | -4.93 | 1.12 | -4.90 | 1919 | 18 | 22.6 | 16.09 | 0.6 | 8.31 |
| no-calling | 16 | 8 | +0.00 | 0.00 | +0.00 | 2000 | 0 | 24.9 | 16.08 | 0.5 | 8.30 |

#### 8 hands against 16 (classic)

| rules | level | margin a hand, 8 hands | 16 hands | number, 8 hands | 16 hands | 8 less 16 | +- |
|-------|-------|------------------------|----------|-----------------|----------|-----------|----|
| classic | 1 | -55.07 | -55.33 | 1303 | 1300 | +3 | 21 |
| classic | 2 | -46.96 | -47.21 | 1406 | 1403 | +3 | 22 |
| classic | 3 | -39.48 | -38.04 | 1500 | 1519 | -18 | 21 |
| classic | 4 | -29.98 | -30.73 | 1621 | 1611 | +9 | 22 |
| classic | 5 | -22.90 | -22.23 | 1710 | 1719 | -9 | 23 |
| classic | 6 | -15.44 | -15.23 | 1805 | 1807 | -3 | 24 |
| classic | 7 | -8.89 | -7.31 | 1888 | 1908 | -20 | 30 |
| classic | 8 | +0.00 | +0.00 | 2000 | 2000 | +0 | 0 |
| classic | 8:classicNet=0 | -2.30 | -1.85 | 1971 | 1977 | -6 | 31 |

#### Convergence: where an account comes to rest and how it gets there

| rules | hands | like | number | fixed point | +- | mean (sd) after 5 | 10 | 20 | 40 | 80 | 160 | 320 |
|-------|-------|------|--------|-------------|----|-------------------|----|----|----|----|-----|-----|
| classic | 8 | 1 | 1303 | 1375 | 20 | 1474 (59) | 1453 (77) | 1424 (91) | 1393 (97) | 1387 (75) | 1381 (52) | 1377 (43) |
| classic | 8 | 2 | 1406 | 1450 | 21 | 1488 (60) | 1480 (77) | 1469 (91) | 1457 (98) | 1455 (76) | 1452 (52) | 1450 (45) |
| classic | 8 | 3 | 1500 | 1556 | 22 | 1512 (62) | 1521 (81) | 1531 (95) | 1548 (107) | 1550 (83) | 1552 (59) | 1554 (47) |
| classic | 8 | 4 | 1621 | 1682 | 23 | 1537 (64) | 1566 (81) | 1607 (98) | 1649 (106) | 1659 (83) | 1671 (58) | 1680 (47) |
| classic | 8 | 5 | 1710 | 1773 | 23 | 1554 (64) | 1600 (79) | 1659 (98) | 1726 (107) | 1740 (83) | 1756 (58) | 1769 (49) |
| classic | 8 | 6 | 1805 | 1857 | 25 | 1566 (66) | 1622 (86) | 1704 (101) | 1794 (113) | 1812 (87) | 1834 (61) | 1852 (50) |
| classic | 8 | 7 | 1888 | 1933 | 28 | 1581 (67) | 1650 (87) | 1745 (104) | 1855 (116) | 1876 (91) | 1904 (64) | 1926 (53) |
| classic | 8 | 8 | 2000 | 2000 | 0 | 1595 (68) | 1673 (91) | 1784 (109) | 1906 (118) | 1933 (92) | 1967 (67) | 1991 (55) |
| classic | 8 | 8:classicNet=0 | 1971 | 1998 | 31 | 1596 (68) | 1673 (89) | 1785 (104) | 1914 (119) | 1937 (93) | 1965 (66) | 1992 (54) |
| classic | 16 | 1 | 1300 | 1315 | 17 | 1426 (86) | 1384 (102) | 1339 (109) | 1331 (82) | 1322 (57) | 1317 (49) | 1315 (47) |
| classic | 16 | 2 | 1403 | 1423 | 18 | 1469 (90) | 1450 (108) | 1434 (115) | 1430 (87) | 1425 (61) | 1424 (51) | 1422 (50) |
| classic | 16 | 3 | 1519 | 1531 | 18 | 1509 (95) | 1519 (110) | 1527 (120) | 1527 (91) | 1529 (62) | 1531 (53) | 1532 (52) |
| classic | 16 | 4 | 1611 | 1643 | 18 | 1555 (96) | 1587 (113) | 1624 (117) | 1631 (89) | 1637 (62) | 1644 (53) | 1643 (52) |
| classic | 16 | 5 | 1719 | 1747 | 19 | 1596 (99) | 1659 (117) | 1716 (122) | 1726 (92) | 1738 (65) | 1745 (55) | 1748 (55) |
| classic | 16 | 6 | 1807 | 1846 | 20 | 1629 (99) | 1711 (116) | 1795 (122) | 1812 (94) | 1830 (67) | 1841 (56) | 1846 (57) |
| classic | 16 | 7 | 1908 | 1926 | 23 | 1663 (107) | 1764 (128) | 1862 (144) | 1883 (112) | 1904 (77) | 1920 (61) | 1926 (64) |
| classic | 16 | 8 | 2000 | 2000 | 0 | 1688 (108) | 1808 (131) | 1925 (144) | 1947 (112) | 1973 (78) | 1994 (63) | 1999 (63) |
| classic | 16 | 8:classicNet=0 | 1977 | 1980 | 25 | 1682 (105) | 1798 (128) | 1910 (138) | 1933 (106) | 1957 (76) | 1973 (62) | 1983 (62) |
| classic-flowers | 16 | 1 | 1300 | 1310 | 20 | 1428 (105) | 1389 (125) | 1341 (134) | 1332 (101) | 1320 (71) | 1313 (60) | 1310 (61) |
| classic-flowers | 16 | 2 | 1391 | 1390 | 21 | 1460 (110) | 1431 (126) | 1407 (135) | 1402 (104) | 1396 (73) | 1389 (61) | 1390 (62) |
| classic-flowers | 16 | 3 | 1504 | 1519 | 21 | 1511 (110) | 1515 (132) | 1514 (144) | 1515 (110) | 1516 (76) | 1516 (63) | 1521 (61) |
| classic-flowers | 16 | 4 | 1602 | 1603 | 22 | 1538 (117) | 1564 (138) | 1583 (146) | 1588 (112) | 1594 (77) | 1603 (67) | 1604 (65) |
| classic-flowers | 16 | 5 | 1699 | 1725 | 22 | 1584 (119) | 1638 (142) | 1688 (154) | 1700 (120) | 1712 (83) | 1721 (68) | 1725 (69) |
| classic-flowers | 16 | 6 | 1808 | 1805 | 23 | 1615 (118) | 1689 (140) | 1759 (155) | 1773 (118) | 1789 (83) | 1803 (69) | 1805 (69) |
| classic-flowers | 16 | 7 | 1941 | 1944 | 24 | 1663 (126) | 1764 (146) | 1868 (159) | 1891 (127) | 1916 (88) | 1935 (73) | 1943 (73) |
| classic-flowers | 16 | 8 | 2000 | 2000 | 0 | 1683 (127) | 1798 (151) | 1926 (163) | 1947 (127) | 1972 (88) | 1992 (75) | 2000 (75) |
| hong-kong | 16 | 1 | 1300 | 1325 | 17 | 1435 (94) | 1392 (109) | 1350 (119) | 1342 (89) | 1335 (63) | 1325 (53) | 1325 (53) |
| hong-kong | 16 | 2 | 1343 | 1365 | 17 | 1451 (95) | 1417 (109) | 1388 (118) | 1381 (90) | 1373 (64) | 1366 (53) | 1364 (53) |
| hong-kong | 16 | 3 | 1394 | 1422 | 18 | 1474 (96) | 1455 (110) | 1434 (118) | 1430 (88) | 1428 (64) | 1423 (54) | 1423 (53) |
| hong-kong | 16 | 4 | 1405 | 1424 | 18 | 1473 (94) | 1455 (112) | 1435 (121) | 1432 (91) | 1427 (63) | 1425 (56) | 1423 (53) |
| hong-kong | 16 | 5 | 1421 | 1446 | 17 | 1475 (91) | 1465 (111) | 1457 (117) | 1453 (89) | 1450 (63) | 1445 (52) | 1448 (52) |
| hong-kong | 16 | 6 | 1424 | 1444 | 17 | 1475 (96) | 1463 (106) | 1450 (114) | 1448 (87) | 1446 (61) | 1444 (51) | 1445 (51) |
| hong-kong | 16 | 7 | 1966 | 1947 | 23 | 1668 (121) | 1769 (142) | 1881 (160) | 1901 (122) | 1924 (86) | 1941 (72) | 1946 (72) |
| hong-kong | 16 | 8 | 2000 | 2000 | 0 | 1683 (123) | 1802 (145) | 1922 (162) | 1944 (124) | 1973 (85) | 1991 (74) | 1999 (74) |
| no-one-suit | 16 | 1 | 1300 | 1302 | 17 | 1425 (94) | 1378 (110) | 1331 (115) | 1322 (86) | 1311 (59) | 1304 (49) | 1302 (50) |
| no-one-suit | 16 | 2 | 1384 | 1405 | 18 | 1465 (100) | 1434 (114) | 1414 (125) | 1411 (95) | 1409 (68) | 1406 (58) | 1406 (55) |
| no-one-suit | 16 | 3 | 1532 | 1546 | 19 | 1515 (103) | 1523 (123) | 1535 (132) | 1539 (99) | 1543 (70) | 1545 (59) | 1548 (59) |
| no-one-suit | 16 | 4 | 1650 | 1644 | 19 | 1551 (108) | 1585 (128) | 1624 (133) | 1630 (100) | 1638 (69) | 1643 (60) | 1645 (59) |
| no-one-suit | 16 | 5 | 1752 | 1768 | 21 | 1599 (112) | 1663 (130) | 1728 (143) | 1740 (109) | 1755 (75) | 1765 (61) | 1769 (63) |
| no-one-suit | 16 | 6 | 1885 | 1893 | 20 | 1650 (111) | 1740 (136) | 1833 (149) | 1851 (112) | 1873 (79) | 1886 (66) | 1893 (66) |
| no-one-suit | 16 | 7 | 1910 | 1908 | 21 | 1655 (113) | 1749 (137) | 1843 (143) | 1864 (108) | 1887 (75) | 1903 (66) | 1909 (65) |
| no-one-suit | 16 | 8 | 2000 | 2000 | 0 | 1685 (113) | 1801 (136) | 1928 (149) | 1951 (113) | 1976 (80) | 1995 (68) | 2000 (66) |
| no-east-factor | 16 | 1 | 1300 | 1321 | 16 | 1430 (90) | 1389 (107) | 1343 (113) | 1335 (84) | 1328 (58) | 1322 (51) | 1323 (49) |
| no-east-factor | 16 | 2 | 1382 | 1409 | 17 | 1462 (91) | 1439 (105) | 1420 (115) | 1416 (88) | 1412 (59) | 1410 (50) | 1409 (49) |
| no-east-factor | 16 | 3 | 1514 | 1525 | 16 | 1512 (93) | 1514 (112) | 1522 (116) | 1524 (89) | 1525 (60) | 1528 (52) | 1525 (52) |
| no-east-factor | 16 | 4 | 1608 | 1636 | 18 | 1550 (98) | 1583 (114) | 1617 (121) | 1623 (92) | 1631 (63) | 1637 (54) | 1636 (55) |
| no-east-factor | 16 | 5 | 1702 | 1720 | 18 | 1589 (97) | 1639 (114) | 1691 (122) | 1700 (92) | 1712 (66) | 1721 (56) | 1719 (55) |
| no-east-factor | 16 | 6 | 1815 | 1822 | 18 | 1625 (98) | 1708 (114) | 1781 (123) | 1793 (93) | 1810 (66) | 1819 (55) | 1822 (55) |
| no-east-factor | 16 | 7 | 1933 | 1948 | 20 | 1667 (108) | 1773 (134) | 1879 (140) | 1902 (108) | 1926 (78) | 1944 (67) | 1948 (65) |
| no-east-factor | 16 | 8 | 2000 | 2000 | 0 | 1693 (105) | 1812 (131) | 1933 (143) | 1953 (108) | 1978 (76) | 1996 (63) | 2002 (63) |
| no-calling | 16 | 1 | 1300 | 1328 | 20 | 1436 (100) | 1394 (121) | 1356 (129) | 1347 (99) | 1337 (70) | 1330 (57) | 1326 (57) |
| no-calling | 16 | 2 | 1406 | 1447 | 19 | 1481 (108) | 1466 (121) | 1449 (134) | 1446 (102) | 1446 (72) | 1446 (62) | 1449 (60) |
| no-calling | 16 | 3 | 1556 | 1596 | 21 | 1532 (112) | 1556 (133) | 1580 (142) | 1584 (108) | 1592 (76) | 1595 (64) | 1595 (63) |
| no-calling | 16 | 4 | 1659 | 1685 | 21 | 1567 (112) | 1609 (132) | 1656 (142) | 1665 (110) | 1679 (76) | 1685 (64) | 1685 (63) |
| no-calling | 16 | 5 | 1720 | 1749 | 21 | 1593 (114) | 1651 (134) | 1713 (144) | 1724 (110) | 1736 (78) | 1747 (65) | 1750 (65) |
| no-calling | 16 | 6 | 1781 | 1798 | 21 | 1610 (114) | 1677 (132) | 1751 (145) | 1763 (110) | 1781 (79) | 1795 (66) | 1801 (66) |
| no-calling | 16 | 7 | 1919 | 1910 | 24 | 1649 (124) | 1742 (153) | 1842 (163) | 1863 (127) | 1887 (88) | 1907 (75) | 1911 (75) |
| no-calling | 16 | 8 | 2000 | 2000 | 0 | 1682 (122) | 1800 (144) | 1912 (155) | 1939 (120) | 1971 (89) | 1995 (72) | 2001 (73) |

#### Convergence: the settled ratings, the cap and the changes

| rules | hands | like | settled bias | settled sd | mean within 100 from match | within 50 from | histories within 100 at 40, % | at 160, % | pairs at the cap, matches 1..20, % | 161..320, % | change, 1..20: median / 95% | 161..320 |
|-------|-------|------|--------------|------------|----------------------------|----------------|-------------------------------|-----------|------------------------------------|-------------|-----------------------------|----------|
| classic | 8 | 1 | +75 | 47 | 32 | never | 53 | 67 | 12.0 | 11.7 | 21 / 56 | 4 / 11 |
| classic | 8 | 2 | +45 | 47 | 1 | 68 | 63 | 85 | 11.7 | 11.5 | 21 / 57 | 4 / 12 |
| classic | 8 | 3 | +53 | 52 | 1 | 1 | 62 | 79 | 12.5 | 12.4 | 22 / 62 | 4 / 12 |
| classic | 8 | 4 | +56 | 51 | 3 | 12 | 64 | 81 | 12.6 | 12.1 | 22 / 65 | 4 / 12 |
| classic | 8 | 5 | +53 | 53 | 12 | 21 | 64 | 82 | 13.1 | 12.2 | 22 / 67 | 4 / 13 |
| classic | 8 | 6 | +40 | 54 | 21 | 29 | 62 | 86 | 14.5 | 13.1 | 23 / 70 | 5 / 13 |
| classic | 8 | 7 | +29 | 57 | 26 | 36 | 59 | 87 | 17.7 | 16.1 | 24 / 75 | 5 / 15 |
| classic | 8 | 8 | -19 | 59 | 39 | 115 | 46 | 82 | 18.4 | 16.7 | 24 / 75 | 5 / 15 |
| classic | 8 | 8:classicNet=0 | +11 | 58 | 32 | 51 | 54 | 87 | 17.8 | 16.0 | 25 / 75 | 5 / 14 |
| classic | 16 | 1 | +16 | 48 | 8 | 17 | 75 | 94 | 5.5 | 5.1 | 32 / 94 | 6 / 18 |
| classic | 16 | 2 | +20 | 50 | 1 | 10 | 74 | 93 | 5.7 | 5.3 | 34 / 97 | 6 / 19 |
| classic | 16 | 3 | +13 | 52 | 1 | 1 | 72 | 92 | 6.0 | 5.8 | 34 / 101 | 7 / 20 |
| classic | 16 | 4 | +32 | 54 | 1 | 6 | 73 | 89 | 5.5 | 5.4 | 36 / 105 | 7 / 20 |
| classic | 16 | 5 | +28 | 55 | 7 | 12 | 72 | 89 | 5.8 | 5.6 | 36 / 111 | 7 / 21 |
| classic | 16 | 6 | +38 | 56 | 10 | 15 | 71 | 87 | 6.1 | 5.6 | 38 / 118 | 7 / 22 |
| classic | 16 | 7 | +16 | 63 | 14 | 20 | 62 | 89 | 8.8 | 8.2 | 40 / 133 | 8 / 25 |
| classic | 16 | 8 | -3 | 63 | 17 | 44 | 56 | 89 | 9.9 | 8.3 | 42 / 137 | 8 / 25 |
| classic | 16 | 8:classicNet=0 | +2 | 62 | 17 | 35 | 62 | 89 | 8.4 | 7.6 | 41 / 131 | 8 / 24 |
| classic-flowers | 16 | 1 | +10 | 60 | 9 | 18 | 65 | 90 | 8.8 | 8.5 | 42 / 113 | 8 / 22 |
| classic-flowers | 16 | 2 | -2 | 61 | 1 | 9 | 67 | 90 | 9.2 | 8.8 | 42 / 115 | 8 / 23 |
| classic-flowers | 16 | 3 | +15 | 63 | 1 | 1 | 63 | 89 | 9.9 | 9.7 | 42 / 121 | 8 / 24 |
| classic-flowers | 16 | 4 | +1 | 65 | 1 | 8 | 63 | 86 | 9.7 | 9.4 | 43 / 125 | 9 / 25 |
| classic-flowers | 16 | 5 | +23 | 68 | 7 | 12 | 60 | 84 | 10.6 | 10.3 | 45 / 130 | 9 / 25 |
| classic-flowers | 16 | 6 | -3 | 70 | 12 | 20 | 57 | 85 | 10.7 | 10.1 | 47 / 131 | 9 / 25 |
| classic-flowers | 16 | 7 | -0 | 73 | 17 | 40 | 54 | 82 | 13.9 | 12.4 | 50 / 140 | 10 / 26 |
| classic-flowers | 16 | 8 | -3 | 75 | 18 | 44 | 53 | 82 | 14.2 | 12.6 | 49 / 144 | 10 / 27 |
| hong-kong | 16 | 1 | +26 | 53 | 10 | 21 | 68 | 92 | 7.3 | 7.0 | 34 / 105 | 7 / 21 |
| hong-kong | 16 | 2 | +22 | 53 | 7 | 18 | 68 | 91 | 7.0 | 6.8 | 34 / 103 | 7 / 20 |
| hong-kong | 16 | 3 | +29 | 53 | 2 | 15 | 69 | 90 | 6.7 | 6.4 | 35 / 103 | 7 / 20 |
| hong-kong | 16 | 4 | +20 | 54 | 1 | 11 | 70 | 90 | 7.0 | 6.8 | 35 / 104 | 7 / 20 |
| hong-kong | 16 | 5 | +25 | 53 | 1 | 8 | 71 | 92 | 6.6 | 6.6 | 34 / 101 | 7 / 20 |
| hong-kong | 16 | 6 | +19 | 52 | 1 | 6 | 73 | 93 | 6.4 | 6.3 | 35 / 99 | 7 / 20 |
| hong-kong | 16 | 7 | -20 | 71 | 19 | 61 | 53 | 80 | 12.6 | 11.5 | 48 / 138 | 9 / 26 |
| hong-kong | 16 | 8 | -1 | 72 | 18 | 46 | 54 | 83 | 13.3 | 11.8 | 50 / 141 | 9 / 27 |
| no-one-suit | 16 | 1 | +2 | 50 | 8 | 15 | 75 | 96 | 5.1 | 4.9 | 36 / 97 | 7 / 19 |
| no-one-suit | 16 | 2 | +21 | 56 | 2 | 10 | 68 | 90 | 6.5 | 6.5 | 37 / 106 | 7 / 22 |
| no-one-suit | 16 | 3 | +14 | 58 | 1 | 1 | 68 | 90 | 6.5 | 6.5 | 39 / 112 | 8 / 22 |
| no-one-suit | 16 | 4 | -7 | 59 | 5 | 14 | 67 | 90 | 7.4 | 7.1 | 40 / 117 | 8 / 23 |
| no-one-suit | 16 | 5 | +16 | 63 | 9 | 15 | 63 | 89 | 8.4 | 7.8 | 40 / 126 | 8 / 24 |
| no-one-suit | 16 | 6 | +6 | 66 | 14 | 22 | 60 | 86 | 9.1 | 7.8 | 44 / 133 | 9 / 25 |
| no-one-suit | 16 | 7 | -4 | 65 | 16 | 36 | 60 | 87 | 8.9 | 8.0 | 45 / 131 | 9 / 24 |
| no-one-suit | 16 | 8 | -2 | 66 | 17 | 40 | 58 | 86 | 10.2 | 8.8 | 45 / 138 | 9 / 25 |
| no-east-factor | 16 | 1 | +23 | 50 | 9 | 19 | 74 | 93 | 5.6 | 5.0 | 34 / 96 | 6 / 19 |
| no-east-factor | 16 | 2 | +27 | 51 | 3 | 14 | 72 | 92 | 5.3 | 5.1 | 34 / 98 | 7 / 20 |
| no-east-factor | 16 | 3 | +12 | 53 | 1 | 1 | 73 | 94 | 5.7 | 5.6 | 35 / 102 | 7 / 20 |
| no-east-factor | 16 | 4 | +28 | 54 | 1 | 6 | 72 | 90 | 5.6 | 5.6 | 36 / 106 | 7 / 21 |
| no-east-factor | 16 | 5 | +18 | 54 | 6 | 12 | 74 | 91 | 5.6 | 5.4 | 36 / 112 | 7 / 21 |
| no-east-factor | 16 | 6 | +5 | 55 | 11 | 17 | 70 | 93 | 5.4 | 5.1 | 38 / 113 | 7 / 21 |
| no-east-factor | 16 | 7 | +14 | 65 | 15 | 24 | 63 | 86 | 9.6 | 8.5 | 43 / 138 | 8 / 25 |
| no-east-factor | 16 | 8 | -0 | 63 | 17 | 37 | 59 | 89 | 8.6 | 7.2 | 42 / 133 | 8 / 24 |
| no-calling | 16 | 1 | +28 | 57 | 10 | 34 | 64 | 88 | 9.3 | 9.1 | 39 / 107 | 7 / 21 |
| no-calling | 16 | 2 | +41 | 59 | 1 | 16 | 65 | 83 | 9.2 | 9.1 | 40 / 114 | 8 / 23 |
| no-calling | 16 | 3 | +40 | 63 | 1 | 1 | 61 | 82 | 9.8 | 9.8 | 42 / 121 | 8 / 24 |
| no-calling | 16 | 4 | +26 | 62 | 5 | 11 | 64 | 85 | 9.9 | 9.5 | 41 / 121 | 8 / 23 |
| no-calling | 16 | 5 | +29 | 65 | 8 | 13 | 64 | 84 | 10.3 | 9.7 | 43 / 127 | 8 / 24 |
| no-calling | 16 | 6 | +17 | 64 | 11 | 17 | 63 | 86 | 10.1 | 9.5 | 43 / 128 | 8 / 24 |
| no-calling | 16 | 7 | -11 | 74 | 17 | 49 | 53 | 82 | 14.8 | 13.5 | 48 / 146 | 10 / 28 |
| no-calling | 16 | 8 | -3 | 71 | 19 | 51 | 53 | 84 | 13.8 | 12.7 | 47 / 146 | 9 / 27 |
units: level 1 against three of level 8, 16 hands, seeds from 13000000, 2000 seeds; four matches a seed

#### Mixed tables, classic

classic, 8 hands: the fixed point less the account's number, +- (of the difference of the two numbers)
| like \ three computers of | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|----|----|----|----|----|----|----|----|----|
| 1 | -3 +-0 (-) | -51 +-31 (+49%) | -23 +-30 (+12%) | +11 +-30 (-4%) | +31 +-30 (-8%) | +57 +-30 (-11%) | +31 +-35 (-5%) | +72 +-26 (-10%) |
| 2 | +45 +-32 (+44%) | -6 +-0 (-) | -22 +-31 (-) | -19 +-31 (+9%) | +28 +-31 (-9%) | +50 +-31 (-12%) | +33 +-36 (-7%) | +44 +-28 (-7%) |
| 3 | +72 +-32 (+37%) | +43 +-32 (-) | -0 +-0 (-) | +4 +-30 (-3%) | +17 +-30 (-8%) | +45 +-31 (-15%) | +38 +-36 (-10%) | +55 +-28 (-11%) |
| 4 | +66 +-33 (+21%) | +5 +-33 (+2%) | -21 +-31 (-17%) | -21 +-0 (-) | -3 +-31 (-) | +12 +-31 (-7%) | +13 +-37 (-5%) | +61 +-29 (-16%) |
| 5 | +79 +-34 (+19%) | +25 +-34 (+8%) | -7 +-32 (-3%) | -1 +-32 (-) | -10 +-0 (-) | +14 +-32 (-) | +23 +-37 (-13%) | +63 +-30 (-22%) |
| 6 | +89 +-34 (+18%) | +31 +-35 (+8%) | -5 +-33 (-2%) | -12 +-33 (-7%) | +2 +-33 (-) | -5 +-0 (-) | +5 +-38 (-) | +52 +-31 (-27%) |
| 7 | +149 +-42 (+26%) | +69 +-41 (+14%) | +24 +-39 (+6%) | -5 +-38 (-2%) | +5 +-38 (+3%) | -0 +-38 (-) | +12 +-0 (-) | +46 +-36 (-41%) |
| 8 | +170 +-37 (+24%) | +77 +-35 (+13%) | +22 +-32 (+4%) | -41 +-32 (-11%) | -62 +-30 (-21%) | -34 +-30 (-18%) | -6 +-35 (-5%) | +0 +-0 (-) |

classic, 16 hands: the fixed point less the account's number, +- (of the difference of the two numbers)
| like \ three computers of | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|----|----|----|----|----|----|----|----|----|
| 1 | +0 +-0 (-) | -20 +-23 (+19%) | -29 +-23 (+13%) | -7 +-22 (+2%) | +42 +-22 (-10%) | +81 +-23 (-16%) | +16 +-27 (-3%) | +15 +-21 (-2%) |
| 2 | +40 +-24 (+39%) | -3 +-0 (-) | -27 +-23 (+23%) | -8 +-23 (+4%) | +19 +-23 (-6%) | +56 +-23 (-14%) | -22 +-27 (+4%) | +20 +-22 (-3%) |
| 3 | +49 +-24 (+22%) | +10 +-24 (+9%) | -19 +-0 (-) | -21 +-23 (-) | -4 +-23 (+2%) | +28 +-23 (-10%) | -21 +-28 (+5%) | +12 +-22 (-2%) |
| 4 | +80 +-24 (+26%) | +31 +-24 (+15%) | -5 +-23 (-) | -11 +-0 (-) | -4 +-24 (+4%) | +15 +-24 (-7%) | -2 +-28 (+1%) | +32 +-22 (-8%) |
| 5 | +78 +-26 (+19%) | +22 +-24 (+7%) | -18 +-25 (-9%) | -21 +-24 (-19%) | -19 +-0 (-) | -14 +-24 (-) | -16 +-29 (+9%) | +28 +-23 (-10%) |
| 6 | +100 +-26 (+20%) | +61 +-26 (+15%) | -12 +-25 (-4%) | -16 +-25 (-8%) | -7 +-25 (-) | -7 +-0 (-) | -11 +-29 (+11%) | +38 +-24 (-20%) |
| 7 | +192 +-33 (+32%) | +112 +-32 (+22%) | +47 +-31 (+12%) | +23 +-30 (+8%) | +16 +-30 (+9%) | +4 +-29 (+4%) | -8 +-0 (-) | +18 +-30 (-) |
| 8 | +238 +-29 (+34%) | +139 +-27 (+23%) | +62 +-26 (+13%) | +21 +-25 (+6%) | +15 +-24 (+6%) | -8 +-24 (-4%) | +6 +-29 (-) | +0 +-0 (-) |

| rules | hands | like | computers | number | their mean number | fixed point | miss | +- | of the difference |
|-------|-------|------|-----------|--------|-------------------|-------------|------|----|-------------------|
| classic | 8 | 3 | 1,5,8 | 1500 | 1671 | 1558 | +57 | 30 | -34% |
| classic | 8 | 3 | 3,5,7 | 1500 | 1699 | 1532 | +31 | 33 | -16% |
| classic | 8 | 3 | 1,1,8 | 1500 | 1536 | 1554 | +54 | 30 | - |
| classic | 8 | 6 | 1,5,8 | 1805 | 1671 | 1841 | +36 | 32 | +27% |
| classic | 8 | 6 | 3,5,7 | 1805 | 1699 | 1829 | +25 | 35 | +23% |
| classic | 8 | 6 | 1,1,8 | 1805 | 1536 | 1852 | +47 | 32 | +18% |
| classic | 16 | 3 | 1,5,8 | 1519 | 1673 | 1526 | +7 | 23 | -5% |
| classic | 16 | 3 | 3,5,7 | 1519 | 1715 | 1522 | +4 | 25 | -2% |
| classic | 16 | 3 | 1,1,8 | 1519 | 1533 | 1520 | +2 | 23 | - |
| classic | 16 | 6 | 1,5,8 | 1807 | 1673 | 1823 | +16 | 24 | +12% |
| classic | 16 | 6 | 3,5,7 | 1807 | 1715 | 1815 | +8 | 26 | - |
| classic | 16 | 6 | 1,1,8 | 1807 | 1533 | 1863 | +56 | 24 | +20% |

#### Mixed tables, the other presets (16 hands)

| rules | hands | like | computers | number | their mean number | fixed point | miss | +- | of the difference |
|-------|-------|------|-----------|--------|-------------------|-------------|------|----|-------------------|
| classic-flowers | 16 | 1 | 1,1,1 | 1300 | 1300 | 1300 | +0 | 0 | - |
| classic-flowers | 16 | 1 | 5,5,5 | 1300 | 1699 | 1297 | -3 | 29 | +1% |
| classic-flowers | 16 | 3 | 1,1,1 | 1504 | 1300 | 1626 | +122 | 32 | +60% |
| classic-flowers | 16 | 3 | 5,5,5 | 1504 | 1699 | 1517 | +13 | 30 | -7% |
| classic-flowers | 16 | 5 | 1,1,1 | 1699 | 1300 | 1883 | +184 | 33 | +46% |
| classic-flowers | 16 | 5 | 5,5,5 | 1699 | 1699 | 1700 | +1 | 0 | - |
| classic-flowers | 16 | 8 | 1,1,1 | 2000 | 1300 | 2249 | +249 | 33 | +36% |
| classic-flowers | 16 | 8 | 5,5,5 | 2000 | 1699 | 2005 | +5 | 28 | +2% |
| hong-kong | 16 | 1 | 1,1,1 | 1300 | 1300 | 1300 | +0 | 0 | - |
| hong-kong | 16 | 1 | 5,5,5 | 1300 | 1421 | 1585 | +285 | 23 | -235% |
| hong-kong | 16 | 3 | 1,1,1 | 1394 | 1300 | 1399 | +5 | 23 | - |
| hong-kong | 16 | 3 | 5,5,5 | 1394 | 1421 | 1672 | +278 | 22 | - |
| hong-kong | 16 | 5 | 1,1,1 | 1421 | 1300 | 1422 | +1 | 24 | +1% |
| hong-kong | 16 | 5 | 5,5,5 | 1421 | 1421 | 1700 | +279 | 0 | - |
| hong-kong | 16 | 8 | 1,1,1 | 2000 | 1300 | 2258 | +258 | 29 | +37% |
| hong-kong | 16 | 8 | 5,5,5 | 2000 | 1421 | 2421 | +421 | 27 | +73% |
| no-one-suit | 16 | 1 | 1,1,1 | 1300 | 1300 | 1300 | +0 | 0 | - |
| no-one-suit | 16 | 1 | 5,5,5 | 1300 | 1752 | 1181 | -119 | 26 | +26% |
| no-one-suit | 16 | 3 | 1,1,1 | 1532 | 1300 | 1691 | +159 | 30 | +69% |
| no-one-suit | 16 | 3 | 5,5,5 | 1532 | 1752 | 1434 | -98 | 27 | +44% |
| no-one-suit | 16 | 5 | 1,1,1 | 1752 | 1300 | 2024 | +272 | 32 | +60% |
| no-one-suit | 16 | 5 | 5,5,5 | 1752 | 1752 | 1700 | -52 | 0 | - |
| no-one-suit | 16 | 8 | 1,1,1 | 2000 | 1300 | 2336 | +336 | 29 | +48% |
| no-one-suit | 16 | 8 | 5,5,5 | 2000 | 1752 | 1987 | -13 | 27 | -5% |
| no-east-factor | 16 | 1 | 1,1,1 | 1300 | 1300 | 1300 | +0 | 0 | - |
| no-east-factor | 16 | 1 | 5,5,5 | 1300 | 1702 | 1298 | -2 | 23 | +0% |
| no-east-factor | 16 | 3 | 1,1,1 | 1514 | 1300 | 1588 | +74 | 24 | +35% |
| no-east-factor | 16 | 3 | 5,5,5 | 1514 | 1702 | 1498 | -16 | 23 | +9% |
| no-east-factor | 16 | 5 | 1,1,1 | 1702 | 1300 | 1832 | +130 | 25 | +32% |
| no-east-factor | 16 | 5 | 5,5,5 | 1702 | 1702 | 1700 | -2 | 0 | - |
| no-east-factor | 16 | 8 | 1,1,1 | 2000 | 1300 | 2213 | +213 | 27 | +30% |
| no-east-factor | 16 | 8 | 5,5,5 | 2000 | 1702 | 2011 | +11 | 24 | +4% |
| no-calling | 16 | 1 | 1,1,1 | 1300 | 1300 | 1300 | +0 | 0 | - |
| no-calling | 16 | 1 | 5,5,5 | 1300 | 1720 | 1292 | -8 | 27 | +2% |
| no-calling | 16 | 3 | 1,1,1 | 1556 | 1300 | 1640 | +84 | 31 | +33% |
| no-calling | 16 | 3 | 5,5,5 | 1556 | 1720 | 1552 | -4 | 29 | +2% |
| no-calling | 16 | 5 | 1,1,1 | 1720 | 1300 | 1822 | +103 | 30 | +24% |
| no-calling | 16 | 5 | 5,5,5 | 1720 | 1720 | 1700 | -20 | 0 | - |
| no-calling | 16 | 8 | 1,1,1 | 2000 | 1300 | 2161 | +161 | 32 | +23% |
| no-calling | 16 | 8 | 5,5,5 | 2000 | 1720 | 2000 | +0 | 29 | +0% |

#### Farming

| rules | hands | like | most above its number | at computers | of the difference | most below | at computers | of the difference |
|-------|-------|------|-----------------------|--------------|-------------------|------------|--------------|-------------------|
| classic | 8 | 1 | +72 | 8,8,8 | -10% | -51 | 2,2,2 | +49% |
| classic | 8 | 2 | +50 | 6,6,6 | -12% | -22 | 3,3,3 | - |
| classic | 8 | 3 | +72 | 1,1,1 | +37% | -0 | 3,3,3 | - |
| classic | 8 | 4 | +66 | 1,1,1 | +21% | -21 | 4,4,4 | - |
| classic | 8 | 5 | +79 | 1,1,1 | +19% | -10 | 5,5,5 | - |
| classic | 8 | 6 | +89 | 1,1,1 | +18% | -12 | 4,4,4 | -7% |
| classic | 8 | 7 | +149 | 1,1,1 | +26% | -5 | 4,4,4 | -2% |
| classic | 8 | 8 | +170 | 1,1,1 | +24% | -62 | 5,5,5 | -21% |
| classic | 16 | 1 | +81 | 6,6,6 | -16% | -29 | 3,3,3 | +13% |
| classic | 16 | 2 | +56 | 6,6,6 | -14% | -27 | 3,3,3 | +23% |
| classic | 16 | 3 | +49 | 1,1,1 | +22% | -21 | 4,4,4 | - |
| classic | 16 | 4 | +80 | 1,1,1 | +26% | -11 | 4,4,4 | - |
| classic | 16 | 5 | +78 | 1,1,1 | +19% | -21 | 4,4,4 | -19% |
| classic | 16 | 6 | +100 | 1,1,1 | +20% | -16 | 4,4,4 | -8% |
| classic | 16 | 7 | +192 | 1,1,1 | +32% | -8 | 7,7,7 | - |
| classic | 16 | 8 | +238 | 1,1,1 | +34% | -8 | 6,6,6 | -4% |
| classic-flowers | 16 | 1 | +0 | 1,1,1 | - | -3 | 5,5,5 | +1% |
| classic-flowers | 16 | 3 | +122 | 1,1,1 | +60% | +13 | 5,5,5 | -7% |
| classic-flowers | 16 | 5 | +184 | 1,1,1 | +46% | +1 | 5,5,5 | - |
| classic-flowers | 16 | 8 | +249 | 1,1,1 | +36% | +5 | 5,5,5 | +2% |
| hong-kong | 16 | 1 | +285 | 5,5,5 | -235% | +0 | 1,1,1 | - |
| hong-kong | 16 | 3 | +278 | 5,5,5 | - | +5 | 1,1,1 | - |
| hong-kong | 16 | 5 | +279 | 5,5,5 | - | +1 | 1,1,1 | +1% |
| hong-kong | 16 | 8 | +421 | 5,5,5 | +73% | +258 | 1,1,1 | +37% |
| no-one-suit | 16 | 1 | +0 | 1,1,1 | - | -119 | 5,5,5 | +26% |
| no-one-suit | 16 | 3 | +159 | 1,1,1 | +69% | -98 | 5,5,5 | +44% |
| no-one-suit | 16 | 5 | +272 | 1,1,1 | +60% | -52 | 5,5,5 | - |
| no-one-suit | 16 | 8 | +336 | 1,1,1 | +48% | -13 | 5,5,5 | -5% |
| no-east-factor | 16 | 1 | +0 | 1,1,1 | - | -2 | 5,5,5 | +0% |
| no-east-factor | 16 | 3 | +74 | 1,1,1 | +35% | -16 | 5,5,5 | +9% |
| no-east-factor | 16 | 5 | +130 | 1,1,1 | +32% | -2 | 5,5,5 | - |
| no-east-factor | 16 | 8 | +213 | 1,1,1 | +30% | +11 | 5,5,5 | +4% |
| no-calling | 16 | 1 | +0 | 1,1,1 | - | -8 | 5,5,5 | +2% |
| no-calling | 16 | 3 | +84 | 1,1,1 | +33% | -4 | 5,5,5 | +2% |
| no-calling | 16 | 5 | +103 | 1,1,1 | +24% | -20 | 5,5,5 | - |
| no-calling | 16 | 8 | +161 | 1,1,1 | +23% | +0 | 5,5,5 | +0% |

classic farming, 8 hands: the most any account gains over its number is +170 (level 8 at computers 1,1,1): above 100
classic farming, 16 hands: the most any account gains over its number is +238 (level 8 at computers 1,1,1): above 100

#### Mixed tables off by more than 20 percent

| rules | hands | tables with a difference of a level or more | off by more than 20% | lowest miss of those, % | highest |
|-------|-------|---------------------------------------------|----------------------|-------------------------|---------|
| classic | 8 | 53 | 13 | -41 | +49 |
| classic | 16 | 54 | 9 | -20 | +39 |
| classic-flowers | 16 | 6 | 3 | -7 | +60 |
| hong-kong | 16 | 4 | 3 | -235 | +73 |
| no-one-suit | 16 | 6 | 5 | -5 | +69 |
| no-east-factor | 16 | 6 | 3 | +0 | +35 |
| no-calling | 16 | 6 | 3 | +0 | +33 |

#### Four accounts

The four rotations keep the order round the table, so two accounts of one level differ by who sits before and after each of them.

| hands | table | like | number less the table's mean number | margin at this table | +- | 75 margin / U | settled rating less the table's mean | sd | of 75 margin / U | of the numbers |
|-------|-------|------|-------------------------------------|----------------------|----|---------------|--------------------------------------|----|------------------|----------------|
| 8 | 1,3,5,8 | 1 | -325 | -35.79 | 1.66 | -340 | -310 | 37 | 91% | 95% |
| 8 | 1,3,5,8 | 3 | -128 | -16.34 | 1.79 | -155 | -133 | 40 | 86% | 104% |
| 8 | 1,3,5,8 | 5 | +82 | +3.63 | 2.00 | +34 | +48 | 44 | - | - |
| 8 | 1,3,5,8 | 8 | +372 | +48.50 | 2.70 | +460 | +396 | 53 | 86% | 106% |
| 8 | 5,6,7,8 | 5 | -140 | -13.99 | 1.84 | -133 | -103 | 41 | 78% | 73% |
| 8 | 5,6,7,8 | 6 | -46 | -8.38 | 1.94 | -80 | -56 | 43 | 70% | - |
| 8 | 5,6,7,8 | 7 | +37 | +5.19 | 2.26 | +49 | +23 | 47 | - | - |
| 8 | 5,6,7,8 | 8 | +149 | +17.18 | 2.35 | +163 | +136 | 48 | 83% | 91% |
| 8 | 1,1,8,8 | 1 | -348 | -38.74 | 1.87 | -368 | -325 | 40 | 88% | 93% |
| 8 | 1,1,8,8 | 1 | -348 | -44.92 | 1.86 | -426 | -384 | 39 | 90% | 110% |
| 8 | 1,1,8,8 | 8 | +348 | +36.86 | 2.69 | +350 | +320 | 54 | 92% | 92% |
| 8 | 1,1,8,8 | 8 | +348 | +46.80 | 2.84 | +444 | +389 | 55 | 88% | 112% |
| 16 | 1,3,5,8 | 1 | -334 | -33.35 | 1.22 | -316 | -311 | 40 | 98% | 93% |
| 16 | 1,3,5,8 | 3 | -116 | -17.77 | 1.26 | -169 | -162 | 43 | 96% | 140% |
| 16 | 1,3,5,8 | 5 | +84 | +3.46 | 1.38 | +33 | +41 | 48 | - | - |
| 16 | 1,3,5,8 | 8 | +366 | +47.66 | 1.88 | +452 | +432 | 59 | 95% | 118% |
| 16 | 5,6,7,8 | 5 | -140 | -14.23 | 1.38 | -135 | -126 | 45 | 94% | 90% |
| 16 | 5,6,7,8 | 6 | -51 | -6.41 | 1.49 | -61 | -54 | 47 | 88% | - |
| 16 | 5,6,7,8 | 7 | +49 | +4.25 | 1.59 | +40 | +34 | 51 | - | - |
| 16 | 5,6,7,8 | 8 | +142 | +16.39 | 1.68 | +156 | +146 | 53 | 94% | 103% |
| 16 | 1,1,8,8 | 1 | -350 | -40.20 | 1.32 | -381 | -368 | 42 | 97% | 105% |
| 16 | 1,1,8,8 | 1 | -350 | -44.37 | 1.32 | -421 | -407 | 43 | 97% | 116% |
| 16 | 1,1,8,8 | 8 | +350 | +37.50 | 1.91 | +356 | +345 | 61 | 97% | 99% |
| 16 | 1,1,8,8 | 8 | +350 | +47.07 | 1.97 | +447 | +430 | 62 | 96% | 123% |

- 8 hands, 1,3,5,8: the mean rating of the table over matches 161..320 is 1500
- 8 hands, 5,6,7,8: the mean rating of the table over matches 161..320 is 1500
- 8 hands, 1,1,8,8: the mean rating of the table over matches 161..320 is 1500
- 16 hands, 1,3,5,8: the mean rating of the table over matches 161..320 is 1500
- 16 hands, 5,6,7,8: the mean rating of the table over matches 161..320 is 1500
- 16 hands, 1,1,8,8: the mean rating of the table over matches 161..320 is 1500

#### The pair and the variants

The first row of each group is the owner's pair; the last row is counted at 8 hands only.

| numbers | hands | like | fixed point less the number | settled bias | settled sd | mean within 100 from match | within 50 from | within 100 at 40, % | at 160, % | at the cap, 1..20, % | 161..320, % | change, 1..20: median / 95% | 161..320 |
|---------|-------|------|-----------------------------|--------------|------------|----------------------------|----------------|---------------------|-----------|----------------------|-------------|-----------------------------|----------|
| the pair: k 0.02, cap 1500 | 8 | 1 | +72 | +75 | 47 | 32 | never | 53 | 67 | 12.0 | 11.7 | 21 / 56 | 4 / 11 |
| the pair: k 0.02, cap 1500 | 8 | 3 | +55 | +53 | 52 | 1 | 1 | 62 | 79 | 12.5 | 12.4 | 22 / 62 | 4 / 12 |
| the pair: k 0.02, cap 1500 | 8 | 5 | +63 | +53 | 53 | 12 | 21 | 64 | 82 | 13.1 | 12.2 | 22 / 67 | 4 / 13 |
| the pair: k 0.02, cap 1500 | 8 | 8 | +0 | -19 | 59 | 39 | 115 | 46 | 82 | 18.4 | 16.7 | 24 / 75 | 5 / 15 |
| the pair: k 0.02, cap 1500 | 16 | 1 | +15 | +16 | 48 | 8 | 17 | 75 | 94 | 5.5 | 5.1 | 32 / 94 | 6 / 18 |
| the pair: k 0.02, cap 1500 | 16 | 3 | +12 | +13 | 52 | 1 | 1 | 72 | 92 | 6.0 | 5.8 | 34 / 101 | 7 / 20 |
| the pair: k 0.02, cap 1500 | 16 | 5 | +28 | +28 | 55 | 7 | 12 | 72 | 89 | 5.8 | 5.6 | 36 / 111 | 7 / 21 |
| the pair: k 0.02, cap 1500 | 16 | 8 | +0 | -3 | 63 | 17 | 44 | 56 | 89 | 9.9 | 8.3 | 42 / 137 | 8 / 25 |
| k 0.03, cap 1500 | 8 | 1 | +72 | +74 | 53 | 32 | never | 53 | 68 | 12.0 | 11.8 | 21 / 56 | 6 / 17 |
| k 0.03, cap 1500 | 8 | 3 | +55 | +54 | 59 | 1 | 1 | 62 | 77 | 12.5 | 12.4 | 22 / 62 | 7 / 18 |
| k 0.03, cap 1500 | 8 | 5 | +63 | +59 | 60 | 12 | 21 | 64 | 77 | 13.1 | 12.2 | 22 / 67 | 7 / 19 |
| k 0.03, cap 1500 | 8 | 8 | +0 | -7 | 68 | 39 | 90 | 46 | 83 | 18.4 | 16.7 | 24 / 75 | 8 / 22 |
| k 0.03, cap 1500 | 16 | 1 | +15 | +15 | 59 | 8 | 17 | 78 | 90 | 5.5 | 5.1 | 32 / 94 | 9 / 28 |
| k 0.03, cap 1500 | 16 | 3 | +12 | +13 | 63 | 1 | 1 | 76 | 88 | 6.0 | 5.8 | 34 / 101 | 10 / 30 |
| k 0.03, cap 1500 | 16 | 5 | +28 | +28 | 67 | 7 | 12 | 74 | 82 | 5.8 | 5.6 | 36 / 111 | 11 / 31 |
| k 0.03, cap 1500 | 16 | 8 | +0 | -1 | 78 | 17 | 35 | 61 | 82 | 9.9 | 8.4 | 42 / 137 | 12 / 37 |
| k 0.02, cap 1000 | 8 | 1 | +98 | +102 | 43 | 309 | never | 43 | 47 | 24.8 | 25.1 | 18 / 46 | 3 / 9 |
| k 0.02, cap 1000 | 8 | 3 | +83 | +77 | 48 | 1 | 1 | 61 | 68 | 27.6 | 27.0 | 19 / 49 | 4 / 10 |
| k 0.02, cap 1000 | 8 | 5 | +78 | +61 | 49 | 13 | 23 | 72 | 82 | 28.4 | 26.0 | 19 / 50 | 4 / 10 |
| k 0.02, cap 1000 | 8 | 8 | +0 | -33 | 53 | 73 | 172 | 39 | 77 | 34.3 | 30.1 | 21 / 50 | 4 / 10 |
| k 0.02, cap 1000 | 16 | 1 | +35 | +36 | 44 | 11 | 52 | 71 | 92 | 15.2 | 14.7 | 30 / 80 | 6 / 16 |
| k 0.02, cap 1000 | 16 | 3 | +31 | +32 | 47 | 1 | 1 | 74 | 92 | 16.5 | 16.1 | 31 / 85 | 6 / 17 |
| k 0.02, cap 1000 | 16 | 5 | +43 | +42 | 51 | 7 | 12 | 75 | 88 | 17.2 | 16.0 | 33 / 93 | 7 / 18 |
| k 0.02, cap 1000 | 16 | 8 | +0 | -5 | 57 | 20 | 63 | 55 | 92 | 23.6 | 20.9 | 38 / 100 | 7 / 20 |
| k 0.03, cap 1000 (slice 1) | 8 | 1 | +98 | +100 | 48 | 178 | never | 43 | 49 | 24.8 | 25.1 | 18 / 46 | 5 / 14 |
| k 0.03, cap 1000 (slice 1) | 8 | 3 | +83 | +80 | 53 | 1 | 1 | 61 | 65 | 27.6 | 27.0 | 19 / 49 | 6 / 15 |
| k 0.03, cap 1000 (slice 1) | 8 | 5 | +78 | +69 | 54 | 13 | 23 | 72 | 77 | 28.4 | 25.9 | 19 / 50 | 6 / 15 |
| k 0.03, cap 1000 (slice 1) | 8 | 8 | +0 | -17 | 59 | 62 | 126 | 39 | 85 | 34.3 | 30.1 | 21 / 50 | 7 / 15 |
| k 0.03, cap 1000 (slice 1) | 16 | 1 | +35 | +36 | 54 | 11 | 42 | 74 | 88 | 15.2 | 14.7 | 30 / 80 | 8 / 24 |
| k 0.03, cap 1000 (slice 1) | 16 | 3 | +31 | +32 | 58 | 1 | 1 | 77 | 87 | 16.5 | 16.1 | 31 / 85 | 9 / 25 |
| k 0.03, cap 1000 (slice 1) | 16 | 5 | +43 | +43 | 62 | 7 | 12 | 76 | 81 | 17.2 | 16.1 | 33 / 93 | 10 / 27 |
| k 0.03, cap 1000 (slice 1) | 16 | 8 | +0 | -2 | 69 | 20 | 49 | 60 | 85 | 23.6 | 20.9 | 38 / 100 | 11 / 30 |
| the pair, a short match counted whole in the first 20 | 8 | 1 | +72 | +79 | 45 | 78 | never | 45 | 62 | 12.0 | 11.7 | 21 / 56 | 4 / 11 |
| the pair, a short match counted whole in the first 20 | 8 | 3 | +55 | +51 | 50 | 1 | 1 | 73 | 83 | 12.5 | 12.4 | 22 / 62 | 4 / 12 |
| the pair, a short match counted whole in the first 20 | 8 | 5 | +63 | +44 | 51 | 12 | 22 | 71 | 90 | 13.1 | 12.2 | 22 / 67 | 4 / 13 |
| the pair, a short match counted whole in the first 20 | 8 | 8 | +0 | -37 | 58 | 113 | 195 | 20 | 70 | 18.4 | 16.8 | 24 / 75 | 5 / 15 |

## Computers far below an account count for less

The owner's point 6: if the gain stays above a level, limit what computers far below an account count for. **It does** ("What the run says"): the classic farming figure of the pair on the new levels is **+238 at 16 hands and +170 at 8 hands** (level 8 at three level-1 computers; the figure is the most any account gains over its number by the table it chooses, and "above a level" is above 100). **So the limit is needed.** This paragraph was written before any variant of the limit was played.

### Fixed before the run of the limit

**The rule:** in a match, a pair of an account against a **computer** (a seat that does not move) whose rating is `G` or more below the account's own **does not count**: it is in no pair, so it adds nothing to the sum of the corrections (the divisor is still 3), and an account with no counted opponent left has no change and no rated match (the existing contract). A deserter and a stayer are treated alike, their weights unchanged. People are never limited, only computers. `PointRatingTuning::farOpponentGap`, `G`; the room uses the default; 0 is no limit.

**The values:** `G` in {300, 400, 500, 600}, and 0 (no limit) as the baseline, which are the numbers of "What the run says" played again.

**The cases** (`ArenaPointRatingTest.DISABLED_TheLimitOnFarComputers`, the same seeds, tables, computers at their table value and the same matches as the second run; the other tuning is the pair, `k` 0.02 / cap 1500 / loss 1000, nothing else moved): the classic grid of every level against three computers of every level at both lengths, the six mixed tables of accounts 3 and 6, and the accounts 1, 3, 5, 8 against three level-8 computers at both lengths (the settled bias, the sd and when the mean is within 100). The other presets and the four accounts are not played again: four accounts have no computer in a pair, and the unit of a preset does not depend on the limit.

**The reading, fixed here:** a value of `G` is **good** when (a) the classic farming figure is 100 or less at both lengths, and (b) at the unmixed tables (the three level-8 computers) the settled bias of each of the accounts 1, 3, 5, 8 at each length is within 25 rating of what the run without a limit found (16 hands: +16, +13, +28, -3; 8 hands: +75, +53, +53, -19). **The rule takes the smallest good value** of the four. If none is good, the numbers are reported and the owner decides the mechanism; no other rule is tried.

**Not measured:** the other presets under the limit; real people's play; a limit measured in levels of the computer rather than in rating.

### What the run of the limit says

**The run.** 2026-12-06, the Release build of the working copy of WP 9, 24 threads at normal priority, `ArenaPointRatingTest.DISABLED_TheLimitOnFarComputers` alone, exit 0, 762 s (12.7 minutes; the matches of the grids were played again). The row of `G` = 0 repeats the second run to the digit (+170 and +238, 13 and 9 defect tables, the same settled biases), so the matches and the method are the same.

**By the reading fixed before the run the smallest good value is `G` = 300:** the farming figure falls from +170 / +238 (8 / 16 hands) to **+75 / +81**, and no settled bias at the three level-8 computers moves by more than 7 rating (the reading allowed 25). 400, 500 and 600 are good too (+75 / +81, +79 / +81, +89 / +93). **`kFarComputerGap` is 300** (`PointRating.h`; the room and `PointRatingTuning{}` use it).

What it costs, which the reading did not ask about and the owner may weigh:

- **More tables are off by more than 20 percent of the difference of their numbers:** 21 of 53 at 8 hands and 14 of 54 at 16 hands at `G` 300, against 13 and 9 without a limit; 500 gives 13 and 6, 600 gives 11 and 5. An account that stands `G` or more above all three computers of a table no longer moves there, so three weak computers hold a strong account at their best rating plus `G`, under its number: the opposite error to farming (the lowest misses are -57 percent of the difference at 300, -29 at 500).
- **An account that plays like level 8 at three level-8 computers wanders more at 16 hands: sd 78 instead of 63 at 300** (68 at 400, 65 at 500, 63 at 600); an account at 2000 sometimes drifts 300 above them, and the pairs against them stop counting until it falls back. The settled bias does not move.
- **What is most gained over its number** by an account of any level is under 100 with all four values: +75 / +81 at 300 and 400, +79 / +81 at 500, +89 / +93 at 600. The largest cell is no longer level 8 at three level-1 computers: it is level 1 at three level-6 computers at 16 hands (+81, a miss of the grid, not farming) and level 6 at the table 1,1,8 at 8 hands (+75).

The reading chose 300 and it is kept. **If the owner would rather have fewer defect tables and a quieter top, 500 is the next value that does not move the unmixed tables (+79 / +81, 13 and 6 defect tables, sd 65): the constant is one line.**

| limit G | hands | farming figure | at account | at computers | tables of a level or more | off by more than 20% | lowest, % | highest |
|---------|-------|----------------|------------|--------------|---------------------------|----------------------|-----------|---------|
| 0 | 8 | +170 | 8 | 1,1,1 | 53 | 13 | -41 | +49 |
| 0 | 16 | +238 | 8 | 1,1,1 | 54 | 9 | -20 | +39 |
| 300 | 8 | +75 | 6 | 1,1,8 | 53 | 21 | -57 | +49 |
| 300 | 16 | +81 | 1 | 6,6,6 | 54 | 14 | -57 | +39 |
| 400 | 8 | +75 | 6 | 1,1,8 | 53 | 17 | -43 | +49 |
| 400 | 16 | +81 | 1 | 6,6,6 | 54 | 11 | -43 | +39 |
| 500 | 8 | +79 | 5 | 1,1,1 | 53 | 13 | -41 | +49 |
| 500 | 16 | +81 | 1 | 6,6,6 | 54 | 6 | -29 | +39 |
| 600 | 8 | +89 | 6 | 1,1,1 | 53 | 11 | -41 | +49 |
| 600 | 16 | +93 | 6 | 1,1,1 | 54 | 5 | -20 | +39 |

The most an account of each level gains over its number (the grid and the six mixed tables):

| limit G | hands | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 |
|---------|-------|---|---|---|---|---|---|---|---|
| 0 | 8 | +72 | +50 | +72 | +66 | +79 | +89 | +149 | +170 |
| 0 | 16 | +81 | +56 | +49 | +80 | +78 | +100 | +192 | +238 |
| 300 | 8 | +72 | +50 | +72 | +61 | +63 | +75 | +46 | +0 |
| 300 | 16 | +81 | +56 | +49 | +32 | +28 | +40 | +18 | +6 |
| 400 | 8 | +72 | +50 | +72 | +66 | +63 | +75 | +46 | +0 |
| 400 | 16 | +81 | +56 | +49 | +80 | +28 | +40 | +23 | +15 |
| 500 | 8 | +72 | +50 | +72 | +66 | +79 | +75 | +46 | +0 |
| 500 | 16 | +81 | +56 | +49 | +80 | +78 | +61 | +47 | +21 |
| 600 | 8 | +72 | +50 | +72 | +66 | +79 | +89 | +69 | +22 |
| 600 | 16 | +81 | +56 | +49 | +80 | +78 | +93 | +92 | +62 |

At three level-8 computers, accounts 1, 3, 5, 8: the settled bias, its sd, the first match after which the mean is within 100 of the number, the share of histories within 100 at match 40:

| limit G | hands | like | settled bias | sd | within 100 from match | at 40, % |
|---------|-------|------|--------------|----|-----------------------|----------|
| 0 | 8 | 1 | +75 | 47 | 32 | 53 |
| 0 | 8 | 3 | +53 | 52 | 1 | 62 |
| 0 | 8 | 5 | +53 | 53 | 12 | 64 |
| 0 | 8 | 8 | -19 | 59 | 39 | 46 |
| 0 | 16 | 1 | +16 | 48 | 8 | 75 |
| 0 | 16 | 3 | +13 | 52 | 1 | 72 |
| 0 | 16 | 5 | +28 | 55 | 7 | 72 |
| 0 | 16 | 8 | -3 | 63 | 17 | 56 |
| 300 | 8 | 1 | +75 | 47 | 32 | 53 |
| 300 | 8 | 3 | +53 | 52 | 1 | 62 |
| 300 | 8 | 5 | +53 | 53 | 12 | 64 |
| 300 | 8 | 8 | -18 | 61 | 39 | 46 |
| 300 | 16 | 1 | +16 | 48 | 8 | 75 |
| 300 | 16 | 3 | +13 | 52 | 1 | 72 |
| 300 | 16 | 5 | +28 | 55 | 7 | 72 |
| 300 | 16 | 8 | +4 | 78 | 17 | 56 |
| 400 | 8 | 1 | +75 | 47 | 32 | 53 |
| 400 | 8 | 3 | +53 | 52 | 1 | 62 |
| 400 | 8 | 5 | +53 | 53 | 12 | 64 |
| 400 | 8 | 8 | -19 | 59 | 39 | 46 |
| 400 | 16 | 1 | +16 | 48 | 8 | 75 |
| 400 | 16 | 3 | +13 | 52 | 1 | 72 |
| 400 | 16 | 5 | +28 | 55 | 7 | 72 |
| 400 | 16 | 8 | -1 | 68 | 17 | 56 |
| 500 | 8 | 1 | +75 | 47 | 32 | 53 |
| 500 | 8 | 3 | +53 | 52 | 1 | 62 |
| 500 | 8 | 5 | +53 | 53 | 12 | 64 |
| 500 | 8 | 8 | -19 | 59 | 39 | 46 |
| 500 | 16 | 1 | +16 | 48 | 8 | 75 |
| 500 | 16 | 3 | +13 | 52 | 1 | 72 |
| 500 | 16 | 5 | +28 | 55 | 7 | 72 |
| 500 | 16 | 8 | -2 | 65 | 17 | 56 |
| 600 | 8 | 1 | +75 | 47 | 32 | 53 |
| 600 | 8 | 3 | +53 | 52 | 1 | 62 |
| 600 | 8 | 5 | +53 | 53 | 12 | 64 |
| 600 | 8 | 8 | -19 | 59 | 39 | 46 |
| 600 | 16 | 1 | +16 | 48 | 8 | 75 |
| 600 | 16 | 3 | +13 | 52 | 1 | 72 |
| 600 | 16 | 5 | +28 | 55 | 7 | 72 |
| 600 | 16 | 8 | -3 | 63 | 17 | 56 |

The verdict by the reading fixed before the run:

| limit G | farming at 8 hands | at 16 hands | the largest move of a settled bias | verdict |
|---------|--------------------|-------------|------------------------------------|---------|
| 0 | +170 | +238 | 0 | the run of the pair |
| 300 | +75 | +81 | 7 | good |
| 400 | +75 | +81 | 1 | good |
| 500 | +79 | +81 | 1 | good |
| 600 | +89 | +93 | 0 | good |

the smallest good value: 300
