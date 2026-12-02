# The preset `hong-kong`

Hong Kong Old Style over the classic procedure: a hand scores **fan**, a table turns the fan into points, and a hand needs **3 fan** to win. The preset is the file `config/rules/MahjongRulesHongKong.xml` and nothing else: no C++ holds a number of it. How a preset file reads and what a formula may ask: `src/Mahjong/Rules/CLAUDE.md`, `docs/rules-in-data.md`.

**Where the list comes from.** The list, the fan and the payments are the architect's choice (decided by the owner, 2026-12-01), written from memory of the common Hong Kong Old Style lists (the Wikipedia article "Hong Kong mahjong" and the rule pages of the usual online clients). They are **not checked line by line against a live client**, and no network was there when they were written. Where the lists differ the commoner value is taken. The values least certain are: four concealed pungs (13 here, 8 in some lists), mixed orphans (7 with all pungs), the seven pairs rows, and the payment of a discard (twice, by the discarder alone).

## What a fan is here

A fan is the `doubles` of a line of the score table (a line is worth no points in this preset), and the total of a hand is the sum of its lines. The doubles of each line are held to 0..31 by the code and the sum of the lines saturates; the table below holds everything from 13 fan on to the same value.

Patterns that imply others are written **net**: the sets' own lines stay, so the usual total is the usual value (little three dragons 3 + the two dragon pungs 2 = 5; all honours 7 + all pungs 3 = 10).

| Fan | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 and more |
|-----|---|---|---|---|---|---|---|---|---|---|----|----|----|-------------|
| Points of one share | 0 | 1 | 2 | 8 | 16 | 24 | 32 | 48 | 64 | 96 | 128 | 192 | 256 | 384 |

The table is the formula `totals.raw` (`at(total.doubles, ...)`: an index past the end gives the last entry, so the last entry is the limit). Rounding is 1: the score of a hand is the table's value, capped by the limit of the match (a smaller limit of the setting still cuts at the limit itself, as rounding is 1: with 100 a hand of 10 fan or more pays 100; the default 500 cuts nothing).

## The minimum

A win needs **3 fan**, which is the points of 3 fan: `play.minimumScore` is 8. The rules ask the minimum of the score (`scored.score >= 8`), so a limit row (a hand with a score and no fan) meets it too. 1 and 2 fan are in the table only so that it has no hole. The table has to keep increasing from 3 fan on, or "8 points" would stop meaning "3 fan"; a test holds it.

No declaration is needed to win (`callingRequired` false), there is no double for East, the 144 tiles are in play (flowers and seasons), chows and kong robbing are as in the classic, a won hand and a drawn hand repeat East as in the classic.

## Payments

V is the points of the table for the winner's fan.

- A self-draw: each of the other three seats pays V.
- A win on a discard, or on the tile of a robbed kong: the discarder alone pays 2 V, the other two pay nothing.
- A drawn hand pays nothing. East's factor is 1 (East pays and receives as any seat).

Why: the shooter pays more, as the entry asks, and a self-draw has its own fan already; the totals 3 V and 2 V are near.

## The list

Each row is a line of the file; the group is the group of the score table, the kind is the `ScoreKind` of the line (the words on the end screen: `score.kind.<Kind>` of `config/UIStrings.xml`). A `new` kind is one this preset brought.

