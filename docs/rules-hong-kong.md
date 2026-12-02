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

**The rules pages** 8 to 12 are written for the table, not for the classic's points and doubles: the table of fan to points from the minimum to the last entry, the rows of the sets, the suits, the bonus tiles and the win, the patterns of the hands by fan (two pages; a limit hand is listed by the fan its score is worth), and the payments as multiples of the table's points. Every number on them is computed from the table and its formulas (`FanRowsOf`, `MinimumFanOf`, `CapFanOf`, `PaymentMultiplesOf` of `RuleQuestions.h`), so a change of the file changes the pages; the page of the end of a hand asks the minimum in fan. A shot set that plays the classic does not show them: `reset` with `"rules": "hong-kong"` of the control API does.

**The control state and the room's view** write a line's `doubles` as they always do: under this preset it is the line's fan, `points` is 0 and `score` is the points of the table's value. The state names no unit; a client takes it from the preset's name (`rules`).

## What the preset leaves out

- The points of every line of the classic (`Pung`, `Kong`, `Pair`, `Bonus`, `RoundBonus`, `NoPoints`, `TerminalsOrHonoursEverywhere`, `SeveralKongs`, `ObviouslyLast`, `OnlyWinningTile`, `CallingFirstHand`), and the classic's other limit hands by their switches.
- Heavenly, earthly and human hands, the double kong and all eight flowers (above).
- The computer player, the hints, the coach and the analyzer do not know fan yet: they judge by the points of the table and say so in the classic's words (the next stage of the entry).

## What the tests hold

`HongKongScoreTest` scores every pattern and the payments by hand, with the numbers written out and never read from the file (the page's totals, such as 10 for four concealed pungs and for nine gates by a discard, and 6 for the page's little four winds hand). `HongKongPlayTest` plays positions of 2 and of 3 fan (a self-draw, a claim on a discard, a robbed kong): the first is not listed and not accepted, the second is, with no declaration, and both read back from a saved state. `HongKongComputerTest` plays whole short matches of four computers: none of their actions is refused and every won hand reaches 3 fan. How often they win is the arena's measure, not a test's.

## How to change a number

Edit `config/rules/MahjongRulesHongKong.xml` only: the table is `totals raw`, a fan is the `doubles` of a row, the minimum is `play minimumScore` (the points of the fan that must be reached), the payments are `payment`. Changing a value or the table of a shipped preset changes its identity (name and hash): logs and saves of it written before no longer read, so a variant is a preset of another name.
