# The rating of online players

The rating of an account is an Elo over the pairs of the four seats of a match.

**A rating by points is proposed to replace it and is not live:** one scale for computers and people, read from the points of a match and not only from the order. Everything on this page is what a room does today; the proposed formula, what it measured on matches of computers and the questions that wait for the owner are in `docs/rating-by-points.md`.

## The formula

`src/Mahjong/Online/Rating.h`; the numbers are the named constants there.

A match is read as the pairs of its seats. A seat is **counted** (it is in pairs) or not, and its rating **moves** (an account) or stays (a computer). For a counted seat `i` that moves, over every other counted seat `j`:

- `S` is 1 when `i` stands above `j`, 0 when below, 0.5 when level. Seats stand by their final points; a seat that deserted stands below every seat that did not, and two deserters are level.
- `E = 1 / (1 + 10^((Rj - Ri) / 400))`.
- `change = round(K * sum(S - E) / 3)`, a half away from zero, and the rating is held between the bounds.

- **All changes of a match come from the ratings before it.**
- **The divisor is the three pairs of a seat, whatever the number that count:** a match with fewer rated opponents says less and moves less. A seat with no counted opponent has no change, and the match is not one of its rated matches.
- **`K` is larger over an account's first rated matches**, so a new account gets near its place soon and an old one is not thrown about by one match. One `K` and one rating serve every rule preset and both match lengths: a lobby shows one number.
- **At equal ratings one place is worth the same** whichever pair of places it is. Four accounts with one `K` give each other exactly what they take, before the rounding.
- **Points beyond the order are not read:** a match won by far is a match won.

## What counts

`src/Mahjong/Online/RatingRule.h` is the rule the room server registers with Mahjong. The engine hands it every settled match (a room whose match is over, or a started room that is closed before that) with who held each seat from the start and where that person was at the end; the room game adds the rule preset, the length, the computers' level, whether the result is **decided**, the scores and, per seat, whether a computer played for it.

**Decided** means the final points are fixed: the match is over, or its last hand is over and only the ready check over its score table is missing.

| Seat at settlement | In the pairs | Stands | Its record |
|--------------------|--------------|--------|------------|
| a computer from the start | yes, at the rating of "Computers" | by its points | none |
| a guest | no | - | none |
| an account at the table, decided | yes | by its points | moves |
| an account away or gone, decided, and no computer made a move for it in the last hand | yes | by its points | moves |
| any other account away or gone | yes | **deserted:** below every seat that stayed, computers included | moves |
| an account whose record cannot be read | no | - | left byte for byte |

- **Leaving or closing the tab saves nothing,** in a finished match and in a room closed unfinished alike. The one forgiven case could not have changed the result: who goes from the last score table with its last hand played by itself.
- **A computer's move** is a move of the hand that the room asked of the computer, for a player who is away or for one whose turn time ran out; its `next_hand` is no move of the hand. Only the last hand is read: a player who was away earlier and came back before the end is rated by place, whatever the computer did meanwhile.
- **A guest in no pair** rather than at some assumed rating, which throwaway browser windows could be fed with.
- An account at the table of a match that is not decided is not counted; the engine settles no such match.
- **Nothing at all is stored** for a match with one account on two seats (the engine refuses the second one), with a result that does not read, or under rules or a length with no computer ratings.
- A server that stops or restarts settles nothing.

## The record

`src/Mahjong/Online/RatingRecord.h` is the one reader and writer, for the server and the client. Per account:

```json
{"format":1,"last":{"change":8,"scores":[2300,2100,1900,1700]},"matches":4,"rating":1532}
```

`rating` is also the record's public `number`, which a room shows to its members; `matches` counts the rated matches; `last` is what the last of them did and its final points by seat, which name nobody and let a client tell that the change belongs to the match on its screen, also after a return. No history. An account with no rated match has no record, and a seat with no counted opponent leaves its record as it came. The text lives in a database: other keys or another meaning are a new `format` whose reader still reads this one.

## Farming

**The difference of ratings is the whole rule.** Winning all three pairs against opponents of one rating is worth `K * (1 - E)`, which rounds to 0 some 670 points above them at the settled `K`. Beating a weak computer over and over converges to the rating at which the player's true share of pairs against that level is expected; there is no further cap, per level or per day.

## Computers

