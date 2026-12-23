# What the shipped rule presets change

The three house variants of `config/rules/` and the classic with flowers, each against the classic, measured by the bot arena
(`docs/bot-arena.md`: "What a rule changes" and "The matrix: rules x players" explain every column). **Every number is of the
Normal computer player,** except the sections "Levels 1, 6 and 7 under each preset" and "Levels 6 and 7 read the rules"
(all four parts), which play those levels and give each as its difference against Normal, and "Level 8 under each preset" and
"Level 8 below level 7 under `hong-kong`", which give level 8 as its difference against level 7. Normal reads the rules from its
view but is tuned for none of the presets, and its measured constants are the classic's, so a page of numbers says what a rule
does to a table that Normal plays, not how people who adapt to it would play.
The sixth preset, `hong-kong` (fan, a table of its own, a minimum), changes the scoring itself, so it is measured on its own page,
`docs/rules-hong-kong.md` ("The computer players under the preset"); here it is only in part four of "Levels 6 and 7 read the rules"
and in the two sections of level 8. Those two were measured before 2026-12-05: their level 8 is the player `8:classicNet=0`, since
level 8 now plays the trained network under the classic rules (`docs/bot-net.md`, "Level 8 in the game").

| Preset | What differs from the classic | Hash measured |
|--------|-------------------------------|---------------|
| `classic` | | `c54865f1b66b5faf` |
| `no-one-suit` | no double for a hand of one suit, with honours or without | `697c832cdc19083b` |
| `no-east-factor` | East pays and receives as every other seat | `c544ddf1b66842c0` |
| `no-calling` | a win needs no declared calling hand; declaring stays possible | `43d44c2b963a62c8` |
| `classic-flowers` | the flower and season tiles are in the set, so their points and doubles can be scored | `a976d7f89641ae6c` |

## The runs

Release arena (`macos-release`), 2026-11-30, Apple M4 Pro, 14 logical cores; each run takes under half a minute. The seeds were
fixed before the runs. `A` is `build/macos-release/bin/BagiMahjongArena`:

```bash
A --compare-rules=no-one-suit --first=50000 --seeds=20000 --jobs=0
A --compare-rules=no-east-factor --first=50000 --seeds=20000 --jobs=0
A --compare-rules=no-calling --first=50000 --seeds=20000 --jobs=0
A --compare-rules=classic-flowers --first=50000 --seeds=20000 --jobs=0
A --matrix=classic,no-one-suit,no-east-factor,no-calling --focus=normal,normal:weighted=1,wShanten=7698,wAcceptance=8,wKeep=1,wSafe=1,wClaimRank=0,wClaimValue=6229,wClaimMargin=1358,wClaimWall=0,wValueDiscard=4,wValueClaim=2 --others=normal --first=50000 --seeds=1000 --jobs=0
```

A comparison is Normal on all four seats, one hand a seed under each rules, 20000 seeds. The three house variants move no tile, so
both hands of a seed share a wall and the comparison is paired; `classic-flowers` plays another tile set and is compared
unpaired. A difference printed `+0.00 +- 0.00` and not marked significant is exactly 0 below, except where the text says it is not.

## no-one-suit

| the hands | classic | no-one-suit | B - A |
|-----------|---------|-------------|-------|
| drawn % | 0.21 | 0.21 | +0.00 +- 0.00 |
| discards per hand | 35.73 | 35.73 | +0.00 +- 0.00 |
| declared % | 56.12 | 56.12 | +0.00 +- 0.00 |
| winning score | 45.22 | 44.78 | -0.43 +- 0.11, significant |
| points moved per hand | 214.53 | 212.19 | -2.34 +- 0.50, significant |
| losing seat score | 9.13 | 9.07 | -0.06 +- 0.01, significant |
| winning score sd | 31.48 | 29.84 | |
| winning score 90 % | 70 | 60 | |
| seat points change sd | 156.00 | 152.45 | |

| line | seats | classic % | classic added | B - A per 100 hands |
|------|-------|-----------|---------------|---------------------|
| `OneSuitWithHonours` | winners | 0.49 | 71.13 | -0.48 +- 0.10, significant |
| `OneSuitNoHonours` | winners | 0.04 | 248.57 | -0.04 +- 0.03, significant |
| `OneSuitWithHonours` | others of won hands | 0.27 | 21.23 | |
| `OneSuitNoHonours` | others of won hands | 0.01 | 41.43 | |

**Only the score changes.** The draws, the length of the hands, the declarations and the share of every other line are the same:
Normal does not aim at one suit, so the rule does not reach its choices. About one win in 200 held one of the two doubles; without
them the mean win is about 1 percent lower, about as much less is paid, and the high end of the scores comes down. The run says
nothing about a player who collects a suit on purpose.

## no-east-factor

| the hands | classic | no-east-factor | B - A |
|-----------|---------|----------------|-------|
| drawn % | 0.21 | 0.21 | +0.00 +- 0.00 |
| discards per hand | 35.73 | 35.73 | +0.00 +- 0.00 |
| declared % | 56.12 | 56.12 | +0.00 +- 0.00 |
| winning score | 45.22 | 45.22 | +0.00 +- 0.00 |
| points moved per hand | 214.53 | 140.79 | -73.74 +- 1.05, significant |
| losing seat score | 9.13 | 9.13 | +0.00 +- 0.00 |
| winning score sd | 31.48 | 31.48 | |
| winning score 90 % | 70 | 70 | |
| seat points change sd | 156.00 | 98.30 | |

No score line differs.

**Only the payments change, and by a lot.** The hands and their scores are the same, as the factor is applied when a hand is paid
and Normal does not choose by it. About a third fewer points change hands, and the spread of what a seat wins or loses in a hand
falls by more than a third: the factor is a large part of the swing of the classic.

## no-calling

| the hands | classic | no-calling | B - A |
|-----------|---------|------------|-------|
| drawn % | 0.21 | 0.21 | +0.00 +- 0.00 |
| discards per hand | 35.73 | 35.73 | +0.00 +- 0.00, not exactly 0 |
| declared % | 56.12 | 0.07 | -56.05 +- 0.34, significant |
| winning score | 45.22 | 45.19 | -0.03 +- 0.05 |
| points moved per hand | 214.53 | 214.36 | -0.17 +- 0.30 |
| losing seat score | 9.13 | 9.13 | -0.00 +- 0.00, significant |
| winning score sd | 31.48 | 31.32 | |
| winning score 90 % | 70 | 70 | |
| seat points change sd | 156.00 | 155.52 | |

| line of the winners | classic % | no-calling % | B - A per 100 hands |
|---------------------|-----------|--------------|---------------------|
| `CallingFirstHand` | 0.20 | 0.20 | +0.00 +- 0.00 |
| `Kong` | 5.66 | 5.58 | -0.08 +- 0.05, significant |
| `FullyConcealed` | 4.71 | 4.74 | +0.04 +- 0.04 |

**Normal stops declaring and plays almost the same game.** In the classic it declares because a win needs it; without the need it
declares only where that adds the double of a first-discard declaration, so nearly every declaration goes. Its undeclared waiting
hand keeps its wait as a declared one does (`src/Mahjong/Game/CLAUDE.md`, "Computer player"), and as many hands are won, of about
the same length and score. The games are not identical: a few seeds end differently, and of the lines only the winners with a
kong move beyond the interval. The losing seat score moves by less than 0.01, which the interval marks and no table would notice.
With this many rows compared, a mark or two by chance is expected. Whether a player who uses the freedom to change a waiting hand gains from the rule
is not measured.

## classic-flowers

| the hands | classic | classic-flowers | B - A |
|-----------|---------|-----------------|-------|
| drawn % | 0.21 | 0.17 | -0.04 +- 0.09 |
| discards per hand | 35.73 | 35.69 | -0.03 +- 0.22 |
| declared % | 56.12 | 56.01 | -0.11 +- 0.48 |
| winning score | 45.22 | 88.84 | +43.62 +- 1.33, significant |
| points moved per hand | 214.53 | 493.72 | +279.19 +- 6.91, significant |
| losing seat score | 9.13 | 30.26 | +21.13 +- 0.36, significant |
| winning score sd | 31.48 | 90.50 | |
| winning score 90 % | 70 | 160 | |
| seat points change sd | 156.00 | 393.26 | |