| Pattern | Fan | Group | Kind |
|---------|-----|-------|------|
| Self-drawn (also on a loose tile) | 1 | winner | `WinTileFromWall` |
| Concealed hand: no meld made by a claim (a kong of the hand is concealed, and so is a set a winning discard completes); 1 on a discard, 2 on a self-draw | 1 / 2 | shape | `FullyConcealed` |
| Win on the replacement tile of a kong | 1 | circumstances | `LooseTile` |
| Win on the last tile of the wall or the last discard | 1 | circumstances | `LastTile` |
| Robbing a kong | 1 | circumstances | `RobbedKong` |
| Dragon pung or kong, per set | 1 | setDoubles | `DragonSet` |
| Own wind pung or kong; round wind pung or kong (a tile that is both: 2) | 1 each | setDoubles | `OwnWindSet`, `RoundWindSet` |
| Common hand: four chows, the pair is no dragon, own wind or round wind | 1 | shape | `CommonHand` (new) |
| All pungs | 3 | shape | `OnlyPungs` |
| Mixed one suit (one suit and honours) | 3 | suits | `OneSuitWithHonours` |
| Pure one suit | 7 | suits | `OneSuitNoHonours` |
| Little three dragons (net) | 3 | shape | `LittleThreeDragons` |
| Great three dragons (net) | 5 | shape | `BigThreeDragons` |
| Little four winds (own and round wind pungs add) | 6 | shape | `LittleFourWinds` |
| Great four winds | 13 | shape | `BigFourWinds` |
| Mixed orphans: every set a pung or kong of terminals or honours, the pair too, not all honours and not all terminals (net, with all pungs 7) | 4 | shape | `MixedOrphans` (new) |
| All honours (net, with all pungs 10) | 7 | shape | `HonoursOnly` |
| All terminals (net, with all pungs 10) | 7 | shape | `TerminalsOnly` |
| Four concealed pungs: every set a pung or kong made by the hand (a pung finished by a discard is open) | 13 | shape | `FourConcealedPungs` (new) |
| Four kongs | 13 | shape | `FourKongs` |
| Nine gates: one suit, no honours, no claimed meld, 1112345678999 and any tile | 13 | shape | `NineGates` (new) |
| Thirteen orphans | 13 (384 points) | limits | `ThirteenOrphans` |
| Seven pairs of honours | 13 (384 points) | limits | `SevenPairsHonours` |
| Seven pairs of one suit (7 pure + 4) | 11 (192 points) | limits | `SevenPairsOneSuit` |
| Own flower or season (the seat's number), per tile | 1 | bonusDoubles | `OwnBonus` |
| A full set of four flowers, or of four seasons, per set | 2 | circumstances | `FlowerSet` (new) |
| No flower or season at all | 1 | circumstances | `NoBonus` (new) |

The three limit rows have the table's last values written as literals (384, 192) in the file, because a limit row has a score and no fan; a test holds them equal to the table's values for 13 and 11 fan. Seven pairs are in because this game's seven pairs is of one suit or of honours only; the common lists may have no seven pairs at all (set `limitHands.sevenPairsHonours` and `sevenPairsOneSuit` to false and such a hand scores no fan and cannot win).

## What the preset leaves out

- The points of every line of the classic (`Pung`, `Kong`, `Pair`, `Bonus`, `RoundBonus`, `NoPoints`, `TerminalsOrHonoursEverywhere`, `SeveralKongs`, `ObviouslyLast`, `OnlyWinningTile`, `CallingFirstHand`), and the classic's other limit hands by their switches.
- Heavenly, earthly and human hands: they need a fact "nothing was played yet" that the score table does not have.
- All eight flowers, and the double of the dealer.
- Words: until the next stage of the entry the end screen prints "x 2^n" for a fan of this preset and the rules pages describe the classic's structure.

## What the tests hold

`HongKongScoreTest` scores every pattern and the payments by hand, with the numbers written out and never read from the file. `HongKongPlayTest` plays positions of 2 and of 3 fan (a self-draw, a claim on a discard, a robbed kong): the first is not listed and not accepted, the second is, with no declaration, and both read back from a saved state. `HongKongComputerTest` plays whole short matches of four computers: none of their actions is refused and every won hand reaches 3 fan. How often they win is the arena's measure, not a test's.

## How to change a number

Edit `config/rules/MahjongRulesHongKong.xml` only: the table is `totals raw`, a fan is the `doubles` of a row, the minimum is `play minimumScore` (the points of the fan that must be reached), the payments are `payment`. Changing a value or the table of a shipped preset changes its identity (name and hash): logs and saves of it written before no longer read, so a variant is a preset of another name.