A computer seat of a room is an opponent with a fixed rating: that of its level under the room's rule preset and match length (`src/Mahjong/Online/ComputerRatings.h`). It is measured, not chosen, and a table of it costs nothing at run time. One scale for all presets was not taken: the same level can beat Normal by another margin under other rules and over more hands ("How far the presets lie from their mean" shows by how much).

**Level 5, Normal, is the anchor** and has the starting rating of an account by definition.

### Method

- For every preset of a room (`kRulesByCode`), both lengths and every level 1..4 and 6..8, over seeds: the level sits once on each of the four seats against three computers of level 5, and a whole match is played with the settings a room starts (`ComputerTable`, `PlayMatch`), the table seeded as the match.
- The **pair share** of that seat is the part of its three pairs it won by final points, equal points counting half. The mean over the four seats is one sample of the seed.
- **The rating** is the one at which a player is expected to take that share against opponents of the anchor's rating (`RatingOfPairShare`). The 95 percent interval is taken over the per-seed samples and its two ends are mapped through the same function.
- A cell plays at least 1000 seeds, and more while a side of its interval is wider than 20 rating points. The seeds start at the same number for every cell, so cells are paired.

What the number is not: it is measured against three level-5 computers only, over whole matches, by the order of the final points. A level that wins more points without winning more pairs gains nothing here, and a person who plays one of these tables plays another mix of opponents. A room seeds its computers anew at every state, which changes which of equal choices they take and not their odds.

### The command

Two disabled cases of `tests/ArenaMatchRatingsTest.cpp`, run in a Release build; the same seeds give the same numbers on any number of threads:

```bash
cmake --preset macos-release                    # windows-clang-release on Windows
cmake --build --preset macos-release --target MahjongToolsTests
T='build/macos-release/bin/MahjongToolsTests --gtest_also_run_disabled_tests'
# the whole table, every core
$T --gtest_filter=ArenaMatchRatingsTest.DISABLED_TheRatingOfEveryLevelAgainstNormalUnderEveryPresetAndLength
# level 8 under the classic rules alone, both lengths, 12 threads
$T --gtest_filter=ArenaMatchRatingsTest.DISABLED_TheRatingOfLevelEightAgainstNormalUnderTheClassicRules
```

The filter `'ArenaMatchRatingsTest.DISABLED_*'` runs both. The whole table prints the rows of the two tables below and the rows of `ComputerRatings.cpp`; level 8 alone prints its two rows of the first.

**A change of how any level plays (a profile, a weight, the chooser or the code under them), of a rule preset, or a new preset or level means measuring again** and replacing the rows and the tables. Neither a new preset nor a new level compiles without its row.

### The numbers

Measured on 2026-12-03 as the whole table: seeds from 7000000, **1000 seeds a cell** (4000 matches), no cell needed more; 336000 matches in all, about 25 minutes on a loaded 14-core machine.

**The two rows of level 8 under the classic rules are of 2026-12-05,** when level 8 there became the shipped network (`docs/bot-net.md`, "Level 8 in the game"): the command of level 8 alone, the same seeds, 8000 matches, 13 s on an i7-13700K under Windows. That run also played the ten other cells of level 8, through a temporary loop over the presets, and got their rows of 2026-12-03.