| line | seats | classic % | classic-flowers % | classic-flowers added | B - A per 100 hands |
|------|-------|-----------|-------------------|-----------------------|---------------------|
| `Bonus` | winners | 0.00 | 71.88 | 20.65 | +71.75 +- 0.62, significant |
| `OwnBonus` | winners | 0.00 | 28.05 | 80.50 | +28.00 +- 0.62, significant |
| `RoundBonus` | winners | 0.00 | 27.33 | 81.00 | +27.29 +- 0.62, significant |
| `NoPoints` | winners | 13.14 | 3.72 | 21.43 | -9.41 +- 0.54, significant |
| `LooseTile` | winners | 0.30 | 1.50 | 94.52 | +1.20 +- 0.18, significant |
| `LooseTileFiveDots` | winners | 0.02 | 0.07 | - (500.00) | +0.05 +- 0.04, significant |
| `WinTileFromWall` | winners | 24.02 | 23.11 | 5.19 | -0.90 +- 0.83, significant |
| `Bonus` | others of won hands | 0.00 | 71.77 | 22.58 | |
| `OwnBonus` | others of won hands | 0.00 | 28.25 | 32.42 | |
| `RoundBonus` | others of won hands | 0.00 | 28.01 | 32.26 | |

**The hands run as before and score far more.** The draws, the length of the hands and the declarations differ by less than their
intervals. The mean winning score about doubles, a hand moves more than twice the points, a losing seat scores more than three
times as much, and the spreads grow with it: the winning score's almost threefold, a seat's change of points two and a half times.
About 72 winners in 100 hold a bonus tile, and more than a quarter a double of the own wind's number, as many one of the round
wind's. Two lines move because a bonus tile changes what else counts: a hand of no points becomes rare, as the tile's points spoil
it, and wins on a loose tile grow, as the replacement of a bonus tile is one (the limit hand on a loose tile with it). The seeds do
not share a wall here, so an interval is that of two independent samples and small differences are resolved less well than in the
paired runs above; with this many rows compared, a mark such as the one of the tile from the wall can be chance. Normal's
measured constants are not those of the longer wall.

## The classic's tuned weights under each preset

The final weights of stage 3 of `docs/bot-weights.md`, tuned under the classic and not adopted, in one seat against three Normal
seats (the matrix command above, which does not take `classic-flowers`; the paired difference against Normal in that seat, the
same walls):

| rules | points a hand | wins % |
|-------|---------------|--------|
| `classic` | +5.89 +- 3.30, significant | -0.20 +- 0.99 |
| `no-one-suit` | +4.21 +- 3.08, significant | -0.10 +- 0.99 |
| `no-east-factor` | +4.25 +- 2.12, significant | +0.00 +- 0.99 |
| `no-calling` | +6.57 +- 3.30, significant | +0.00 +- 0.97 |

Under each preset of the matrix the weights show what the judged run of the classic showed: more points a hand and no more wins.
The rows are not compared with each other (they are other games: `no-east-factor` moves fewer points to begin with). **This is one
range of 1000 seeds and no verdict**: the verdict rule and its judged ranges are those of `docs/bot-weights.md`, and they were
not played here.

## Levels 1, 6 and 7 under each preset

Level 6 (the one-suit plan chosen by the hand) and level 7 (level 6 plus the self-play weights) were judged on the classic only
(`docs/bot-search.md`). Here the levels 1, 6 and 7 each play one seat against three Normal seats (level 5) under every preset, on the
same walls as Normal in that seat, so every cell is the level's own paired difference against Normal. Level 1, the easy level, is a
control: it should be below Normal under every preset.

### Fixed before the first number

- **Players:** `--focus=normal,1,6,7`, with `--others=normal`. Normal comes first and is the baseline `[1]`, which reads 0 points a hand
  by construction.
- **Rules:** `--matrix=classic,no-one-suit,no-east-factor,no-calling,classic-flowers`.
- **Seeds:** two ranges no run had used, `--first=20000000` and `--first=21000000`, each `--seeds=20000`, `--jobs=0`. The seed count
  was chosen by one rule, decided by the probe's time and by no result: a probe of 100 seeds on the spent range 4000 took 2.35 s,
  so 20 000 seeds predicted about 8 minutes a range, under the 45 that would have halved the count. The probe's numbers were not read.
- **Criterion:** points a hand, the paired difference against Normal with its 95 % interval (`docs/bot-arena.md`, "How to read the
  interval"). Wins % is shown as the price and is no criterion.
- **Verdict per cell** (a level under a preset): *below Normal* when the paired difference is negative with an interval that excludes 0
  on **both** ranges; *above Normal* the mirror; otherwise *not resolved*, with the intervals stated. One `significant` of fifteen cells
  is expected by chance, which is why a cell must hold on both ranges. For levels 6 and 7 a cell below Normal gets a followup entry.

### The runs

Release arena (`macos-release`) built from commit `e4d418a9ecc66f15f0ec25043a7237190a1721be` of the game (no source changed since),
2026-12-02, Apple M4 Pro, 14 logical cores; a range took 4 to 5 minutes with other builds running on the machine. `A` is
`build/macos-release/bin/BagiMahjongArena`:

```bash
M="--matrix=classic,no-one-suit,no-east-factor,no-calling,classic-flowers --focus=normal,1,6,7 --others=normal"
A $M --first=20000000 --seeds=20000 --jobs=0     # range 1
A $M --first=21000000 --seeds=20000 --jobs=0     # range 2
```

The same commands with `--jobs=7` (range 2 was rerun so) and with `--json` print the same numbers: the text of `--jobs=7` is
byte for byte the text of `--jobs=0` (`cmp`), and the numbers of the `--json` documents equal the tables below cell by cell. The
report does not depend on the thread count (`docs/bot-arena.md`, "Threads"). The rule hash of each preset as the run printed it is
the one of the table at the top of this page, so no preset has changed since: `classic` `c54865f1b66b5faf`, `no-one-suit`
`697c832cdc19083b`, `no-east-factor` `c544ddf1b66842c0`, `no-calling` `43d44c2b963a62c8`, `classic-flowers` `a976d7f89641ae6c`.
One hand of a seed is played at each of the four seats with the players rotated, so a seed is one sample and the hands of a range
are 80 000 per player and preset. The walls of a preset are shared by all four players, which is why `classic-flowers` is paired
here, unlike in its comparison with the classic above.

Normal as the baseline, under each rules: 0.00 +- 0.00 points a hand by construction and 24.96 +- 0.01 % of the hands won on both
ranges, except 24.95 +- 0.02 under `classic-flowers` on range 2.

### Points a hand, against Normal

Range 1 (seeds 20 000 000 .. 20 019 999):

| rules | level 1 | level 6 | level 7 |
|-------|---------|---------|---------|
| `classic` | -49.32 +- 0.70, significant | +6.93 +- 1.00, significant | +8.79 +- 1.12, significant |
| `no-one-suit` | -49.06 +- 0.67, significant | -7.99 +- 0.70, significant | -7.04 +- 0.83, significant |
| `no-east-factor` | -32.49 +- 0.43, significant | +4.64 +- 0.64, significant | +5.81 +- 0.71, significant |
| `no-calling` | -22.69 +- 0.85, significant | +6.96 +- 1.00, significant | +8.74 +- 1.12, significant |
| `classic-flowers` | -100.23 +- 1.79, significant | +15.96 +- 1.85, significant | +20.14 +- 2.18, significant |

Range 2 (seeds 21 000 000 .. 21 019 999):

| rules | level 1 | level 6 | level 7 |
|-------|---------|---------|---------|
| `classic` | -49.08 +- 0.68, significant | +6.84 +- 1.02, significant | +9.11 +- 1.12, significant |
| `no-one-suit` | -48.70 +- 0.67, significant | -7.68 +- 0.72, significant | -6.35 +- 0.84, significant |
| `no-east-factor` | -32.26 +- 0.42, significant | +4.45 +- 0.64, significant | +6.10 +- 0.70, significant |
| `no-calling` | -22.17 +- 0.84, significant | +6.92 +- 1.02, significant | +9.26 +- 1.12, significant |
| `classic-flowers` | -97.93 +- 1.80, significant | +14.89 +- 1.83, significant | +19.15 +- 2.13, significant |

### Wins %, the price, against Normal

Range 1:

| rules | level 1 | level 6 | level 7 |
|-------|---------|---------|---------|
| `classic` | -17.94 +- 0.17, significant | -4.37 +- 0.17, significant | -5.31 +- 0.23, significant |
| `no-one-suit` | -17.94 +- 0.17, significant | -4.37 +- 0.17, significant | -5.31 +- 0.23, significant |
| `no-east-factor` | -17.94 +- 0.17, significant | -4.37 +- 0.17, significant | -5.25 +- 0.23, significant |
| `no-calling` | -8.29 +- 0.24, significant | -4.36 +- 0.17, significant | -5.33 +- 0.23, significant |
| `classic-flowers` | -18.00 +- 0.17, significant | -4.33 +- 0.17, significant | -4.68 +- 0.23, significant |

Range 2:

| rules | level 1 | level 6 | level 7 |
|-------|---------|---------|---------|
| `classic` | -17.93 +- 0.17, significant | -4.41 +- 0.17, significant | -5.06 +- 0.23, significant |
| `no-one-suit` | -17.93 +- 0.17, significant | -4.41 +- 0.17, significant | -5.06 +- 0.23, significant |
| `no-east-factor` | -17.93 +- 0.17, significant | -4.41 +- 0.17, significant | -4.95 +- 0.23, significant |
| `no-calling` | -8.16 +- 0.24, significant | -4.41 +- 0.17, significant | -5.03 +- 0.23, significant |
| `classic-flowers` | -17.79 +- 0.17, significant | -4.56 +- 0.17, significant | -4.98 +- 0.22, significant |

### The verdict per cell, and what it means for each preset

Each cell holds on both ranges (every cell of the four tables is marked `significant`), so no cell is not resolved:

| rules | level 1 | level 6 | level 7 |
|-------|---------|---------|---------|
| `classic` | below Normal | above Normal | above Normal |
| `no-one-suit` | below Normal | **below Normal** | **below Normal** |
| `no-east-factor` | below Normal | above Normal | above Normal |
| `no-calling` | below Normal | above Normal | above Normal |
| `classic-flowers` | below Normal | above Normal | above Normal |

The yardstick of each sentence is the classic row of the same run, which agrees with the judged numbers of `docs/bot-search.md` (250 000
seeds a range, interval about +-0.3): level 6 +6.93 and +6.84 here against +6.93 and +6.70 there, level 7 +8.79 and +9.11 against
+9.14 and +8.85, every gap inside the +-1.0 to +-1.1 of a range of 20 000 seeds. Level 1 is the control and holds: it is below Normal
under every preset.

- **`classic`:** both levels are above Normal on both ranges, as judged, and the price in wins (-4.37 and -4.41 for level 6, -5.31 and
  -5.06 for level 7) is the one the judgment found.
- **`no-one-suit`:** level 6 is **below Normal** (-7.99 and -7.68) and level 7 is **below Normal** (-7.04 and -6.35) on both ranges, a
  swing of about 15 points a hand from the classic, with the price in wins unchanged (-4.37, -4.41): the preset moves no choice of
  Normal, so the plan still gives up wins for the one-suit lines and the line that paid for them is gone; the weights of level 7 do not
  mend it.
- **`no-east-factor`:** both levels are above Normal on both ranges, with leads of +4.64 and +4.45 (level 6) and +5.81 and +6.10 (level 7),
  about two thirds of the classic's (0.65 to 0.67), the ratio of the points a hand moves (140.79 against 214.53): the factor scales every
  payment, so it scales the lead.
- **`no-calling`:** both levels are above Normal on both ranges, and as on the classic: +6.96 and +6.92 (level 6) and +8.74 and +9.26
  (level 7) against +6.93 and +6.84, +8.79 and +9.11, every difference far inside the intervals; the lead does not depend on the declaration rule.
- **`classic-flowers`:** both levels are above Normal on both ranges, with leads more than twice the classic's (+15.96 and +14.89 for
  level 6, +20.14 and +19.15 for level 7, 2.1 to 2.3 times), in step with the points a hand moves (493.72 against 214.53); the price in
  wins is the classic's, so the larger scores pay the same plan more.
