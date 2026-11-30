# What the shipped rule presets change

The three house variants of `config/rules/` and the classic with flowers, each against the classic, measured by the bot arena
(`docs/bot-arena.md`: "What a rule changes" and "The matrix: rules x players" explain every column). **Every number is of the
Normal computer player.** It reads the rules from its view but is tuned for none of the presets, and its measured constants are the
classic's, so a page of numbers says what a rule does to a table that Normal plays, not how people who adapt to it would play.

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

## Not measured

No weights were trained under a preset, so whether a bot of its own beats Normal there is open (`docs/bot-weights.md`, "Under a
rule preset", has the commands). The tuner ran one small generation under `no-calling` against this arena to show that the path
works, which is not a result. A preset added later adds its rows here.