| rules | hands | level | seeds | pair share | +- | rating | 95% interval |
|-------|-------|-------|-------|------------|----|--------|--------------|
| classic | 8 | 1 | 1000 | 0.1500 | 0.0077 | 1199 | 1188 .. 1209 |
| classic | 8 | 2 | 1000 | 0.2655 | 0.0096 | 1323 | 1315 .. 1332 |
| classic | 8 | 3 | 1000 | 0.3707 | 0.0107 | 1408 | 1400 .. 1416 |
| classic | 8 | 4 | 1000 | 0.4389 | 0.0110 | 1457 | 1450 .. 1465 |
| classic | 8 | 6 | 1000 | 0.5153 | 0.0109 | 1511 | 1503 .. 1518 |
| classic | 8 | 7 | 1000 | 0.5209 | 0.0115 | 1515 | 1507 .. 1523 |
| classic | 8 | 8 | 1000 | 0.5350 | 0.0114 | 1524 | 1516 .. 1532 |
| classic | 16 | 1 | 1000 | 0.0874 | 0.0063 | 1092 | 1078 .. 1106 |
| classic | 16 | 2 | 1000 | 0.2069 | 0.0090 | 1267 | 1257 .. 1276 |
| classic | 16 | 3 | 1000 | 0.3192 | 0.0107 | 1368 | 1360 .. 1377 |
| classic | 16 | 4 | 1000 | 0.4214 | 0.0109 | 1445 | 1437 .. 1453 |
| classic | 16 | 6 | 1000 | 0.5245 | 0.0114 | 1517 | 1509 .. 1525 |
| classic | 16 | 7 | 1000 | 0.5382 | 0.0122 | 1527 | 1518 .. 1535 |
| classic | 16 | 8 | 1000 | 0.5656 | 0.0121 | 1546 | 1537 .. 1554 |
| classic-flowers | 8 | 1 | 1000 | 0.2228 | 0.0092 | 1283 | 1274 .. 1292 |
| classic-flowers | 8 | 2 | 1000 | 0.3257 | 0.0107 | 1374 | 1365 .. 1382 |
| classic-flowers | 8 | 3 | 1000 | 0.3977 | 0.0105 | 1428 | 1420 .. 1435 |
| classic-flowers | 8 | 4 | 1000 | 0.4597 | 0.0106 | 1472 | 1464 .. 1479 |
| classic-flowers | 8 | 6 | 1000 | 0.5343 | 0.0108 | 1524 | 1516 .. 1531 |
| classic-flowers | 8 | 7 | 1000 | 0.5340 | 0.0112 | 1524 | 1516 .. 1531 |
| classic-flowers | 8 | 8 | 1000 | 0.5367 | 0.0107 | 1526 | 1518 .. 1533 |
| classic-flowers | 16 | 1 | 1000 | 0.1613 | 0.0081 | 1214 | 1203 .. 1224 |
| classic-flowers | 16 | 2 | 1000 | 0.2708 | 0.0103 | 1328 | 1319 .. 1337 |
| classic-flowers | 16 | 3 | 1000 | 0.3691 | 0.0109 | 1407 | 1399 .. 1415 |
| classic-flowers | 16 | 4 | 1000 | 0.4455 | 0.0108 | 1462 | 1454 .. 1470 |
| classic-flowers | 16 | 6 | 1000 | 0.5448 | 0.0114 | 1531 | 1523 .. 1539 |
| classic-flowers | 16 | 7 | 1000 | 0.5562 | 0.0116 | 1539 | 1531 .. 1547 |
| classic-flowers | 16 | 8 | 1000 | 0.5595 | 0.0116 | 1542 | 1533 .. 1550 |
| hong-kong | 8 | 1 | 1000 | 0.4493 | 0.0109 | 1465 | 1457 .. 1472 |
| hong-kong | 8 | 2 | 1000 | 0.4518 | 0.0113 | 1466 | 1458 .. 1474 |
| hong-kong | 8 | 3 | 1000 | 0.4741 | 0.0109 | 1482 | 1474 .. 1490 |
| hong-kong | 8 | 4 | 1000 | 0.4855 | 0.0105 | 1490 | 1483 .. 1497 |
| hong-kong | 8 | 6 | 1000 | 0.7161 | 0.0108 | 1661 | 1652 .. 1670 |
| hong-kong | 8 | 7 | 1000 | 0.7286 | 0.0108 | 1672 | 1662 .. 1681 |
| hong-kong | 8 | 8 | 1000 | 0.7286 | 0.0108 | 1672 | 1662 .. 1681 |
| hong-kong | 16 | 1 | 1000 | 0.4305 | 0.0110 | 1451 | 1444 .. 1459 |
| hong-kong | 16 | 2 | 1000 | 0.4360 | 0.0111 | 1455 | 1447 .. 1463 |
| hong-kong | 16 | 3 | 1000 | 0.4643 | 0.0111 | 1475 | 1467 .. 1483 |
| hong-kong | 16 | 4 | 1000 | 0.4831 | 0.0112 | 1488 | 1480 .. 1496 |
| hong-kong | 16 | 6 | 1000 | 0.8075 | 0.0098 | 1749 | 1738 .. 1760 |
| hong-kong | 16 | 7 | 1000 | 0.8171 | 0.0092 | 1760 | 1749 .. 1771 |
| hong-kong | 16 | 8 | 1000 | 0.8171 | 0.0092 | 1760 | 1749 .. 1771 |
| no-one-suit | 8 | 1 | 1000 | 0.1486 | 0.0076 | 1197 | 1186 .. 1207 |
| no-one-suit | 8 | 2 | 1000 | 0.2646 | 0.0096 | 1322 | 1314 .. 1331 |
| no-one-suit | 8 | 3 | 1000 | 0.3702 | 0.0106 | 1408 | 1400 .. 1416 |
| no-one-suit | 8 | 4 | 1000 | 0.4378 | 0.0110 | 1457 | 1449 .. 1464 |
| no-one-suit | 8 | 6 | 1000 | 0.5000 | 0.0000 | 1500 | 1500 .. 1500 |
| no-one-suit | 8 | 7 | 1000 | 0.5145 | 0.0113 | 1510 | 1502 .. 1518 |
| no-one-suit | 8 | 8 | 1000 | 0.5145 | 0.0113 | 1510 | 1502 .. 1518 |
| no-one-suit | 16 | 1 | 1000 | 0.0851 | 0.0062 | 1087 | 1073 .. 1101 |
| no-one-suit | 16 | 2 | 1000 | 0.2048 | 0.0089 | 1264 | 1255 .. 1274 |
| no-one-suit | 16 | 3 | 1000 | 0.3182 | 0.0106 | 1368 | 1359 .. 1376 |
| no-one-suit | 16 | 4 | 1000 | 0.4218 | 0.0108 | 1445 | 1438 .. 1453 |
| no-one-suit | 16 | 6 | 1000 | 0.5000 | 0.0000 | 1500 | 1500 .. 1500 |
| no-one-suit | 16 | 7 | 1000 | 0.5332 | 0.0113 | 1523 | 1515 .. 1531 |
| no-one-suit | 16 | 8 | 1000 | 0.5332 | 0.0113 | 1523 | 1515 .. 1531 |
| no-east-factor | 8 | 1 | 1000 | 0.1431 | 0.0076 | 1189 | 1178 .. 1200 |
| no-east-factor | 8 | 2 | 1000 | 0.2644 | 0.0098 | 1322 | 1313 .. 1331 |
| no-east-factor | 8 | 3 | 1000 | 0.3660 | 0.0106 | 1405 | 1397 .. 1412 |
| no-east-factor | 8 | 4 | 1000 | 0.4377 | 0.0111 | 1456 | 1449 .. 1464 |
| no-east-factor | 8 | 6 | 1000 | 0.5093 | 0.0108 | 1506 | 1499 .. 1514 |
| no-east-factor | 8 | 7 | 1000 | 0.5188 | 0.0117 | 1513 | 1505 .. 1521 |
| no-east-factor | 8 | 8 | 1000 | 0.5300 | 0.0113 | 1521 | 1513 .. 1529 |
| no-east-factor | 16 | 1 | 1000 | 0.0798 | 0.0059 | 1075 | 1061 .. 1089 |
| no-east-factor | 16 | 2 | 1000 | 0.1985 | 0.0090 | 1258 | 1248 .. 1267 |
| no-east-factor | 16 | 3 | 1000 | 0.3153 | 0.0108 | 1365 | 1357 .. 1374 |
| no-east-factor | 16 | 4 | 1000 | 0.4181 | 0.0108 | 1443 | 1435 .. 1450 |
| no-east-factor | 16 | 6 | 1000 | 0.5267 | 0.0117 | 1519 | 1510 .. 1527 |
| no-east-factor | 16 | 7 | 1000 | 0.5361 | 0.0121 | 1525 | 1517 .. 1534 |
| no-east-factor | 16 | 8 | 1000 | 0.5577 | 0.0120 | 1540 | 1532 .. 1549 |
| no-calling | 8 | 1 | 1000 | 0.3373 | 0.0105 | 1383 | 1374 .. 1391 |
| no-calling | 8 | 2 | 1000 | 0.3785 | 0.0108 | 1414 | 1406 .. 1422 |
| no-calling | 8 | 3 | 1000 | 0.4219 | 0.0108 | 1445 | 1438 .. 1453 |
| no-calling | 8 | 4 | 1000 | 0.4533 | 0.0108 | 1467 | 1460 .. 1475 |
| no-calling | 8 | 6 | 1000 | 0.5152 | 0.0108 | 1511 | 1503 .. 1518 |
| no-calling | 8 | 7 | 1000 | 0.5191 | 0.0115 | 1513 | 1505 .. 1521 |
| no-calling | 8 | 8 | 1000 | 0.5338 | 0.0110 | 1524 | 1516 .. 1531 |
| no-calling | 16 | 1 | 1000 | 0.2855 | 0.0107 | 1341 | 1331 .. 1350 |
| no-calling | 16 | 2 | 1000 | 0.3301 | 0.0104 | 1377 | 1369 .. 1385 |
| no-calling | 16 | 3 | 1000 | 0.3896 | 0.0113 | 1422 | 1414 .. 1430 |
| no-calling | 16 | 4 | 1000 | 0.4435 | 0.0110 | 1461 | 1453 .. 1468 |
| no-calling | 16 | 6 | 1000 | 0.5236 | 0.0114 | 1516 | 1508 .. 1524 |
| no-calling | 16 | 7 | 1000 | 0.5335 | 0.0117 | 1523 | 1515 .. 1531 |
| no-calling | 16 | 8 | 1000 | 0.5616 | 0.0119 | 1543 | 1535 .. 1551 |