- **Level 1 under the presets:** the gap moves the same way (-32 and -32 under `no-east-factor`, -100 and -98 under
  `classic-flowers`, -49 under the classic); under `no-calling` it is smaller (-22.69 and -22.17) and the price in wins is half of the
  classic's (-8.29 and -8.16 against -17.94 and -17.93), which was not looked into.

The cells compare each level with Normal, not with each other, and the sentences read the sign and the size of the cells: the numbers
say that the lead scales with the points a hand moves under every preset but `no-one-suit`, not why.

## Levels 6 and 7 read the rules

Part one, written before the first arena run of this entry and holding no number of one. Part two (the exploration), part three (the
judged runs and the verdict) and part four (`hong-kong`) follow it.

### The question

Levels 6 and 7 play the one-suit plan whatever the rules. Under `no-one-suit` the line that paid for the plan is gone and both levels
are below Normal on both ranges (-7.99 and -7.68 points a hand for level 6, -7.04 and -6.35 for level 7: "The verdict per cell"
above), while Normal's own play is not tuned for that preset and loses nothing by it. The entry makes the plan ask the rules what a
one-suit hand is worth and play it only where it pays, **the owner's decision of 2026-12-02**: the plan reads the table, not a name.
The classic must not move, and under `no-one-suit` a level 6 plays as Normal and a level 7 as its own weights without the plan.

### The form of the question

- **The typical hand** (made in code from notation and scored under the asked rules; seat South in the round of East, so no wind of the
  hand is a value tile): one open pung of `Nw` taken on a discard, the concealed tiles `1s 2s 3s 4s 5s 6s 7s 8s 9s 5s 5s` (11
  tiles), a win on a discard of `6s`, no bonus tile, no visible copy of the winning kind. Under the classic its lines are `Win` 20,
  `Pung` 4 (an open honour pung) and `OneSuitWithHonours` 1 double: 24 points, 1 double, raw 48, score 50.
- **The worth.** `with` is `WinPayoff` of that hand's score for a discard win of a seat that is not East; `without` is the same for
  its twin, the hand with the lines of kind `OneSuitWithHonours` and `OneSuitNoHonours` taken out (points and doubles reduced by those
  lines, the score by `TotalsOf` with the rules' own limit). Both go through the table's own totals and payment formulas, so a fan
  table, an East factor or a rounding is read, never copied. The line is read **by its kind in the scored lines, not by its group**: a
  row moved to another group is still seen, and a table with no such line gives `with == without`.
- **The minimum:** where the rules ask one (`AsksMinimum`) and the hand with the line reaches it but the twin does not, the line is
  what makes the hand winnable and the plan pays whatever the ratio; where the hand with the line does not reach it either, the plan
  does not pay.
- **No table, no line:** `with == 0` or `with == without` is "does not pay".
- **The rule, in integers:** the plan pays when `with * 1000 >= planWorthMin * without` (`int64`, no float). `planWorthMin` is a
  permille ratio, `kPlanWorthMinPermille`, carried by levels 6 and 7 (and so by 8, which builds on 7); 0 turns the gate off.
  The rules answer once per rules (`PlanWorthGate` of the computer player), never per decision.
- **Why a ratio and not "any gain":** the plan is a lottery (`docs/bot-search.md`, "Where the plan hands end": 89 % of its hands are
  lost, the 5.7 % that end on a one-suit line carry +12.96 points a hand over all hands and everything else costs 9.3). It pays when
  the one-suit win pays about four fifths of what it paid on the classic: break-even by those numbers is a one-suit win that pays at
  least 596 of the classic's 766 points per hand, 0.78. Points of one table are not points of another (a double of the classic and a
  fan of a Hong Kong table), so the ratio is what is read.
- **Mixed only, on purpose:** the plan is "one suit with honours", and Normal's wins show 12 mixed one-suit hands to 1 pure; the pure
  hand is not in the rule. A table that doubles only the pure hand gets no plan: the safe side, a plan off is Normal's own play.

### The three ratios, as the tests measured them

`with` over `without` of the typical hand, in permille, by `OneSuitPayoffsOf` (`tests/RuleQuestionsTest.cpp`):

| rules | score with the line | score without it | ratio |
|-------|--------------------|------------------|-------|
| `no-one-suit` (r0) | 30 | 30 | 1000 |
| the fixture `tests/arena_rules/one-suit-points.xml` (r1) | 40 | 30 | 1333 |
| `classic` (r2), and `no-east-factor`, `no-calling`, `classic-flowers` | 50 | 30 | 1667 |

The fixture is a preset file outside `config/` (it ships nowhere, `base="classic"`): the mixed one-suit hand gives 10 points and no
double, the pure one keeps its 3 doubles. It exists because the shipped presets that read the classic's table are either the classic's
ratio or 1, and cannot say where between them the plan stops paying. **For information, not in the rule:** the pure one-suit hand (the typical hand with an
open pung of `7s` for the honour pung) scores 180 against its twin's 30 under the classic and the fixture (6000 permille) and 30
against 30 under `no-one-suit` (1000).

**The initial threshold** is `kPlanWorthMinPermille` = **1500**, the middle of r1 and r2. The exploration below may move it by the
rule below and nothing else; the judged ranges only judge it.

### The threshold rule

