# The rating of online players

The rating of an account is read from the points of a match, not only from the order, on **one scale for computers and people**: a number says which computer level plays like you. The room's rule is `RateMatchByPoints` (`src/Mahjong/Online/PointRating.h`); this page is what it does and why. What it measured, with every table, is the record `docs/rating-by-points.md`; the levels it is anchored on are `docs/bot-levels.md`.

## How a person reads the number

**Level 8 is 2000, and one level is 100.** A computer of level N is worth 1300 + 100 (N - 1): level 1 is 1300, level 3 is 1500, level 5 is 1700. A new account starts at 1500, which is level 3 (the level a new game starts with). So "1700 plays like level 5" is what the number means: against three level-8 computers, an account rated 1700 is expected to stand about where a level-5 computer does. The screens say it ("Level 3 plays like a rating of 1500" under the level of a room being made; "1500 at the start; 2000 plays like level 8; one level is 100" in `Statistics`).

It is meant for the classic rules. The scale is the same number under every preset, but a preset that does not give the levels even steps reads unevenly (see "What is not promised").

## The formula

A match is read as the pairs of its seats. A seat is **counted** (it is in pairs) or not, and its rating **moves** (an account) or stays (a computer). For a counted seat `i` that moves, over every other counted seat `j`:

1. `seen = 100 * 3/4 * (points_i - points_j) / hands / U`. `hands` is the `handsPerMatch` of the match (8 or 16), not the hands dealt. `U` is the points a hand, against three equal opponents, that are worth one level, a constant of each preset ("The computers"). The 3/4: against three equal opponents, what a seat stands above one of them is 4/3 of what it stands above the mean of the table.
2. `correction = clamp(seen - (R_i - R_j), -cap, +cap)`: what the points say the rating is off by.
3. `step = k * (hands / 16) * sum(correction) / 3`. The divisor is three whatever the number of counted pairs: a match with fewer rated opponents says less and moves less. A seat with no counted opponent has no change, and the match is not one of its rated matches.
4. `change = round(step)`, a half away from zero; the rating is held between 100 and 9999. **All changes of a match come from the ratings before it.**

