# The preset `hong-kong`

Hong Kong Old Style over the classic procedure: a hand scores **fan**, a table turns the fan into points, and a hand needs **3 fan** to win. The preset is the file `config/rules/MahjongRulesHongKong.xml` and nothing else: no C++ holds a number of it. How a preset file reads and what a formula may ask: `src/Mahjong/Rules/CLAUDE.md`, `docs/rules-in-data.md`.

**Where the list comes from.** The one source is the English Wikipedia page "Hong Kong mahjong scoring rules" (read 2026-12-02; the owner decided on 2026-12-01 that the list is the architect's, and the coordinator ordered this page as its source on 2026-12-02). The page is itself marked as of disputed accuracy, and it was not checked against a live client. The user-written page "Hong Kong Old Style Scoring" of mahjong.wikidot.com was read as well and **not followed**: it gives other numbers (little four winds 10, great four winds and nine gates 15, heavenly hand 10, other payments) and says that many old-style rule sets differ. Where this preset differs from the Wikipedia page, "Where the preset differs from the page" below says where and why.

## What a fan is here

A fan is the `doubles` of a line of the score table (a line is worth no points in this preset), and the total of a hand is the sum of its lines. The doubles of each line are held to 0..31 by the code and the sum of the lines saturates; the table below holds everything from 13 fan on to the same value.

Patterns that always come with others are written **net**: the lines of the sets, of the suit and of the winning conditions stay, so the usual total is the page's number and every line on the end screen is one a player can check (little three dragons 3 + the two dragon pungs 2 = 5; all honours 7 + all pungs 3 = 10; four concealed pungs 6 + all pungs 3 + the concealed hand 1 = 10). The kind of the table has no way to say "instead of", and a limit row would drop the winning conditions and the flowers the page keeps.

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
| Concealed hand: no meld made by a claim (a kong of the hand is concealed, and so is a set a winning discard completes); 1 on every source, so a concealed self-draw is 2 with its own 1 | 1 | shape | `FullyConcealed` |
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
| Little four winds (net of the mixed one suit 3 its hand always has, so the page's hand totals 6; own wind, round wind and all pungs add) | 3 | shape | `LittleFourWinds` |
| Great four winds | 13 | shape | `BigFourWinds` |
| Mixed orphans: every set a pung or kong of terminals or honours, the pair too, not all honours and not all terminals (net of all pungs 3: the page's 4) | 1 | shape | `MixedOrphans` (new) |
| All honours (net, with all pungs 10) | 7 | shape | `HonoursOnly` |
| All terminals (net, with all pungs 10) | 7 | shape | `TerminalsOnly` |
| Four concealed pungs: every set a pung or kong made by the hand (a pung finished by a discard is open); net of all pungs 3 and the concealed hand 1, so 10 by a discard | 6 | shape | `FourConcealedPungs` (new) |
| Four kongs | 13 | shape | `FourKongs` |
| Nine gates: one suit, no honours, no claimed meld, 1112345678999 and any tile; net of the pure suit 7 and the concealed hand 1, so 10 by a discard (never 11: no tile also makes four chows and a pair) | 2 | shape | `NineGates` (new) |
| Thirteen orphans | 13 (384 points) | limits | `ThirteenOrphans` |
| Seven pairs of honours (the page's all honours) | 10 (128 points) | limits | `SevenPairsHonours` |
| Seven pairs of one suit (7 pure + 4) | 11 (192 points) | limits | `SevenPairsOneSuit` |
| Own flower or season (the seat's number), per tile | 1 | bonusDoubles | `OwnBonus` |
| A full set of four flowers, or of four seasons: 2 in all with the own flower the set always holds, so the row is 1 for one set and 2 for both (four flowers and four seasons: 4 with the two own ones) | 1 / 2 | circumstances | `FlowerSet` (new) |
| No flower or season at all | 1 | circumstances | `NoBonus` (new) |

The three limit rows have the table's values written as literals (384, 192, 128) in the file, because a limit row has a score and no fan; a test holds them equal to the table's values for 13, 11 and 10 fan. Seven pairs are in because this game's seven pairs is of one suit or of honours only; the common lists may have no seven pairs at all (set `limitHands.sevenPairsHonours` and `sevenPairsOneSuit` to false and such a hand scores no fan and cannot win).

## Where the preset differs from the page

- **The payments** are twice the page's: a discard is paid by the discarder alone with 2 V, a self-draw by each of the three with V, where the page has V and V/2. The ratio 1 : 1.5 of the winner's gain is the page's, and the amounts are whole at every fan (V/2 is not whole at 1 fan).
- **The common hand** keeps the commoner reading of the online lists: the pair is no dragon, no own wind and no round wind. The page asks four chows only. One condition of one row undoes it.
- **The limit hands take the lines of their sets and of the winning conditions as well**: the shape rows are net, not limit rows, so a hand of all honours with two dragon pungs scores more than 10, up to the 13 of the table. The page says a limit hand gets no wind, dragon or flower fan.
- **Seven pairs** are in as a limit row only for honours (the page's all honours, 10) and for one suit (11 = seven pairs 4 + all one suit 7); the page's seven pairs of 4 on its own, and with mixed orphans or a mixed suit, is not in: this game's seven pairs is of one suit or of honours only.
- **Left out** (the score table has no fact for them): the double kong (8), heavenly, earthly and human hands (13), all eight flowers.
- **The same as the page**: the table from 3 fan up, the minimum of 3 fan, the limit of 13 fan, every other number of the list, and a win on a kong's replacement worth 2 in all (its own 1 and the self-draw 1). The page marks several of its points as disputed; the ones a client may play otherwise are the payments, the common hand's pair and the seven pairs.

## What the player sees

**The end screen** counts fan: a line reads "Mixed one suit: 3 fan", the summary "Winning tile 5 Dots: 5 fan = 24 points" (a hand past the table's last entry: "17 fan, counted as 13 (the limit) = 384 points"; a limit hand: "limit hand, 10 fan = 128 points", the fan being the least whose points reach its score), and the "hand" column holds the winner's points only and `-` for the others, since the payment reads the winner's score alone. Russian writes the unit "фан" after the number and never declines it.

**The rules pages** 8 to 12 are written for the table, not for the classic's points and doubles: the table of fan to points from the minimum to the last entry, the rows of the sets, the suits, the bonus tiles and the win, the patterns of the hands by fan (two pages; a limit row is listed by the fan its score is worth, marked `*`, and scores that line alone), and the payments as multiples of the table's points. Every number on them is computed from the table and its formulas (`FanRowsOf`, `MinimumFanOf`, `CapFanOf`, `PaymentMultiplesOf` of `RuleQuestions.h`), so a change of the file changes the pages; the page of the end of a hand asks the minimum in fan, and no page of the rules says "doubles" under this preset (the classic's pages that kept their place, the bonus tiles and the end of a hand, have words of their own). A shot set that plays the classic does not show them: `reset` with `"rules": "hong-kong"` of the control API does.

**The hints and the coach** call a tile winning only when its win reaches the minimum: the marks and the wait panel of the table show no tile of a wait that can never win, the advice card counts the tiles that help the same way and says in one line, in both languages, that a win needs at least 3 fan (the number is the table's, never the preset's name), and the coach's numbers follow the advice player's profile. The "steps"/"ready" cell of a card still comes from the shape of the hand. **The analyzer** reads the position under the preset (the 2-fan win is no legal row) and its text report says in a line what the points are and what a win needs; its JSON has no new member. **The computer players** do not keep a wait that never wins ("The computer players under the preset").

**The control state and the room's view** write a line's `doubles` as they always do: under this preset it is the line's fan, `points` is 0 and `score` is the points of the table's value. The state names no unit; a client takes it from the preset's name (`rules`).

## What the preset leaves out

- The points of every line of the classic (`Pung`, `Kong`, `Pair`, `Bonus`, `RoundBonus`, `NoPoints`, `TerminalsOrHonoursEverywhere`, `SeveralKongs`, `ObviouslyLast`, `OnlyWinningTile`, `CallingFirstHand`), and the classic's other limit hands by their switches.
- Heavenly, earthly and human hands, the double kong and all eight flowers (above).
- A computer player that **aims at fan**: no level plans for dragon pungs or other patterns to reach 3 fan, and no weight was tuned for the table (the plan study per class under a preset is the entry `mahjong-arena-plan-study-rule-sets`). The computer players, the hints, the coach and the analyzer do know the minimum: a wait counts only the tiles whose win the rules accept, so no computer seat keeps a wait that can never win, and the marks, the card's counts and the analyzer's legal list are those of the table. What they do not know is how to reach it (the section "The computer players under the preset").

## What the tests hold

`HongKongScoreTest` scores every pattern and the payments by hand, with the numbers written out and never read from the file (the page's totals, such as 10 for four concealed pungs and for nine gates by a discard, and 6 for the page's little four winds hand). `HongKongPlayTest` plays positions of 2 and of 3 fan (a self-draw, a claim on a discard, a robbed kong): the first is not listed and not accepted, the second is, with no declaration, and both read back from a saved state. `HongKongComputerTest` plays whole short matches of four computers: none of their actions is refused and every won hand reaches 3 fan. `HongKongWaitTest` and `HongKongHintsTest` hold the wait that counts: a hand whose only wait is of 2 fan has none for the chooser, the claim window and the marks, one of 3 fan has, and the classic is not touched by the knob. `HongKongWordsTest` holds the pages in both languages (no word of the classic's doubles on any of them). How often they win is the arena's measure, not a test's.

## The computer players under the preset

**The level numbers of this section are the old ones** (before `mahjong-bot-levels-elo`, `docs/bot-levels.md`): the old level 6 is `kLevel6Profile` and the old 7 is `kLevel7Profile`; today's 6 is a skip profile of Normal and today's 7 is the old 6 with a 10 % skip. A number below is what the player was called when it was measured; level 8 and Normal are unchanged. `docs/bot-search.md` carries the same note.

Measured by the bot arena (`docs/bot-arena.md`) in the Release build (`macos-release`, 14 logical cores, 2026-12-02), judged **by points a hand**, never by wins (owner, 2026-12-01). The seeds were fixed before the runs; every command is `A <options>` with `A` = `build/macos-release/bin/BagiMahjongArena`, and every number below is copied from its report. `--table-stats` was not used: it reads the shape of a wait (`ArenaTable`'s exposure counts a dead wait as a wait), so its constants stay the classic's.

**The effect of the minimum-aware wait.** Until this change a hand at shanten 0 kept its wait for ever, even when every tile it waited on scored under 3 fan and the win was refused: it passed every claim and never won. The knob `waitsReachMinimum` (on in every level, inert where no minimum is asked) counts a wait only by the tiles whose win the rules accept. The first focus player is the baseline, the player of before; the other three seats are the ordinary Normal (the new one):

```bash
A --rules=hong-kong --focus=normal:waitsReachMinimum=0,normal --others=normal --first=4000 --seeds=20000 --jobs=0
A --rules=hong-kong --focus=normal:waitsReachMinimum=0,normal --others=normal --first=100000 --seeds=20000 --jobs=0
A --rules=classic --focus=normal:waitsReachMinimum=0,normal --others=normal --first=4000 --seeds=20000 --jobs=0 --json
```

| Under `hong-kong`, 80000 hands a player | Before (`waitsReachMinimum=0`) | After (the default) | Paired difference |
|-----------------------------------------|-------------------------------|---------------------|-------------------|
| Seeds 4000 .. 23999: points a hand | -0.36 +- 0.03 (against the other seats' 0.12) | 0 (the baseline of the other row) | **+0.36 +- 0.03**, significant |
| wins % | 14.63 +- 0.17 | 15.72 +- 0.17 | +1.10 +- 0.08 |
| drawn hands % | 37.88 | 37.10 | |
| mean winning score | 9.88 | 10.00 | |
| wins by a self-draw, % of the wins | 72.00 | 71.51 | |
| gave a win (a discard won on), % of its hands | 4.51 +- 0.14 | 4.48 +- 0.13 | -0.03 +- 0.04, not significant |
| Seeds 100000 .. 119999: points a hand, paired | | | **+0.36 +- 0.03**, significant (wins 14.61 against 15.67 %, drawn 38.12 against 37.34 %) |

The player of after is better by 0.36 points a hand with the same walls, twice over, so **the default stays on** (nothing is changed in the code). It wins about 7 percent more of its hands (14.63 to 15.72 %), ends fewer hands drawn, and gives no more wins away. The classic: the paired difference of the third command is exactly `0.0` with the half-width `0.0` in points a hand, in wins % and in the gave-win share (the JSON holds six decimals), and the two players' tables are the same numbers (24.95 % wins, 45.23 the mean win score, 0.20 % drawn): the classic asks no minimum, so the knob is inert there. The unit of the interval is the seed, as everywhere in the arena.

**The classic bots under the preset.** What levels 1, 6 and 7 do against Normal (level 5), once under each rules, the same 10000 seeds (4000 .. 13999, 40000 hands a player under each rules), the others Normal:

```bash
A --matrix=classic,hong-kong --focus=5,1,6,7 --others=normal --first=4000 --seeds=10000 --jobs=0
A --matrix=classic,hong-kong --focus=6,7 --others=normal --first=4000 --seeds=10000 --jobs=0
```

| Paired difference against level 5, points a hand | Level 1 | Level 6 | Level 7 |
|--------------------------------------------------|---------|---------|---------|
| classic | -49.55 +- 0.98 | +5.98 +- 1.45 | +7.93 +- 1.59 |
| hong-kong | -0.71 +- 0.15 | +5.31 +- 0.27 | +5.55 +- 0.28 |
| wins %, classic | -18.13 +- 0.24 | -4.52 +- 0.24 | -5.54 +- 0.32 |
| wins %, hong-kong | -2.54 +- 0.36 | +5.33 +- 0.33 | +6.09 +- 0.36 |

All twelve cells are significant. Normal wins 24.95 % of its hands under the classic and 15.62 +- 0.24 % under the preset. The points are those of each table (a win is about 45 under the classic and about 10 under the preset, Normal's mean win above), so a column is not read across the two rows as a ratio. The second command, with level 6 as the baseline, gives level 7 over level 6 by +1.95 +- 0.94 points a hand under the classic and +0.23 +- 0.06 under the preset (wins %: -1.02 +- 0.28 and +0.76 +- 0.15).

- **Level 1** still loses to Normal under the preset, by 0.71 points a hand and 2.5 points of wins, a small fraction of its loss under the classic; the table does not say why (the points of a hand are small under the preset and fewer hands are won), and this was not studied.
- **Level 6 and 7 keep their place above Normal and keep their order** (7 over 6 is significant under both rules), by points a hand, and under the preset they also win more hands than Normal (under the classic they win fewer and more per win). Their plan (one suit, pungs, a concealed hand) and the weights of level 7 are the classic's, not tuned for fan; the gain over Normal is about 0.5 of a mean win a hand under the preset against about 0.13 under the classic (5.31 over 10.0, 5.98 over 45.2: the mean win scores of Normal in the runs above).
- **No tuning was done in this entry**: the readings above are what the classic players do, recorded, not a goal. A player that aims at fan is a later piece of work.
- **The old levels 6 and 7 (`kLevel6Profile`, `kLevel7Profile`) ask the rules before they play the one-suit plan** (`planWorthMin`, added after the runs above): under this preset the one-suit line is what lifts the typical hand to the minimum, so the plan stays on and they play as measured with the gate off (`docs/rule-effects.md`, "Levels 6 and 7 read the rules: `hong-kong`").
- **Level 8 plays the old level 7 (`kLevel7Profile`) under this preset.** Level 8's one decision per hand whether to play the plan, which put it above the old level 7 under the classic (where level 8 now plays the trained network instead, `docs/bot-net.md`), put it below the old level 7 here by points a hand, so it asks the rules and does not decide where the one-suit line is what lifts the typical hand to the minimum (`planDecideUnlessLifted`; `docs/rule-effects.md`, "Level 8 below level 7 under `hong-kong`"). There is no step above that profile under this preset.

The knob was measured at Normal only; the other levels carry it on as well and no run of theirs with it off was made.

## How to change a number

Edit `config/rules/MahjongRulesHongKong.xml` only: the table is `totals raw`, a fan is the `doubles` of a row, the minimum is `play minimumScore` (the points of the fan that must be reached), the payments are `payment`. Changing a value or the table of a shipped preset changes its identity (name and hash): logs and saves of it written before no longer read, so a variant is a preset of another name.