Fixed here, applied on the exploration range only (never on a judged one). Cells: `no-one-suit` (r0), the fixture (r1), the classic
(r2); levels 6 and 7 with the gate off (`6:planWorthMin=0`, `7:planWorthMin=0`) against Normal, 20 000 seeds, points a hand, paired.

1. **The setup must hold.** On the classic both levels are above Normal (interval above 0) and on `no-one-suit` both are below
   (interval below 0). If not, stop and say so: the measurement is not the one the entry rests on.
2. **The fixture pays** when both levels' intervals on it are above 0.
3. If it pays, the threshold is the middle of r0 and r1, else the middle of r1 and r2, each rounded to the nearest 50 permille: with
   the ratios above **1150** or **1500**. Nothing else may move it.

### The runs, fixed before any of them

Release arena, `A` is `build/macos-release/bin/BagiMahjongArena`, with `--jobs=0`:

```bash
# exploration, threshold only (reusable for exploration, never for judging)
A --matrix=no-one-suit,tests/arena_rules/one-suit-points.xml,classic --focus=normal,6:planWorthMin=0,7:planWorthMin=0 --others=normal --first=4000 --seeds=20000 --jobs=0
# judged, each range played once as it stands
J="--matrix=classic,no-one-suit,no-east-factor,no-calling,classic-flowers,tests/arena_rules/one-suit-points.xml --focus=normal,6,6:planWorthMin=0,7,7:planWorthMin=0 --others=normal --jobs=0"
A $J --first=40000000 --seeds=20000      # range 1: 40 000 000 .. 40 019 999
A $J --first=41000000 --seeds=20000      # range 2: 41 000 000 .. 41 019 999
```

The judged ranges are fresh: every range the docs of this repository spent is below 21 000 000 + 20 000 (the plan study's own is
12 000 000 + 250 000), and a range used to choose the threshold is not used to judge it. `6` and `7` are the levels as shipped (gate
on), `6:planWorthMin=0` and `7:planWorthMin=0` the levels as they were before this entry; Normal is the baseline `[1]`. The same
size of range as the page above, so the same interval (+-1.0 to +-1.1 for the paired cells). `hong-kong` was not in `main` when this
was written and is in none of these runs (part four).

### The criterion and the verdict rules

Criterion: points a hand, the paired difference against Normal with its 95 % interval; wins % is the price. The rules, applied in
this order, each on both ranges:

1. **The classic does not move.** On every preset where the plan pays (the classic, `no-east-factor`, `no-calling`,
   `classic-flowers`) the cell of `6` equals that of `6:planWorthMin=0` and `7` that of `7:planWorthMin=0` **to the printed digit**,
   points and wins, on both ranges. A difference is a defect: stop and fix, never explain.
2. **`no-one-suit`, the goal.** Level 6 reads `0.00 +- 0.00` points and `0.00 +- 0.00` wins against Normal (it plays as Normal).
   Level 7 is **not below Normal**: its cell is not "negative with an interval that excludes 0" on both ranges. The gain over
   `7:planWorthMin=0` is reported. If level 7 is below Normal on both ranges **with no plan**, the cause is its weights (tuned on the
   classic), not this entry: the record says it and an entry is filed, nothing is retuned here.
3. **The fixture.** The gated levels are reported on it against the gate off; the threshold is not changed after the judged ranges.
   If the gate left the plan on and a gated level is below Normal on both ranges there (or left it off where the gate-off level is
   above Normal on both), that is the verdict "the threshold is wrong for this table" and an entry is filed for the owner; this
   entry's code stands as measured.
4. **What a shipped level plays stays the owner's:** the entry changes levels 6 and 7 exactly as the owner decided (the plan asks the
   rules); no other value of any level moves.

Stop conditions: the setup check of the threshold rule fails; rule 1 finds any difference.

## Levels 6 and 7 read the rules: the exploration (part two)

Played with the commands of part one on the exploration range `--first=4000 --seeds=20000` (seeds 4000 .. 23999, 80 000 hands a player
under each rules), Release arena, the commit of part one (`081a0b5`) with this entry's code, Apple M4 Pro; the range is spent for
exploration only. First, the determinism check of the arena on 200 seeds of the same matrix: the text at `--jobs=1` and at `--jobs=0`
has no difference (`cmp`). Players: `[1]` Normal, `[2]` level 6 and `[3]` level 7, both with the gate off (`planWorthMin=0`), against
three Normal. Normal reads 0.00 under every rules, 24.95 % wins.

| rules (hash) | ratio | level 6 points a hand | level 7 points a hand | level 6 wins % | level 7 wins % |
|--------------|-------|-----------------------|-----------------------|----------------|----------------|
| `no-one-suit` (`697c832cdc19083b`) | r0 1000 | -8.37 +- 0.73 | -6.82 +- 0.84 | -4.54 +- 0.17 | -5.32 +- 0.23 |
| `one-suit-points` (`0a194ae53b0ed71b`) | r1 1333 | +3.49 +- 0.82 | +6.10 +- 0.93 | -4.54 +- 0.17 | -5.31 +- 0.23 |
| `classic` (`c54865f1b66b5faf`) | r2 1667 | +6.33 +- 1.01 | +8.86 +- 1.11 | -4.54 +- 0.17 | -5.31 +- 0.23 |

Every cell is marked `significant`. The steps of the threshold rule:

1. **The setup holds.** On the classic both levels are above Normal (+6.33 and +8.86, intervals above 0) and on `no-one-suit` both are
   below (-8.37 and -6.82, intervals below 0); the measurement is the one the entry rests on.
2. **The fixture pays:** level 6 is +3.49 +- 0.82 and level 7 is +6.10 +- 0.93, both intervals above 0.
3. **The threshold** is the middle of r0 and r1, (1000 + 1333) / 2 = 1166.5, to the nearest 50 permille: **1150**. The initial value of
   the code was 1500, so `kPlanWorthMinPermille` moves to 1150 in the commit of this part (the fixture's gate cases at 1250 and 1500
   keep their answers: 1333 pays at 1250 and at 1150 and does not at 1500).

The fixture's leads are 55 % (level 6) and 69 % (level 7) of the classic's, so a line worth a third more than its twin still pays the
plan about two thirds of what the classic pays, and the price in wins is the same under every rules (the plan plays the same hands;
only their payment moves). `hong-kong` is not in this run (part four).

## Levels 6 and 7 read the rules: the judged runs and the verdict (part three)

Played once each, as they stand, with the commands of part one and the threshold of part two (`kPlanWorthMinPermille` 1150), Release
arena of the commit `e878bab` (the one that moved the constant), Apple M4 Pro, 14 cores: range 1 `--first=40000000 --seeds=20000`
(40 000 000 .. 40 019 999) and range 2 `--first=41000000 --seeds=20000` (41 000 000 .. 41 019 999), 80 000 hands a player under each
rules; each took about 8 minutes at `--jobs=0`. The rule hashes are those of the table of "Levels 1, 6 and 7 under each preset" and, for
the fixture, of part two. The numbers of range 1 are those of its `--json` run, cell by cell (24 paired cells, points and wins: equal
to the printed digit), and the text of range 1 at `--jobs=7` is the text at `--jobs=0` (`cmp`). Normal is `[1]` and reads 0.00 points
under every rules, 24.94 to 24.96 % wins. The columns: `6` and `7` are the levels as shipped (the gate on), "gate off" is
`planWorthMin=0`, the levels as they were before this entry. The ranges spent by this entry are these two and, for the threshold
only, `--first=4000 --seeds=20000`.

### Points a hand, the paired difference against Normal

Range 1:

| rules | level 6 | level 6, gate off | level 7 | level 7, gate off |
|-------|---------|-------------------|---------|-------------------|
| `classic` | +6.54 +- 1.03, significant | +6.54 +- 1.03, significant | +8.57 +- 1.14, significant | +8.57 +- 1.14, significant |
| `no-east-factor` | +4.22 +- 0.65, significant | +4.22 +- 0.65, significant | +5.65 +- 0.71, significant | +5.65 +- 0.71, significant |
| `no-calling` | +6.54 +- 1.03, significant | +6.54 +- 1.03, significant | +8.57 +- 1.13, significant | +8.57 +- 1.13, significant |
| `classic-flowers` | +16.25 +- 1.84, significant | +16.25 +- 1.84, significant | +20.22 +- 2.17, significant | +20.22 +- 2.17, significant |
| `no-one-suit` | +0.00 +- 0.00 | -8.30 +- 0.74, significant | +4.06 +- 0.75, significant | -7.23 +- 0.85, significant |
| `one-suit-points` | +3.63 +- 0.84, significant | +3.63 +- 0.84, significant | +5.82 +- 0.95, significant | +5.82 +- 0.95, significant |