| Constant | Value | Why |
|----------|-------|-----|
| first `k` | 0.10, over the first 20 rated matches | an account gets near its place soon: a new account moves by 32..42 in one match (median), within one level of its place by match 17 at 16 hands |
| settled `k` | 0.02 | a settled match moves 6..8 (at most 18..25), the rating wanders 48..63 and not more |
| cap | 1500 | the cap is what lifts settled ratings (a cap of 1000 settled +34..+59 above the level's number, 1500 settles +13..+38); one wild match must not throw an account across the scale |
| a deserter's loss | 1000 | a constant of its own, so that the cap can be wider than the loss |
| `kFarComputerGap` | 300 | the limit on farming, below |
| first matches counted in | halves of a full match | a short match counts half in the step, and half towards the first 20 as well (40 short matches) |

**A short match** (8 hands) is read per 8 hands and weighted by `hands / 16`, so it moves an account half as far. A match of 8 hands settles an account further from its place and later than one of 16 (+29..+75 above, within 100 by match 39): that is the price of a short match.

**Four accounts with no computer** keep the mean of the table at what it was, and each settles near what its points say (88..98 percent of what the formula gives without the cap), whatever its strength.

## What counts

`src/Mahjong/Online/RatingRule.h` is the rule the room server registers with Mahjong. The engine hands it every settled match (a room whose match is over, or a started room that is closed before that) with who held each seat from the start and where that person was at the end; the room game adds the rule preset, the length, the computers' level, whether the result is **decided**, the scores and, per seat, whether a computer played for it.

**Decided** means the final points are fixed: the match is over, or its last hand is over and only the ready check over its score table is missing.

| Seat at settlement | In the pairs | Stands | Its record |
|--------------------|--------------|--------|------------|
| a computer from the start | yes, at the rating of its level ("The computers") | by its points | none |
| a guest | no | - | none |
| an account at the table, decided | yes | by its points | moves |
| an account away or gone, decided, and no computer made a move for it in the last hand | yes | by its points | moves |
| any other account away or gone | yes | **deserted** | moves |
| an account whose record cannot be read | no | - | left byte for byte |

- **A deserter** gets, against every other counted seat (another deserter too), the smaller of `-1000` and what it would have got had it stayed. In every ordinary case that is -1000, which for a full match is -100 as a new account and -20 later at three counted seats; the smaller of the two is there so that leaving is never better than finishing, whatever the cap. A seat that stayed is read by its real points against everybody, deserters included.
- **Leaving or closing the tab saves nothing,** in a finished match and in a room closed unfinished alike. The one forgiven case could not have changed the result: who goes from the last score table with its last hand played by itself.
- **A computer's move** is a move of the hand that the room asked of the computer, for a player who is away or for one whose turn time ran out; its `next_hand` is no move of the hand. Only the last hand is read: a player who was away earlier and came back before the end is rated by points, whatever the computer did meanwhile.
- **A guest is in no pair** rather than at some assumed rating, which throwaway browser windows could be fed with.
- An account at the table of a match that is not decided is not counted; the engine settles no such match.
- **Nothing at all is stored** for a match with one account on two seats (the engine refuses the second one), with a result that does not read, with a length other than 8 or 16 hands, or under rules or a level with no computer rating.
- A server that stops or restarts settles nothing.

## Farming

**The difference of ratings is the whole rule.** An account that picks its table gains over its number by the opponents it chooses: against computers far weaker than itself its points a hand are large and what the rating says is off by is large with them. Without a limit the most an account gained over its number was +238 rating at 16 hands (a level-8 account at three level-1 computers, +170 at 8 hands), more than a level.

**So a computer rated `kFarComputerGap` (300) or more below an account is in no pair of that account.** A seat left with no counted opponent has no change and no rated match. People are never limited, only computers; the deserter's and the stayer's weights are as above. With it the most any account gains over its number by its table is +81 at 16 hands and +75 at 8, under the 100 the owner asked for, and no settled bias at the unmixed tables moves by more than 7. What it costs: more tables are off by more than 20 percent of the difference of their numbers (14 of 54 at 16 hands instead of 9), and a level-8 account at three level-8 computers wanders more (sd 78 instead of 63): an account at 2000 that drifts 300 above its table stops moving there until it falls back. **500 is the next value that does not move the unmixed tables** (+79 / +81, 6 defect tables at 16 hands, sd 65); it is one constant, `kFarComputerGap`.

## The computers

A computer seat of a room is an opponent with a fixed rating: **1300 + 100 (N - 1) for its level N, under every preset and for both lengths** (`src/Mahjong/Online/ComputerRatings.h`). A short match needs no table of its own: the numbers of 8 and 16 hands differ by at most 20 rating for every level and preset. The table is not measured per preset because the levels are built to be even steps (`docs/bot-levels.md`: 8 points a hand each under the classic rules, judged on 100 000 seeds), and that is what the unit `U` carries:

| Preset | `U` | read from level 1 against three level-8 computers, 16 hands |
|--------|-----|------|
| classic | 7.90 (+-0.14) | |
| classic-flowers | 14.07 (+-0.29) | |
| hong-kong | 1.21 (+-0.02) | points are fan-scaled there |
| no-one-suit | 5.42 (+-0.10) | |
| no-east-factor | 4.77 (+-0.08) | |
| no-calling | 6.08 (+-0.13) | |
| riichi | none | unrated: rooms play it, the screens say so, no match of it is rated |

`U = |x(1)| / 7`, `x(1)` being the mean margin a hand of the new level 1 against three level-8 computers under that preset: level 1 is 1300 and level 8 is 2000, so seven levels are 700 rating. The classic's is 1.2 percent under the 8.0 of the first measurement. **A change of how any level plays, of a rule preset, or a new preset or level means measuring `U` again** (`RatingUnitOf` does not compile without a row per preset; an unrated preset has a row with no unit):

```bash
cmake --preset macos-release                    # windows-clang-release on Windows
cmake --build --preset macos-release --target MahjongToolsTests
build/macos-release/bin/MahjongToolsTests --gtest_also_run_disabled_tests --gtest_filter=ArenaPointRatingTest.DISABLED_TheUnitOfEveryPreset
```

(9 minutes on 12 threads below normal priority; the rest of `ArenaPointRatingTest.DISABLED_*` is the whole measurement of `docs/rating-by-points.md`, 1 h 22 min on 24 threads.) The arena prints the same scale for a player of level 1..8 against three level-8 computers under the classic rules: the table "rating" of the report (`docs/bot-arena.md`).

## The record

`src/Mahjong/Online/RatingRecord.h` is the one reader and writer, for the server and the client. Per account:

```json
{"format":2,"last":{"change":8,"scores":[2300,2100,1900,1700]},"matchHalves":8,"matches":4,"rating":1532}
```

`rating` is also the record's public `number`, which a room shows to its members; `matches` counts the rated matches; `matchHalves` the same in halves of a full match (a short match is one, a full one two), which the fast start of the formula needs and `matches` cannot tell; `last` is what the last of them did and its final points by seat, which name nobody and let a client tell that the change belongs to the match on its screen, also after a return. No history. An account with no rated match has no record, and a seat with no counted opponent leaves its record as it came. The text lives in a database: other keys or another meaning are a new `format` whose reader still reads this one.

**A `format` 1 record is retired.** It is the account of the Elo by places, whose numbers are on another scale. It reads as no record: the rule rates its account as one that never played (1500, no match) and writes `format` 2 over it at its first rated match, and it is the only unreadable record that is replaced (any other is left as it is, byte for byte). Until that match a retired record is **read as "no rated match yet"** by the client (`Statistics`) but its public `number` stays what the store has: a room's lobby shows the old Elo number beside the account's name until its first rated match (the engine's store keeps `number` apart from the text, which only a settled match rewrites). Clearing the store's records when the server is redeployed removes the interval.

## What is not promised

- **The scale is meant for the classic rules.** `hong-kong` has no even scale (its levels 1..6 stand within 1300..1424 by their points and 7 at 1966), so a computer's table value is off there and an account's number reads unevenly; `no-calling` is slower and noisier (settled sd 57..74, within a level from match 232 at the slowest) and `no-one-suit` and `no-calling` also show misses at mixed tables. This is written as it is (`mahjong-levels-hong-kong-scale`).
- **How near it settles:** at 16 hands within 25 of the number for levels 1, 2, 3, 7, 8 and within 38 for the rest; at 8 hands up to +75 above (within 25 only for level 8). The wander (sd 48..63) is about two thirds of a level.
- **What one match says** is 5..7 levels wide (16 hands) and 7..10 (8 hands): a single match is far from a verdict.
- Mixed tables (an account against computers of other levels) are off by more than 20 percent of the difference of the numbers at 14 of 54 tables at 16 hands, 21 of 53 at 8 hands.
- **People are not measured:** the numbers come from matches of computers played as an account of level N, never from real players.

## Known limits

- A player who expects to lose can stall in a room with no turn limit. The operator can forbid such rooms: a server turn limit together with a lower longest limit for hosts (`engine/tools/rooms/README.md`, `BAGI_ROOMS_TURN_LIMIT_MS` and `BAGI_ROOMS_MAX_HOST_TURN_LIMIT_MS`).
- A losing room that somebody keeps open until the server is redeployed is rated for nobody.
- The loss of a player who leaves is counted when the match is settled, not at the leave: their rating moves only then.
- Several accounts of one person, or friends who agree, can feed each other.
- A room with hints allowed is rated like any other, and a player who was away and came back keeps what the room's computer played for the seat.
- **The server and the page are redeployed together** (`docs/web.md`): the level number of a room option and the record `format` mean the new thing on both sides.
