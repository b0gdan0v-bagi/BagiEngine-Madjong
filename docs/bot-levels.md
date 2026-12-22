# The levels in even steps

The owner's scale (entry `mahjong-bot-levels-elo`): level 8 is the strongest computer, one level is **8 points a hand** worse than the next one, level 1 is 56 points a hand below level 8, and the rating of a computer is `2000 - 100 * (8 - level)` (`docs/rating-by-points.md`). This page holds the rule that decides whether a set of seven profiles is that scale, the scouting that picked the profiles, and the table old number - new number. "The rule" is written before any judged seed is played and is not changed after; a later row says so.

## The speed and the estimates

Measured on 2000 seeds from 4000, the classic rules, `--others=8` (three networks), `--jobs=12` at below-normal priority on the i7-13700K of the owner's PC: **34.5 s for ten focus players** (today's 1..8, `normal`, `8:classicNet=0`), 2.7 s for one. The three network seats make a seat's hand dearer than a Normal table, but the cost is in the focus players, so one focus player on 40 000 seeds is about 1 minute.

| Run | Plays | Estimate |
|-----|-------|----------|
| scouting round of 10 players, 40 000 seeds | one stretch | about 11 minutes |
| the confirmation of seven profiles, 100 000 seeds | one stretch | about 20 minutes |
| WP 4: the judged ranges, 7 levels x 50 000 seeds, once per range | two ranges, one process each | about 10 minutes a range, **20 minutes in all** (the owner's plan said 1.5 to 3.5 hours; the machine is faster than that estimate) |

Measured in the scouting: seven players on 100 000 seeds took 988 s, so a range of 7 x 50 000 seeds is about 8 minutes; the whole scouting (six runs, 59 players in all, on the two stretches) took about 1 hour 15 minutes.

## The rule

Written first, before any judged number. The rule decides whether the seven profiles are in even steps.

- **(a) The target** of level `N` is `-8 * (8 - N)` points a hand against three level-8 seats: level 7 -8, 6 -16, 5 -24, 4 -32, 3 -40, 2 -48, 1 -56; level 8 is 0 by definition.
- **(b) The measure.** `x(N)` is the mean points a hand of a seat of level `N` over the seeds of a range, the classic rules, `--others=8` (three networks, level 8 as it stands), the four rotations of a seed being one unit. The arena prints it as `pointsPerHand` with its 95 % interval.
- **(c) The verdict.** Each of the seven steps `s(N) = x(N+1) - x(N)` (with `x(8) = 0`) is **within 20 % of 8, that is in 6.4..9.6, on both judged ranges** (the point estimates). The half of the 95 % interval of every `x(N)` is printed beside it and is **not** a condition: it is 3.5 to 4.2 at 2000 seeds for every level (a measured fact of the scouting) and goes as one over the root of the seeds, so about 0.75 at 50 000 seeds; a condition "under 0.4" cannot be met by any level at the owner's 50 000 seeds. A step whose estimate lies inside the window by less than the root of the sum of the squares of the two halves is called marginal in the verdict.
- **(d) The ranges.** **Decision 960 000 000 and confirmation 970 000 000, 50 000 seeds each**, played once each; and two spare ranges **980 000 000 and 990 000 000**, played only if (e) says so. They are in `tools/arena_project/seed_ranges.json` as judged before the first is played; the spare pair is listed when it is played.
- **(e) A failed step.** If a step is outside the window on either range, the judged ranges are spent: the profile is re-tuned on the scouting seeds only (never on a judged seed) and the spare pair is played. A second failure stops the work and is reported with the numbers (the owner decides); nothing is tuned on a third pair.
- **(f) What may be tuned.** Only `skipAcceptancePercent`, `skipClaimPercent`, `skipDeclarationPercent` and `takeValueClaimsAtEqualShanten`, on the Normal profile (the new level 6) or as one of today's profiles 2, 3, 4, 6 stands; no new playing code; `classicNet` only on level 8. **`skipDeclarationPercent` is at most 45 in every new profile** (the owner's point 6: today's level 1 passes 85 % of its declarations, which is what made the mixed tables farmable).
- **(g) The command** that repeats a range byte for byte: `build/windows-clang-release/bin/BagiMahjongArena.exe --rules=classic --focus=1,2,3,4,5,6,7 --others=8 --first=960000000 --seeds=50000 --jobs=12 --json` (and `--first=970000000`), the numbers `1`..`7` being the new levels as they are in the code of WP 2 and `8` the others. The judged run is played in WP 4, after the profiles are in the code.
- **(h) The conversion.** Each old level is measured the same way (the build of WP 1, scouting seeds) and is converted to **the new level whose target of (a) is nearest to its own `x`** (a tie goes to the stronger level; the conversion is monotone). Level 8 and the numbers 9 and 10 of older data go to 8.
- **(i) What the scouting is.** The tuning is done on stretch A and the chosen profiles are confirmed on stretch B (see "Scouting"), both non-judged and both outside every judged range of `seed_ranges.json`. A profile is chosen when its steps on A are in 7.2..8.8 (a window of 10 %, which leaves room for the noise of a judged range) and on B in the window of (c).

## Scouting

Played in WP 1, after "The rule" was written and with no judged seed. **Two stretches**, both `judged: false` in `tools/arena_project/seed_ranges.json` and outside every other range: **A = 15 000 000, 40 000 seeds** (where the profiles were tuned) and **B = 16 000 000, 100 000 seeds** (where the chosen ones were confirmed, once, with nothing changed after). The plan of the entry said 20 000 seeds from 4000 on and a second stretch "first 30000"; the half interval of a level is 1.1 at 20 000 seeds and a step is to be read to under a point, and the arena is faster than that plan's estimate, so the stretches are larger and new. All rounds: the classic rules, `--others=8` (three networks), `--jobs=12` at below-normal priority, `build/windows-clang-release/bin/BagiMahjongArena.exe --rules=classic --focus=<the list of the round> --others=8 --first=<A or B> --seeds=<its size> --jobs=12 --json`. `a/d/c` below is `skipAcceptancePercent/skipDeclarationPercent/skipClaimPercent`; `normal` and `6` are the profiles of today's build; "no value claims" is `takeValueClaimsAtEqualShanten=0`. `x` is points a hand, `+-` the half of the 95 % interval, `win` the percent of hands won.

### Today's levels (the old numbers), measured

The build of WP 1: the numbers `1`..`8` are still the old levels. Stretch A (round 1, 40 000 seeds) and stretch B (50 000 of its seeds, 16 000 000 on). Level 8 against three of itself is 0 by the zero sum.

| Old level | x on A | +- | x on B | +- | pooled | win on A (%) |
|-----------|--------|----|--------|----|--------|--------------|
| `1` | -75.44 | 0.78 | -75.40 | 0.70 | -75.42 | 9.2 |
| `2` | -51.48 | 0.81 | -51.29 | 0.73 | -51.37 | 17.0 |
| `3` | -35.32 | 0.82 | -34.68 | 0.73 | -34.97 | 22.0 |
| `4` | -22.47 | 0.83 | -22.17 | 0.74 | -22.31 | 26.4 |
| `5` = `normal` | -11.27 | 0.82 | -11.23 | 0.73 | -11.25 | 30.0 |
| `6` | -5.27 | 0.94 | -5.60 | 0.84 | -5.45 | 25.1 |
| `7` | -4.32 | 0.95 | -5.06 | 0.85 | -4.73 | 24.0 |
| `8` | 0 | | | | | 24.7 |
| `8:classicNet=0` (level 8 without the network) | -2.45 | 0.92 | -3.33 | 0.82 | -2.82 | 26.7 |

Two facts that shape the new scale. **Normal (old 5) is already weaker than the new level 7 by 3 points a hand and stronger than the new 6 by 5**, so no new level is Normal as it stands: the new 6 and 7 are weakened by a skip (below). **Old 6 and 7 are within the noise of each other** (and the network's level 8 is only 4 to 5 points above them), so one profile, today's 6, serves for the new 7.

### The rounds on A

Round 1 is the table above. Rounds 2 to 4 played the candidates below (the commands in the order of the rows; times: round 2 14 players 883 s, round 3 15 players 876 s, round 4 5 players 282 s, round 1 about 14 minutes). **Candidates of a level were picked on A only.**

| Candidate | x | +- | win (%) |
|-----------|---|----|---------|
| 6 6/0/0 | -6.93 | 0.95 | 24.6 |
| 6 10/0/0 | -8.04 | 0.95 | 24.2 |
| 6 12/0/0 | -8.24 | 0.95 | 24.0 |
| 6 12/0/4 | -8.91 | 0.96 | 23.7 |
| 6 0/15/0 | -7.83 | 0.93 | 24.3 |
| 6 0/0/8 | -7.31 | 0.95 | 24.5 |
| normal 6/0/0 | -13.32 | 0.82 | 29.4 |
| normal 12/0/0 | -14.79 | 0.83 | 28.8 |
| normal 0/15/0 | -13.92 | 0.81 | 29.1 |
| normal 0/0/8 | -14.80 | 0.83 | 29.0 |
| normal 10/10/5 | -17.75 | 0.82 | 27.9 |
| normal 14/14/7 | -20.05 | 0.82 | 27.1 |
| normal 18/0/0 | -15.78 | 0.83 | 28.4 |
| normal 17/23/10 | -23.83 | 0.82 | 25.9 |
| normal 24/34/14 | -29.83 | 0.82 | 23.9 |
| normal 26/36/15 | -31.08 | 0.82 | 23.5 |
| normal 26/37/15 | -31.46 | 0.82 | 23.3 |
| normal 27/37/15 | -31.66 | 0.82 | 23.3 |
| normal 26/37/16 | -31.86 | 0.82 | 23.2 |
| normal 27/38/16 | -32.37 | 0.83 | 23.0 |
| normal 33/45/20 | -37.33 | 0.82 | 21.3 |
| normal 38/45/23 | -39.10 | 0.83 | 20.7 |
| normal 39/45/24 | -39.70 | 0.82 | 20.5 |
| normal 40/45/24 | -39.83 | 0.82 | 20.4 |
| normal 41/45/25 | -40.33 | 0.82 | 20.3 |
| normal 45/45/27 no value claims | -42.86 | 0.82 | 19.8 |
| normal 55/45/32 no value claims | -45.98 | 0.82 | 18.5 |
| normal 60/45/35 no value claims | -47.87 | 0.82 | 17.8 |
| normal 62/45/38 no value claims | -49.24 | 0.82 | 17.4 |
| normal 75/45/35 no value claims | -49.92 | 0.82 | 16.7 |
| normal 75/45/60 no value claims | -60.80 | 0.81 | 13.5 |
| normal 90/45/45 no value claims | -55.81 | 0.80 | 14.4 |
| normal 100/45/60 no value claims | -63.43 | 0.80 | 11.8 |
| normal 100/45/100 no value claims | -81.09 | 0.78 | 6.9 |

What the numbers say: the acceptance skip is the gentle knob (a point for 6 to 12 percent on level 6, 18 percent takes Normal to -15.8); the declaration skip is held at 45 and the weakest levels get their strength from the acceptance and the claim skips, where level 1 needs both far up (a level 1 at 100/45/60 is already 7 points below its target).

### The chosen profiles and their confirmation

The chosen profile of a level is the candidate whose steps on A are all in 7.2..8.8 and which lies nearest to the target (rule (i)); **nothing was changed after B was read**. B is played once for all seven. `x` and the steps `s(N) = x(N+1) - x(N)` are points a hand; the window of "The rule", (c), is 6.4..9.6.

| New level | Profile (on `normal`, unless the base is named) | Target | x on A | s on A | x on B (+-) | s on B |
|-----------|-------------------------------------------------|--------|--------|--------|-------------|--------|
| 8 | unchanged (the network) | 0 | 0 | | 0 | |
| 7 | `6` with a 10/0/0 skip | -8 | -8.04 | 8.04 | -7.48 (0.60) | 7.48 |
| 6 | 18/0/0 | -16 | -15.78 | 7.74 | -15.44 (0.52) | 7.96 |
| 5 | 17/23/10 | -24 | -23.83 | 8.05 | -23.36 (0.52) | 7.92 |
| 4 | 26/37/16 | -32 | -31.86 | 8.03 | -31.41 (0.52) | 8.05 |
| 3 | 39/45/24 | -40 | -39.70 | 7.84 | -39.35 (0.52) | 7.94 |
| 2 | 60/45/35, no value claims | -48 | -47.87 | 8.17 | -48.14 (0.52) | 8.79 |
| 1 | 90/45/45, no value claims | -56 | -55.81 | 7.94 | -55.83 (0.51) | 7.69 |

(`s` on a row is the step from that level to the next stronger one; the step of level 7 is to level 8.) All seven steps are in 7.2..8.8 on A and in the window 6.4..9.6 on B, the widest being level 2 to level 3 (8.79) and level 7 to level 8 (7.48). The half interval of a step is not printed by the arena (the interval of an `x` is 0.5 to 0.6 at 100 000 seeds): a judged range may still put a step outside the window by its noise; rule (e) says what happens then.

**Not the Normal of today.** The new 6 is `normal` with a skip of 18 % of the acceptance rule, not Normal as it stands, so Normal, which the hints, the coach, the analyzer and the tutorial play by, has to stay a named profile of its own (-11.2, between the new 7 and 6) and is no level. Level 7 is today's level 6 (the plan on a hand that suits it, no weights) with a skip: the weights of today's 7 buy nothing measurable here.

### The old number and the new one

Rule (h), read as follows before the old numbers of stretch B were looked at: each old level's `x` is the mean of the two stretches weighted by their seeds ("pooled" above), and it goes to the new level whose target is nearest, a tie to the stronger. A and B alone give the same answer for every row.

| Old level | pooled x | the nearest target | New level |
|-----------|----------|--------------------|-----------|
| 1 (`easy`) | -75.42 | -56 | 1 |
| 2 | -51.37 | -48 | 2 |
| 3 | -34.97 | -32 (-40 is 5.0 away) | 4 |
| 4 | -22.31 | -24 | 5 |
| 5 (`normal`) | -11.25 | -8 (-16 is 4.8 away) | 7 |
| 6 | -5.45 | -8 (0 is 5.5 away) | 7 |
| 7 | -4.73 | -8 (0 is 4.7 away) | 7 |
| 8 | 0 | 0 | 8 |
| 9, 10 (retired) | | | 8 |

**The conversion is monotone (1, 2, 4, 5, 7, 7, 7, 8) and old 5, 6 and 7 become the same level 7**: the old levels 5, 6 and 7 sit within 7 points of each other, and the new scale has one level there. Someone who chose Normal (old 5) gets, in the new scale, a level that is 3 points a hand stronger than it was.

### What was not tried

Bases other than `normal` and `6` (the weights of old 7 are never weakened); `takeValueClaimsAtEqualShanten=0` on any level above 2; a declaration skip above 45 (the rule forbids it); a combination of a smaller acceptance and a larger claim skip on the middle levels beyond the rows above; the half interval of a step (the arena prints the intervals of `x`, not of a difference). No judged seed and no seed of 4000 on was played.

## The judged run

Played in WP 4 once per range, as written in "The rule", (g), after the profiles of "Scouting" were in the code (the commit of WP 3 and the Release `BagiMahjongArena` of it): `BagiMahjongArena.exe --rules=classic --focus=1,2,3,4,5,6,7 --others=8 --first=960000000 --seeds=50000 --jobs=12 --json` (below-normal priority; the same with `--first=970000000`), the numbers `1`..`7` being the new levels of the code. Each range is 50 000 seeds, four rotations each, so 200 000 hands for each level; the decision range took 490 s and the confirmation range 478 s (the estimate of "The speed and the estimates" was 20 minutes in all). Nothing was changed, dropped or added after the numbers were seen. `x` is points a hand against three level-8 seats with the half of its 95 % interval, `win` the percent of hands won, `s(N) = x(N+1) - x(N)` with `x(8) = 0`; the window of (c) is 6.4..9.6.

| New level | Target | x on 960 000 000 (+-) | win (%) | s | x on 970 000 000 (+-) | win (%) | s |
|-----------|--------|-----------------------|---------|---|-----------------------|---------|---|
| 7 | -8 | -7.68 (0.84) | 24.3 | 7.68 | -8.35 (0.85) | 24.2 | 8.35 |
| 6 | -16 | -14.80 (0.73) | 28.5 | 7.12 | -16.35 (0.74) | 28.2 | 7.99 |
| 5 | -24 | -22.48 (0.72) | 26.1 | 7.69 | -23.85 (0.73) | 26.0 | 7.50 |
| 4 | -32 | -30.60 (0.73) | 23.4 | 8.12 | -31.37 (0.73) | 23.4 | 7.52 |
| 3 | -40 | -38.59 (0.73) | 20.7 | 7.99 | -39.76 (0.73) | 20.5 | 8.39 |
| 2 | -48 | -47.89 (0.73) | 17.9 | 9.30 | -47.73 (0.73) | 17.9 | 7.97 |
| 1 | -56 | -56.29 (0.72) | 14.4 | 8.40 | -55.34 (0.72) | 14.6 | 7.62 |

(`s` on a row is the step from that level to the next stronger one, as in "Scouting".)

**Verdict by rule (c): all seven steps are in 6.4..9.6 on both judged ranges, so the seven profiles are in even steps and the work of WP 1 and 2 stands; rule (e) does not apply and the spare pair 980 000 000 / 990 000 000 stays unplayed and unlisted.** The steps lie between 7.12 and 9.30 (the mean of all fourteen is 7.97). Marginal steps (inside the window by less than the root of the sum of the squares of the two halves, about 1.0 to 1.1): on 960 000 000 the step of level 2 to 3 (9.30, 0.30 from the edge) and of level 6 to 7 (7.12, 0.72 from the edge); on 970 000 000 none. Each level's `x` is within 1.6 points of its target on both ranges, and the order of the levels is the order of strength by `x`. The win rate of level 7 (24.3 %) is below level 6's (28.5 %) as in the scouting, where old 6 won 25.1 % of hands: the points, not the win rate, are the scale.

The old -> new table of "The old number and the new one" is **confirmed, not changed**: it was made from the old levels' `x` on scouting seeds, which the judged run does not touch, and the new levels' `x` here agree with the scouting (the `x` of every level differs from its value on scouting stretch B by 1.0 point or less on both ranges).


## A check on explored seeds (2026-12-08, decides nothing)

The task `levels-scale` of the arena runner (`docs/arena-lab.md`), started from build.bagiz.dev on the tree `c68f0a7f`, Release, 704 s:
`--focus=8,7,6,5,4,3,2,1,8:classicNet=0,normal --others=8`, the classic rules, on the explored seeds 4000 .. 59 999 in three tables (from 4000,
13 000 and 31 000: 8000, 17 000 and 29 000 seeds). Pooled by the seeds (8 : 17 : 29; the halves added in quadrature), 216 000 hands a player:

| Level | Target | x | s |
|-------|--------|---|---|
| 7 | -8 | -7.73 (0.81) | 7.73 |
| 6 | -16 | -14.85 (0.71) | 7.12 |
| 5 | -24 | -23.42 (0.70) | 8.58 |
| 4 | -32 | -30.60 (0.70) | 7.18 |
| 3 | -40 | -38.64 (0.70) | 8.04 |
| 2 | -48 | -47.51 (0.70) | 8.86 |
| 1 | -56 | -55.55 (0.69) | 8.05 |

Every step is in the window 6.4..9.6 of rule (c) and every `x` within 1.4 of its target, as on the judged ranges. On the same seeds the old
level 8 (`8:classicNet=0`) is -3.38 (0.78), the network's lead of `docs/bot-net.md`, and `normal` -11.80 (0.69).

## What it was measured at

The figures of the judged run in one table, for a reader who does not need the long ones above (points a hand against three level-8 networks, the classic rules, 50 000 seeds a range, each range played once; `s` is the step to the next stronger level, the window of rule (c) is 6.4..9.6). The profiles are in "The chosen profiles and their confirmation", the old numbers in "The old number and the new one", the rating that stands on them in `docs/online-rating.md`.

| Level | Target | x on 960 000 000 | s | x on 970 000 000 | s |
|-------|--------|------------------|---|------------------|---|
| 8 | 0 | 0 | | 0 | |
| 7 | -8 | -7.68 | 7.68 | -8.35 | 8.35 |
| 6 | -16 | -14.80 | 7.12 | -16.35 | 7.99 |
| 5 | -24 | -22.48 | 7.69 | -23.85 | 7.50 |
| 4 | -32 | -30.60 | 8.12 | -31.37 | 7.52 |
| 3 | -40 | -38.59 | 7.99 | -39.76 | 8.39 |
| 2 | -48 | -47.89 | 9.30 | -47.73 | 7.97 |
| 1 | -56 | -56.29 | 8.40 | -55.34 | 7.62 |

All fourteen steps are in the window (the mean 7.97); the half interval of every `x` is 0.72..0.85. The default level of a new game is 3; **Normal is no level**, the hints, the coach, the analyzer and the tutorial play it as before. Old numbers convert 1 to 1, 2 to 2, 3 to 4, 4 to 5, 5, 6 and 7 to 7, 8..10 to 8.