Range 2:

| rules | level 6 | level 6, gate off | level 7 | level 7, gate off |
|-------|---------|-------------------|---------|-------------------|
| `classic` | +6.62 +- 1.00, significant | +6.62 +- 1.00, significant | +8.13 +- 1.09, significant | +8.13 +- 1.09, significant |
| `no-east-factor` | +4.41 +- 0.64, significant | +4.41 +- 0.64, significant | +5.49 +- 0.70, significant | +5.49 +- 0.70, significant |
| `no-calling` | +6.58 +- 1.00, significant | +6.58 +- 1.00, significant | +8.23 +- 1.09, significant | +8.23 +- 1.09, significant |
| `classic-flowers` | +14.52 +- 1.85, significant | +14.52 +- 1.85, significant | +17.84 +- 2.17, significant | +17.84 +- 2.17, significant |
| `no-one-suit` | +0.00 +- 0.00 | -8.20 +- 0.71, significant | +3.02 +- 0.73, significant | -7.57 +- 0.81, significant |
| `one-suit-points` | +3.72 +- 0.81, significant | +3.72 +- 0.81, significant | +5.39 +- 0.91, significant | +5.39 +- 0.91, significant |

### Wins %, the price

Range 1:

| rules | level 6 | level 6, gate off | level 7 | level 7, gate off |
|-------|---------|-------------------|---------|-------------------|
| `classic` | -4.46 +- 0.17, significant | -4.46 +- 0.17, significant | -5.42 +- 0.23, significant | -5.42 +- 0.23, significant |
| `no-east-factor` | -4.46 +- 0.17, significant | -4.46 +- 0.17, significant | -5.28 +- 0.23, significant | -5.28 +- 0.23, significant |
| `no-calling` | -4.46 +- 0.17, significant | -4.46 +- 0.17, significant | -5.40 +- 0.23, significant | -5.40 +- 0.23, significant |
| `classic-flowers` | -4.50 +- 0.17, significant | -4.50 +- 0.17, significant | -4.91 +- 0.22, significant | -4.91 +- 0.22, significant |
| `no-one-suit` | +0.00 +- 0.00 | -4.46 +- 0.17, significant | -0.22 +- 0.22 | -5.42 +- 0.23, significant |
| `one-suit-points` | -4.46 +- 0.17, significant | -4.46 +- 0.17, significant | -5.42 +- 0.23, significant | -5.42 +- 0.23, significant |

Range 2:

| rules | level 6 | level 6, gate off | level 7 | level 7, gate off |
|-------|---------|-------------------|---------|-------------------|
| `classic` | -4.40 +- 0.17, significant | -4.40 +- 0.17, significant | -5.42 +- 0.23, significant | -5.42 +- 0.23, significant |
| `no-east-factor` | -4.40 +- 0.17, significant | -4.40 +- 0.17, significant | -5.28 +- 0.23, significant | -5.28 +- 0.23, significant |
| `no-calling` | -4.40 +- 0.17, significant | -4.40 +- 0.17, significant | -5.41 +- 0.23, significant | -5.41 +- 0.23, significant |
| `classic-flowers` | -4.48 +- 0.17, significant | -4.48 +- 0.17, significant | -5.00 +- 0.23, significant | -5.00 +- 0.23, significant |
| `no-one-suit` | +0.00 +- 0.00 | -4.40 +- 0.17, significant | -0.38 +- 0.22, significant | -5.42 +- 0.23, significant |
| `one-suit-points` | -4.40 +- 0.17, significant | -4.40 +- 0.17, significant | -5.42 +- 0.23, significant | -5.42 +- 0.23, significant |

### The verdict, rule by rule

1. **The classic does not move: holds.** On the classic, `no-east-factor`, `no-calling` and `classic-flowers` the cell of `6` equals that
   of `6:planWorthMin=0` and `7` that of `7:planWorthMin=0` to the printed digit, points and wins, on both ranges (the gate asks the
   rules, finds the line paying and the play is the same, rng stream included). The fixture's cells equal too: its ratio 1333 is above
   the threshold 1150.
2. **`no-one-suit`, the goal: holds, and better than asked.** Level 6 reads **+0.00 +- 0.00 points and +0.00 +- 0.00 wins** on both
   ranges: it plays as Normal. Level 7 is **above Normal**, +4.06 +- 0.75 and +3.02 +- 0.73 points a hand (not below on either range),
   for a price of -0.22 +- 0.22 (not significant) and -0.38 +- 0.22 wins. Over the same level with the gate off the gain is +8.30
   and +8.20 points a hand for level 6 (-8.30 and -8.20 to +0.00) and +11.29 and +10.59 for level 7 (-7.23 and -7.57 to +4.06 and
   +3.02). So the weights of level 7, which were tuned on the classic, hold on a preset that has no one-suit line: what lost points under
   `no-one-suit` was the plan, and without it level 7 is a weighted player above Normal, as it is under the classic. No entry about the
   weights is needed.