How to read them:

- **No measured level is below the one under it,** under any preset and length. The intervals of neighbours often overlap among 6, 7 and 8, and among 1..4 under `hong-kong`.
- **Classic level 8, the shipped network, rates barely above the level 8 that plays by knobs** (1520 and 1541 under the classic rules on 2026-12-03, the intervals overlap), though it takes significantly more points a hand from that player: it wins less often and bigger hands, and a rating reads places only.
- **A rating of exactly the anchor with no interval** is a level that plays as Normal under that preset: level 6 under `no-one-suit`, where the one-suit plan never pays.
- **7 and 8 are one number** where 8 plays as 7 (`hong-kong`, `no-one-suit`: `src/Mahjong/Game/CLAUDE.md`, "Computer player").
- **`hong-kong` stretches the scale elsewhere:** levels 1..4 are close to Normal and 6..8 far above it.

### How far the presets lie from their mean

For one scale for all presets, the mean column would be the number, and a preset would be wrong by up to the two columns beside it:

| hands | level | mean of the presets | lowest | highest |
|-------|-------|---------------------|--------|---------|
| 8 | 1 | 1286 | -97 (no-east-factor) | +179 (hong-kong) |
| 8 | 2 | 1370 | -48 (no-east-factor) | +96 (hong-kong) |
| 8 | 3 | 1429 | -25 (no-east-factor) | +53 (hong-kong) |
| 8 | 4 | 1467 | -10 (no-east-factor) | +23 (hong-kong) |
| 8 | 6 | 1535 | -35 (no-one-suit) | +125 (hong-kong) |
| 8 | 7 | 1541 | -31 (no-one-suit) | +131 (hong-kong) |
| 8 | 8 | 1546 | -36 (no-one-suit) | +126 (hong-kong) |
| 16 | 1 | 1210 | -135 (no-east-factor) | +241 (hong-kong) |
| 16 | 2 | 1325 | -67 (no-east-factor) | +131 (hong-kong) |
| 16 | 3 | 1401 | -36 (no-east-factor) | +74 (hong-kong) |
| 16 | 4 | 1457 | -15 (no-east-factor) | +31 (hong-kong) |
| 16 | 6 | 1555 | -55 (no-one-suit) | +194 (hong-kong) |
| 16 | 7 | 1566 | -43 (no-one-suit) | +194 (hong-kong) |
| 16 | 8 | 1576 | -53 (no-one-suit) | +184 (hong-kong) |

## Known limits

- A player who expects to lose can stall in a room with no turn limit. The operator can forbid such rooms: a server turn limit together with a lower longest limit for hosts (`engine/tools/rooms/README.md`, `BAGI_ROOMS_TURN_LIMIT_MS` and `BAGI_ROOMS_MAX_HOST_TURN_LIMIT_MS`).
- A losing room that somebody keeps open until the server is redeployed is rated for nobody.
- The loss of a player who leaves is counted when the match is settled, not at the leave: their rating moves only then.
- Several accounts of one person, or friends who agree, can feed each other.
- A room with hints allowed is rated like any other, and a player who was away and came back keeps what the room's computer played for the seat.