3. **The fixture: the threshold is right for this table.** The gate left the plan on (1333 >= 1150) and the gated levels equal the gate-off
   ones; both are above Normal on both ranges: level 6 +3.63 +- 0.84 and +3.72 +- 0.81, level 7 +5.82 +- 0.95 and +5.39 +- 0.91 (about 55 %
   and 67 % of the classic's leads again, as in the exploration). Where the gate left the plan on it was right to; no entry.
4. **What a shipped level plays stays the owner's: holds.** The entry changes levels 6 and 7 (and so 8 to 10, which played 7 then) exactly as the
   owner decided: the plan asks the rules. The diff of `ComputerLevel.h` has one new field, `planWorthMin`, on `kLevel6Profile` and
   nowhere else, the player's `ProfileFor` and the arena's plan trace are the only places that read it, levels 1 to 5 carry 0 (`ComputerPlansTest`), and the classic's cells above
   are the old ones to the digit (rule 1). No other value of any level moved.

### What follows (for the entry)

- `hong-kong` came to `main` after these runs: part four.
- Level 8 on decide once (`docs/bot-search.md`, "Decide once"): built on level 7's profile, so it keeps the gate.
- Nothing about the weights of level 7 under `no-one-suit` (rule 2 found it above Normal), nothing about the threshold (rule 3 found it right).

## Levels 6 and 7 read the rules: `hong-kong` (part four)

`hong-kong` came to `main` after the judged runs. It is the first shipped preset on which the minimum branch of the worth rule
answers: a line counts fan, a table turns the fan into points and a win needs 3 fan. The typical hand scores 4 fan with the mixed
suit (the 3 of its line and the 1 of a hand with no bonus tile) and 1 without it, so the line is what lifts the hand to the minimum
and the plan pays whatever the ratio (`tests/RuleQuestionsTest.cpp`). Before the gate levels 6 and 7 were +5.31 +- 0.27 and
+5.55 +- 0.28 points a hand over Normal there (`docs/rules-hong-kong.md`, seeds 4000 .. 13999).
`ComputerPlanWorthHeavyTest` holds that whole hands of both levels under it, as shipped, are those with `planWorthMin = 0`.

### The runs and the rule of the verdict, fixed before any of them

Release arena, `A` is `build/macos-release/bin/BagiMahjongArena`; both ranges are fresh and each is played once:

```bash
H="--matrix=classic,hong-kong --focus=normal,6,6:planWorthMin=0,7,7:planWorthMin=0 --others=normal --jobs=0"
A $H --first=42000000 --seeds=20000      # range 3: 42 000 000 .. 42 019 999
A $H --first=43000000 --seeds=20000      # range 4: 43 000 000 .. 43 019 999
```

Criterion: points a hand, the paired difference against Normal with its 95 % interval; wins % is the price. Both must hold on both
ranges:

1. Under each rules the gated and the ungated level are **equal cell by cell** to the printed digit, points and wins (the gate says
   "pays", so the hands are the same).
2. Under `hong-kong` both levels are **significantly above Normal** in points a hand.

If the cells are not equal under `hong-kong`, find why and fix the **form of the question** (the typical hand priced in the rules'
own unit, the minimum included): no check of a preset's name, no threshold per preset, and the classic does not move. A fixed form
is judged on other fresh ranges.

### The tables

Played once each with the commands above, Release arena of the commit `e9f8aa1` (the one that holds the rule above), Apple M4 Pro,
14 cores, about 3 minutes a range, 80 000 hands a player under each rules. The rule hashes as the runs printed them: `classic`
`c54865f1b66b5faf`, `hong-kong` `18c75ac933e7d05e`. Normal is `[1]` and reads 0.00 points under both rules; it wins 24.95 % of its
hands under the classic on both ranges, 15.72 and 15.85 % under `hong-kong`. The ranges spent are `42 000 000 .. 42 019 999` and
`43 000 000 .. 43 019 999`.

Points a hand, the paired difference against Normal, every cell marked `significant`:

| range | rules | level 6 | level 6, gate off | level 7 | level 7, gate off |
|-------|-------|---------|-------------------|---------|-------------------|
| 3 | `classic` | +6.18 +- 1.02 | +6.18 +- 1.02 | +9.03 +- 1.12 | +9.03 +- 1.12 |
| 3 | `hong-kong` | +5.40 +- 0.19 | +5.40 +- 0.19 | +5.59 +- 0.19 | +5.59 +- 0.19 |
| 4 | `classic` | +6.83 +- 1.01 | +6.83 +- 1.01 | +8.87 +- 1.10 | +8.87 +- 1.10 |
| 4 | `hong-kong` | +5.43 +- 0.19 | +5.43 +- 0.19 | +5.67 +- 0.20 | +5.67 +- 0.20 |

Wins %, the same differences, every cell marked `significant`:

| range | rules | level 6 | level 6, gate off | level 7 | level 7, gate off |
|-------|-------|---------|-------------------|---------|-------------------|
| 3 | `classic` | -4.46 +- 0.17 | -4.46 +- 0.17 | -5.20 +- 0.23 | -5.20 +- 0.23 |
| 3 | `hong-kong` | +5.48 +- 0.23 | +5.48 +- 0.23 | +6.14 +- 0.25 | +6.14 +- 0.25 |
| 4 | `classic` | -4.38 +- 0.17 | -4.38 +- 0.17 | -5.34 +- 0.23 | -5.34 +- 0.23 |
| 4 | `hong-kong` | +5.35 +- 0.23 | +5.35 +- 0.23 | +6.14 +- 0.25 | +6.14 +- 0.25 |

### The verdict

1. **Equal cell by cell: holds**, under both rules, on both ranges, points and wins.
2. **Above Normal under `hong-kong`: holds.** Level 6 is +5.40 and +5.43 points a hand and level 7 +5.59 and +5.67, intervals above
   0, in step with the +5.31 and +5.55 of before the gate. A level 6 without its plan is Normal, so its lead there is the plan's own;
   level 7 without its plan was not measured under `hong-kong`.

The gate does not make levels 6 and 7 weaker under `hong-kong`: it leaves their plan on, and the form of the question stays.

## Level 8 under each preset

The record of the level 8 of the commit `54b42cf`, which decided once under every rules; under `hong-kong` it does not any more
("Level 8 below level 7 under `hong-kong`", the next section).

Level 8 (level 7 that decides once per hand whether to play its plan: `docs/bot-search.md`, "Level 8: level 7 that decides once")
against level 7, under every shipped preset, both as one seat against three Normal seats. The rule of the verdict stands in that
section and was written before any number: a preset reads *above* or *below* level 7 when the paired difference of points a hand is
significant with that sign on **both** ranges, else *not resolved*; under `no-one-suit` every cell has to be exactly 0; wins % is
reported and decides nothing.

Release arena (`macos-release`) of the commit `54b42cf`, 2026-12-02, Apple M4 Pro, 14 logical cores shared with other sessions,
about 10 minutes a range; 80 000 hands a player under each rules, each range played once. `A` is
`build/macos-release/bin/BagiMahjongArena`:

```bash
M="--matrix=classic,no-one-suit,no-east-factor,no-calling,classic-flowers,hong-kong --focus=7,8 --others=normal"
A $M --first=51000000 --seeds=20000 --jobs=0     # range 5: 51 000 000 .. 51 019 999
A $M --first=52000000 --seeds=20000 --jobs=0     # range 6: 52 000 000 .. 52 019 999
```

The rule hashes as both runs printed them: `classic` `c54865f1b66b5faf`, `no-one-suit` `697c832cdc19083b`, `no-east-factor`
`c544ddf1b66842c0`, `no-calling` `43d44c2b963a62c8`, `classic-flowers` `a976d7f89641ae6c`, `hong-kong` `18c75ac933e7d05e`.

Points a hand. Level 7's own points against three Normal seats are its difference to Normal (Normal reads 0 by construction); the
middle column is the run's paired row; the last is the sum of the two, which has no interval of its own:

| range | rules | level 7 against Normal | level 8 against level 7 | level 8 against Normal |
|-------|-------|------------------------|-------------------------|------------------------|
| 5 | `classic` | +8.66 +- 1.11 | +1.76 +- 0.58, significant | +10.42 |
| 5 | `no-one-suit` | +3.86 +- 0.72 | +0.00 +- 0.00 | +3.86 |
| 5 | `no-east-factor` | +5.71 +- 0.70 | +1.15 +- 0.37, significant | +6.86 |
| 5 | `no-calling` | +8.62 +- 1.11 | +1.76 +- 0.59, significant | +10.38 |
| 5 | `classic-flowers` | +19.50 +- 2.14 | +0.63 +- 1.16 | +20.13 |
| 5 | `hong-kong` | +5.59 +- 0.20 | -1.60 +- 0.12, significant | +3.99 |
| 6 | `classic` | +9.01 +- 1.12 | +1.37 +- 0.61, significant | +10.38 |
| 6 | `no-one-suit` | +3.92 +- 0.71 | +0.00 +- 0.00 | +3.92 |
| 6 | `no-east-factor` | +6.01 +- 0.71 | +0.91 +- 0.38, significant | +6.92 |
| 6 | `no-calling` | +9.09 +- 1.12 | +1.38 +- 0.61, significant | +10.47 |
| 6 | `classic-flowers` | +21.26 +- 2.20 | +0.20 +- 1.20 | +21.46 |
| 6 | `hong-kong` | +5.81 +- 0.20 | -1.70 +- 0.13, significant | +4.11 |

Wins %: level 7's own share, and level 8 against level 7, paired:

| rules | level 7, range 5 | level 8 against level 7, range 5 | level 7, range 6 | level 8 against level 7, range 6 |
|-------|------------------|----------------------------------|------------------|----------------------------------|
| `classic` | 19.53 +- 0.23 | +2.56 +- 0.13, significant | 19.68 +- 0.23 | +2.60 +- 0.13, significant |
| `no-one-suit` | 24.65 +- 0.22 | +0.00 +- 0.00 | 24.80 +- 0.22 | +0.00 +- 0.00 |
| `no-east-factor` | 19.68 +- 0.23 | +2.54 +- 0.13, significant | 19.80 +- 0.23 | +2.56 +- 0.13, significant |
| `no-calling` | 19.51 +- 0.23 | +2.61 +- 0.13, significant | 19.70 +- 0.23 | +2.62 +- 0.13, significant |
| `classic-flowers` | 20.10 +- 0.23 | +2.34 +- 0.12, significant | 20.30 +- 0.23 | +2.19 +- 0.12, significant |
| `hong-kong` | 21.88 +- 0.25 | -1.47 +- 0.15, significant | 22.22 +- 0.25 | -1.51 +- 0.14, significant |

The verdict per preset:

| rules | level 8 against level 7 |
|-------|-------------------------|
| `classic` | above (the 250 000 seeds of the confirmation: +1.33 +- 0.17) |
| `no-one-suit` | not resolved: every cell is exactly 0, as the rule requires (the gate of `planWorthMin` leaves no plan, so the knobs are not read) |
| `no-east-factor` | above |
| `no-calling` | above |
| `classic-flowers` | not resolved in points (the intervals of this preset's large scores are wide), though it wins more hands on both ranges |
| `hong-kong` | **below** |

**`hong-kong`:** level 8 loses 1.60 and 1.70 points a hand to level 7 and about 1.5 points of wins %, where under the classic it wins more;
by the sums it stays above Normal. Why was not looked into. A guess that no run backs: the one-suit line is what lifts the typical hand to
the minimum there ("Levels 6 and 7 read the rules: `hong-kong`"), so the hand a refusal falls back to has less to win with than under the
classic. Nothing was changed for it in that entry; the follow-up entry, as text for the conductor to file (done: the next section):

> **Title:** Mahjong: level 8 is below level 7 under `hong-kong`.
> **Where:** `src/Mahjong/Game/ComputerPlans.{h,cpp}` (`PlanDecision`, `PlanWorthGate`), `src/Mahjong/Game/ComputerLevel.h`, `docs/rule-effects.md`,
> `docs/bot-search.md`.
> **Why:** `docs/rule-effects.md`, "Level 8 under each preset": level 8 against level 7 is -1.60 +- 0.12 and -1.70 +- 0.13 points a hand and
> -1.47 and -1.51 points of wins % on 51 000 000 and 52 000 000, while it is above level 7 under `classic`, `no-east-factor` and `no-calling`.
> **Acceptance:** a run shows which refusals lose there (`7:planDecideGap=2` and `7:planDecideFrom=3` apart, on an exploration range); the
> remedy is a question asked of the rules (no check of a preset's name, no threshold per preset); under `hong-kong` level 8 is not below
> level 7 on two fresh ranges; level 8's play under the classic does not move.

## Level 8 below level 7 under `hong-kong`

The entry of the text above (`mahjong-level-8-hong-kong`). First the diagnosis: which of level 8's two refusals loses there, and which
remedy that picks. The remedy is a question asked of the rules, "is the one-suit line what lifts the typical hand to the minimum?"
(`OneSuitPayoffs`: the hand with the line wins, its twin without it does not), and where the answer is yes the decide knob or knobs the
diagnosis does not keep are not read. Then the question as built, and its judgment on two fresh ranges. **The outcome:** under
`hong-kong` level 8 reads neither decide knob and is level 7; elsewhere it plays as before.

### The runs and the rule of the diagnosis, fixed before any of them

Release arena, `A` is `build/macos-release/bin/BagiMahjongArena`, all on the exploration range `--first=4000` (reusable for
exploration, never for judging). `tests/arena_rules/one-suit-lifts.xml` is a measurement fixture that ships nowhere: the classic with
`minimumScore` 40, under which the typical hand (50 with the line, 30 without it) is lifted by the line too, on a table of another
scale than `hong-kong`.

```bash
F='7,7:planDecideGap=2,7:planDecideFrom=3,8,7:handPlan=0'
# 0. determinism: the two files are equal under cmp
A --rules=hong-kong --focus=$F --others=normal --first=4000 --seeds=200 --jobs=1
A --rules=hong-kong --focus=$F --others=normal --first=4000 --seeds=200 --jobs=0
# 1. the two refusals apart, both, and level 7 with no plan
A --rules=hong-kong --focus=$F --others=normal --first=4000 --seeds=60000 --jobs=0
# 2. where the plan hands end
A --plan-failures --focus=7 --rules=hong-kong --others=normal --first=4000 --seeds=60000 --jobs=0
# 3. the second table where the line lifts, reported only
A --matrix=hong-kong,tests/arena_rules/one-suit-lifts.xml --focus=7,7:planDecideGap=2,7:planDecideFrom=3,8 --others=normal --first=4000 --seeds=20000 --jobs=0
```

The rule:

1. Run 0 equal, else a defect, found first.
2. Premise: in run 1 the paired points a hand of `8` against `7` is negative with an interval that excludes 0. If not, stop: no code
   changes.
3. A decide knob **stays** under rules where the line lifts only if its own paired row of run 1 (`7:planDecideGap=2`,
   `7:planDecideFrom=3`) is positive with an interval that excludes 0. Neither stays: **remedy A**, both knobs are not read there (level
   8 is level 7). Exactly one stays: **remedy B**, only the other is not read there. Both stay while `8` is below: remedy B keeping the
   one with the larger mean. No other value of G or N is tried.
4. Run 3 decides nothing. If the old level 8 is above level 7 on `one-suit-lifts`, the question gives up a gain on that table: recorded
   for the owner; no threshold is added to tell the tables apart.
5. The guess of "Level 8 under each preset" (the hand a refusal falls back to has less to win with) is read from runs 1 and 2 and
   decides nothing.

Played 2026-12-03 with the Release arena built from the commit `3cef990` (`main`, before any code of the entry), Apple M4 Pro, 14
logical cores shared with other sessions. Wall times: run 0 27 s for both, run 1 15 min 9 s, run 2 6 min 42 s, run 3 10 min 2 s. The
hashes as the runs printed them: `hong-kong` `18c75ac933e7d05e`, `one-suit-lifts` `f7f507592f2385fb`. **Run 0 holds:** the outputs of
`--jobs=1` and `--jobs=0` are equal under `cmp`.

### Run 1: the two refusals apart

`hong-kong`, seeds 4000 .. 63999, 240 000 hands a player, three Normal seats:

| player | wins % | points a hand | against `7`: points a hand | against `7`: wins % |
|--------|--------|---------------|----------------------------|---------------------|
| `7` | 21.92 +- 0.14 | 5.65 +- 0.11 | | |
| `7:planDecideGap=2` | 20.82 +- 0.14 | 4.33 +- 0.10 | -1.32 +- 0.06, significant | -1.10 +- 0.08, significant |
| `7:planDecideFrom=3` | 21.24 +- 0.14 | 4.87 +- 0.10 | -0.77 +- 0.05, significant | -0.68 +- 0.06, significant |
| `8` | 20.48 +- 0.14 | 3.98 +- 0.09 | -1.67 +- 0.07, significant | -1.44 +- 0.08, significant |
| `7:handPlan=0` | 17.48 +- 0.11 | 0.98 +- 0.05 | -4.66 +- 0.11, significant | -4.43 +- 0.13, significant |

**The premise holds** (rule 2): `8` is -1.67 +- 0.07 against `7`. **Neither knob stays** (rule 3): each refusal alone loses, the gap
more than the late turn-on. **The remedy is A:** where the line lifts, level 8 reads neither decide knob and is level 7.

### Run 2: where the plan hands end under `hong-kong`

`--plan-failures` of level 7, seeds 4000 .. 63999: 86 610 plan hands of 240 000 (36.09 %); never active and different from the
comparator: 0, as expected. On the plan hands the plan run takes 15.95 points a hand and the comparator (level 7 without its plan, the
hand a refusal falls back to) 3.02: +12.92 +- 0.30. How the plan hands end, percent of them (the comparator's column is the sum of the
columns of the report's cross table):

| end | with the plan | comparator |
|-----|---------------|------------|
| won one-suit | 29.25 | 3.66 |
| won other | 3.33 | 16.63 |
| lost, own discard | 3.69 | 4.11 |
| lost, other | 36.75 | 40.27 |
| drawn | 26.98 | 35.33 |

The plan minus the comparator, points per plan hand, beside the classic's run of the same command without `--rules` (`docs/bot-search.md`,
"Where the plan hands end" and "Decide once (stage 3)"; the points are those of each table, so signs compare and sizes do not). Part 4
clamps a negative ceiling to 0, so the signs are those of parts 2 and 5:

| plan hands, by the state at the turn-on | share under `hong-kong` | `hong-kong` | `classic` |
|-----------------------------------------|-------------------------|-------------|-----------|
| all | 100 % | +12.92 +- 0.30 | +9.69 +- 1.67 |
| plan minus whole shanten 2 | 35.61 % | +10.02 +- 0.43 | -8.34 +- 2.37 |
| plan minus whole shanten 3+ | 4.69 % | +1.80 +- 0.73 | -19.78 +- 5.31 |
| the gap set (2 and 3+) | 40.30 % | +9.06 +- 0.39 | -9.23 +- 2.23 |
| discards 3-5 | 14.52 % | +11.22 +- 0.75 | -11.12 +- 2.76 |
| discards 6-8 | 8.34 % | +5.35 +- 0.72 | -11.43 +- 3.50 |
| discards 9+ | 8.21 % | +0.73 +- 0.37 | -6.59 +- 4.15 |

Every `hong-kong` row is significant. In the cross table (part 5) the plan is behind its comparator with an interval that excludes 0 in
one cell, plan minus whole 3+ turned on at discard 9 or later (-0.41 +- 0.38, 2.30 % of the plan hands).

### Run 3: the second table where the line lifts (decides nothing)

Seeds 4000 .. 23999, 80 000 hands a player under each rules, `[1]` is level 7:

| rules | level 7, points a hand | `7:planDecideGap=2` against it | `7:planDecideFrom=3` against it | `8` against it |
|-------|------------------------|--------------------------------|---------------------------------|----------------|
| `hong-kong` | +5.63 +- 0.19 | -1.29 +- 0.10, significant | -0.75 +- 0.08, significant | -1.64 +- 0.12, significant |
| `one-suit-lifts` | +25.36 +- 1.58 | -3.14 +- 0.85, significant | -0.21 +- 0.60 | -3.40 +- 0.93, significant |

| rules | level 7, wins % | `7:planDecideGap=2` against it | `7:planDecideFrom=3` against it | `8` against it |
|-------|-----------------|--------------------------------|---------------------------------|----------------|
| `hong-kong` | 21.95 +- 0.25 | -1.04 +- 0.13, significant | -0.65 +- 0.10, significant | -1.37 +- 0.14, significant |
| `one-suit-lifts` | 20.08 +- 0.25 | +1.81 +- 0.13, significant | +1.08 +- 0.10, significant | +2.11 +- 0.14, significant |

The old level 8 is **below** level 7 on `one-suit-lifts` too, so on this table the question gives up no gain. There the refusals win
more hands and still lose points; the loss is the gap's, and the late turn-on alone is not resolved.

### The guess, read from the numbers

- **What backs it.** The plan itself is worth +4.66 +- 0.11 points a hand over all hands there (`7:handPlan=0`), and on the hands where it
  turns on the fallback takes 3.02 points against 15.95, wins 20.29 % of them against 32.58 % and draws more. The hands each knob
  refuses, which under the classic play better without the plan, play better **with** it under `hong-kong`, in every bin of the table
  above. The two numbers agree with run 1: the gap set's +9.06 a hand over 34 904 of 240 000 hands is the 1.32 that
  `7:planDecideGap=2` loses, and the turn-on rows of part 4 give `planDecideFrom=3` the same -0.77 +- 0.05.
- **The minimum alone is enough to turn the sign of the gap's refusals.** `one-suit-lifts` differs from the classic in the minimum only,
  and there `8` and `7:planDecideGap=2` are below level 7, while under the classic both are above it ("Level 8 under each preset";
  `docs/bot-search.md`, "Decide once (stage 3)"; other seed ranges, so two readings and not a paired one).
- **What they do not back.** That the minimum is the whole cause under `hong-kong`: the preset also changes the table, the payments,
  East's factor, the tile set and the declaration, and no run took them apart. Nor a size: points of two tables are not one scale.

### The question, and the knob

`OneSuitPayoffs::LineLiftsToWin` (`RuleQuestions.h`): the typical hand with its one-suit line wins and its twin without the line does
not. It reads the score table only: no preset name and no new number. Why not "is a minimum asked": a minimum that both hands meet
changes nothing about the hand a refusal falls back to (the classic under a minimum of 20 is such a table), and one that neither meets
leaves the line without a lift. `LevelProfile::planDecideUnlessLifted` is on in level 8: where the answer is yes neither decide
knob is read, so level 8 is level 7 there, and `8:classicNet=0,planDecideUnlessLifted=0` is level 8 as it was before. Of the shipped presets only
`hong-kong` answers yes (`tests/RuleQuestionsTest.cpp`).

### The judgment: the runs and the rule of the verdict, fixed before any of them

```bash
# J. the judgment, each fresh range played once
A --rules=hong-kong --focus=7,8,8:classicNet=0,planDecideUnlessLifted=0 --others=normal --first=71000000 --seeds=20000 --jobs=0
A --rules=hong-kong --focus=7,8,8:classicNet=0,planDecideUnlessLifted=0 --others=normal --first=72000000 --seeds=20000 --jobs=0
# U. nothing moves elsewhere (exploration range, decides nothing about strength)
A --matrix=classic,no-one-suit,no-east-factor,no-calling,classic-flowers --focus=8:classicNet=0,planDecideUnlessLifted=0,8:classicNet=0 --others=normal --first=4000 --seeds=5000 --jobs=0 --json
# R. the second table where the line lifts, reported only
A --rules=tests/arena_rules/one-suit-lifts.xml --focus=7,8,8:classicNet=0,planDecideUnlessLifted=0 --others=normal --first=71000000 --seeds=20000 --jobs=0
```

The commands are written as the arena takes them now; the text and the tables below name the players as they were typed then.

The criterion is points a hand; wins % is reported. J: on **each** range the paired row of `8` against `7` is not negative with an
interval that excludes 0, and with neither knob read it has to be exactly `+0.00 +- 0.00` in points and wins (else a defect of the
wiring). The old level 8 is the control, expected below level 7. U: in every preset the paired difference of `8` against the old level
8 is exactly 0 in points, wins and half-widths. R decides nothing. If no question of the rules lifted level 8 to level 7, the levels
stayed as they were and the owner got the numbers.

Played 2026-12-03 with the Release arena of the commit `9a39f5d`, the same machine. Wall times: J 3 min 15 s and 4 min 21 s, U 1 min
30 s, R 1 min 49 s.

**J**, `hong-kong` (`18c75ac933e7d05e`), 80 000 hands a player, three Normal seats:

| range | player | wins % | points a hand | against `7`: points a hand | against `7`: wins % |
|-------|--------|--------|---------------|----------------------------|---------------------|
| 71 000 000 | `7` | 21.90 +- 0.25 | 5.46 +- 0.19 | | |
| 71 000 000 | `8` | 21.90 +- 0.25 | 5.46 +- 0.19 | +0.00 +- 0.00 | +0.00 +- 0.00 |
| 71 000 000 | `8:planDecideUnlessLifted=0` | 20.55 +- 0.23 | 3.96 +- 0.16 | -1.51 +- 0.11, significant | -1.35 +- 0.14, significant |
| 72 000 000 | `7` | 22.20 +- 0.25 | 5.83 +- 0.19 | | |
| 72 000 000 | `8` | 22.20 +- 0.25 | 5.83 +- 0.19 | +0.00 +- 0.00 | +0.00 +- 0.00 |
| 72 000 000 | `8:planDecideUnlessLifted=0` | 20.60 +- 0.23 | 4.09 +- 0.16 | -1.74 +- 0.12, significant | -1.60 +- 0.15, significant |

**U**, seeds 4000 .. 8999, 20 000 hands a player under each rules: in `classic`, `no-one-suit`, `no-east-factor`, `no-calling` and
`classic-flowers` the paired difference of `8` against `8:planDecideUnlessLifted=0` is mean 0.0 with half-width 0.0 in points a hand,
wins %, gave-the-win share and standing score (the JSON's six decimals), and every other number of the two players is the same.

**R**, `one-suit-lifts` (`f7f507592f2385fb`), seeds 71 000 000 .. 71 019 999:

| player | wins % | points a hand | against `7`: points a hand | against `7`: wins % |
|--------|--------|---------------|----------------------------|---------------------|
| `7` | 19.96 +- 0.25 | 24.31 +- 1.59 | | |
| `8` | 19.96 +- 0.25 | 24.31 +- 1.59 | +0.00 +- 0.00 | +0.00 +- 0.00 |
| `8:planDecideUnlessLifted=0` | 22.16 +- 0.25 | 21.64 +- 1.44 | -2.67 +- 0.93, significant | +2.20 +- 0.15, significant |

### The verdict

1. **J holds on both ranges:** level 8 is level 7 under `hong-kong`, exactly, and the old level 8 is below it (-1.51 +- 0.11 and -1.74
   +- 0.12 points a hand). So level 8 is not below level 7 there; it is not above it either: the scale has no step over 7 under this
   preset.
2. **U holds:** nothing moves under the other shipped presets, the classic included.
3. **R:** on `one-suit-lifts` too the old level 8 is below level 7 in points, for more wins; the question gives up no gain there.

**Ranges spent:** `71 000 000 .. 71 019 999` and `72 000 000 .. 72 019 999`; `--first=4000` for the diagnosis and U, exploration only.

## Not measured

No weights were trained under a preset, so whether a bot of its own beats Normal there is open (`docs/bot-weights.md`, "Under a
rule preset", has the commands). The tuner ran one small generation under `no-calling` against this arena to show that the path
works, which is not a result. A preset added later adds its rows here.

The plan of levels 6 and 7 now reads the preset (the section "Levels 6 and 7 read the rules"): where the typical one-suit hand pays
less than 1.15 times its twin and the line is not what lifts it to a minimum, level 6 is Normal and level 7 its weights alone. That
was measured on six shipped presets (`hong-kong` in part four) and on one made table (the fixture of the entry); a preset whose
ratio lies elsewhere is a case of the same rule, not a measurement. The
plan study per class of hand, which says on which hands a plan gains, was played on the classic only (`docs/bot-search.md`,
"Whole-hand plans: the study"; under the other presets it is the entry `mahjong-arena-plan-study-rule-sets`), and the weights of
level 7 were tuned on the classic (under `no-one-suit` they hold above Normal without the plan, as part three says). Hong Kong is shipped (`docs/rules-hong-kong.md`); riichi is shipped (`docs/rules-riichi.md`) and not measured here; a
preset added later adds its rows to the tables of the sections of the levels above by the same commands with its name in `--matrix`.
Which difference of `hong-kong` from the classic makes level 8's refusals lose there was not taken apart: the diagnosis ("Level 8
below level 7 under `hong-kong`") shows which hands lose, and that a minimum the line lifts the typical hand to is enough on the
classic's table for the gap's refusals to lose.
