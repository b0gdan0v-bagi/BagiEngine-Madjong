# Game/ — the rules as plain C++

Classic Chinese mahjong for four seats. No scene, renderer, XML or JSON: a test drives everything here. The numbers and switches of the play are data, `RuleSet`; none of the classic ones is written in C++ (a default `RuleSet` is the classic preset's, read by `../Rules/`). What a hand scores, what the seats then pay and when a seat may win or claim is data too, the score table a rule set carries ("Scoring").

## Files

| File | What |
|------|------|
| `Tile`, `TileSet`, `Seats` | tile ids, notation `1p 9s 5m Ew Rd F1 T4`; `Seat` 0..3 counter-clockwise |
| `MahjongRng.h` | seeded mt19937 with a hand-written Fisher-Yates. **Never `std::shuffle` or `std::*_distribution`**: one seed must give one game on every platform |
| `Wall`, `Deal`, `PlayerHand.h`, `FixedWall` | the wall, the deal, melds; `FixedWall`: a wall laid out tile by tile (a position to start from) |
| `HandShape`, `Shanten`, `ShantenTable` | pure functions on tile counts (`Shanten` knows four sets and a pair only). It looks its answer up in `ShantenTables`: built on the first use, in static storage, never written after, so any thread may read; a caller that rates one hand with one tile more or less asks a `ShantenHand`. The search it replaced lives in the tests as the reference the tables have to agree with |
| `RuleSet`, `MahjongSettings.h` | the settings of a game; `rulesName`: the preset `rules` come from (`../Rules/`), **empty for the classic**, read by `RulesNameOf`; whoever changes `rules` keeps the name true, or the match's log does not read back. `rules`: points, doubles, rounding, thresholds, East's factor, limit hands, the procedure of a hand. `RuleSet()` is a copy of `ClassicRules()`; `RuleSet(kEmptyRules)` and each of its structs made alone are 0 and off (a test that changes one switch starts from the classic's struct). `IsPlayable(RuleSet)` bounds every number. A new rule that is a number or a switch goes there; a scoring pattern is a row of the score table (a new name: a `ScoreKind` with its words); one that needs a new fact, winning shape or step is code |
| `HandModel`, `Payments`, `ScoreHand`, `Match` | one hand, the scores of its seats, a match (below) |
| `ScoreFacts`, `ScoreTable`, `ScoreReading`, `Score` | what a formula of the table reads; the table's type; the facts and readings of a `ScoreInput`; the scorer (below) |
| `RuleQuestions` | the one place that evaluates the conditions of a win and of claims ("HandModel") and asks the rows what they value ("Computer player") |
| `Computer*`, `DiscardDanger`, `OwnDraws*`, `ComputerWeights`, `ComputerPlans` | the computer player and its knobs (below); `ComputerWeights` (`docs/bot-weights.md`) and `ComputerPlans` (`docs/bot-search.md`) are in no level and the hints never use them |
| `BotFacts`, `BotRating` | discard orders of the computer player written as data, and what their formulas read ("Computer player", "Data orders") |
| `TableSession`, `MatchLog` | who acts next; the log of a match (below) |

## Wall conventions

The break, the loose reserve (refilled from the live tail) and the dead wall (never drawn) are this repository's assumptions (`Wall.h`).

## HandModel

A model never begun is a finished drawn hand: a result exists exactly when the phase is `Finished`.

- **Phases:** draws are automatic, so a seat only sees a phase it can act in. In `Claim`, `CurrentSeat()` is the discarder.
- **Actions** return `std::expected<void, HandError>`; **a refused action changes nothing.** Nothing is compulsory. `LegalActions(seat)` lists exactly what `Apply(seat, action)` accepts: the computer player and the control API act through it.
- **Conditions** are the score table's formulas, asked through `RuleQuestions.h` only: may a seat win from this source (`NotCalling` is the refusal when it may not), is a minimum asked and met, may a claimant chow or rob a kong. A robbing window opens exactly when some seat has such a claim; `Restore` refuses a chow meld or a robbing window only when no seat could have it. Under the classic they read the switches of `rules.play` (with `callingRequired` off a win needs no declaration, which stays open and keeps its double). `OwnDraws` counts and the sampled worlds list a win by the same questions; `AssumedLimit` and the bounds of `Match::Start` read the value `play.minimumScore`.
- **Claims:** a window opens only if some seat has a legal claim; each seat decides once, till no undecided seat can beat the best. Priority mahjong > pung/kong > chow; of two mahjong claims the larger `Offset` from the discarder wins.
- **Kongs:** an upgrade only with the tile drawn this turn, not a kept copy, not right after a claim; it can be robbed.
- **Minimum score:** where one is asked, a win is listed and accepted only if the breakdown it would settle at reaches it, both scored from `MakeWinInput`; otherwise nothing is scored during play (the classic asks one when `play.minimumScore` is above 0).
- `PendingTile()` is valid only while a window is open; `DrawnTile(seat)` only for the current seat that really drew.
- `LastClaimWindow()` and `Moves()` are public data, so the table may show them to anyone.
- **Capture / Restore** are for the search player and the tests; the rules never call them. `Restore` refuses a state no play could reach. **A new member of `HandModel` goes into `HandState`, `Capture`, `Restore` and the `Describe` of `HandModelRestoreTest` together.**
- The shape and claim checks (`IsWaiting`, `AcceptanceOf`, `NextActor`, the questions of `RuleQuestions`) allocate nothing, `LegalActions` only its list; scoring for a minimum allocates.

## Scoring

`ScoreSeat(const ScoreInput&)` is pure, so a test builds a hand from notation. **No line, amount, limit hand, final formula or payment is C++:** all come from `ScoreTableOf(rules)`, written in the classic preset file (the format: `../Rules/CLAUDE.md`), whose formulas read the rules and the facts of the hand. C++ here is the skeleton: what the facts are, how a hand reads as sets and a pair, the order of the groups, the loop over sets and bonus tiles and the walk over the pairs of seats.

- **Facts** (`ScoreFacts.h`) come from the `ScoreInput` alone, so nothing a seat cannot see reaches a formula; a new one is a reflected field there, filled in `ScoreReading.cpp`. **A scope** (`ScoreScope`, one per kind of row) declares only its levels, so a formula that reads another is refused when compiled. A field renamed in the facts or in `RuleSet` breaks the data that reads it.
- **Readings:** the reading with the largest `raw` wins, the first on a tie, and all lines come from it. A seat that does not win scores its melds, concealed pungs and the pair the pair rows give the most points, no chows looked for.
- **A row** writes its line where `when` holds and it is worth something; `lines.points` is the sum of the lines written before it. Winner groups are asked for a winner only.
- **Limit hands** (winner only): the first limit row that holds gives one line and its number, and no reading is scored. **Row order is the priority**, not the order of `ScoreKind`. Each classic row asks its switch in `rules.limitHands`; the winning shapes stay, so seven pairs or thirteen orphans that are off score by their lines.
- **Totals** are the table's `raw`, `cap`, `score` in this order (classic: points x 2^doubles saturating, the limit, round up, the last two by `rules.rounding`); `TotalsOf` is the one evaluation.
- **Clamps** (`Score.h`): a formula's answer is not bounded by its file, so a line's points and doubles, `raw`, `cap` and `score` are held to what a score may be, the sums saturate, and the lines of a hand of the tile set stop at `kMaxHandScoreLines` (the bound of the room's view). Rules with no table score nothing.
- **Payments** (`Settle`) ask the table's `payment` for every ordered pair of seats and move the answer from payer to payee, so they are zero-sum whatever it says; a drawn hand pays nothing without asking. The formula reads scores held to `0..kMaxLimit` and an answer is held to `0..kMaxPayment`: the bound proof of `Match.cpp` rests on that, not on a formula. The computer player's payoffs (`OwnDrawsValue.h`) are `Settle` of a made-up table, so there is no second copy of the rule. `SettleHand(model)` scores all four seats, also in a drawn hand, for the score table.

### Scoring readings decided by the owner (2026-11-08)

Each is one place to change, a row of the classic table by its kind unless named otherwise: no points = nothing but the 20 (`NoPoints`); obviously last = three other copies open (`CountVisibleCopies`, `rules.obviousCopies`); calling in the first hand = with the first discard (`CallingFirstHand`); terminals everywhere counts the pair and chows with 1/9 (`TerminalsOrHonoursEverywhere`); a winning discard opens its set, a self-draw does not (`ScoreReading.cpp`); a flower both own and round doubles twice (`OwnBonus`, `RoundBonus`); order is points x 2^doubles, then the limit, then round up (the totals); only winning tile = the 13 wait on that one kind (the fact `hand.onlyWinningTile`); limit hands: one suit means no honours, all green is pungs and a pair, big dragons' fourth set is a pung or kong of the pair's suit, four kongs open or concealed (the limit rows); a non-winner scores standing sets and best pair; every hand counts toward the 16/8 (`kEastRepeatCountsAsHand`); starting score and limit are settings. The flowers are off by default: the preset `classic-flowers` and the control's `flowers` option turn them on (`../Rules/CLAUDE.md`, "The tile set"), `Setup` offers neither.

## Match

One seed is one match (the draw for East, then one `MakeWall` per hand). **`Match::Start` is the one place of the bounds** of `MahjongSettings.h` and `RuleSet.h` (`IsPlayable`; `minimumScore` at most the `LimitCap`): every save, log and `set_state` starts through it, so no sum of points leaves an `int` (`static_assert` in `Match.cpp`). `ApplySettlement` is for tests. After the match, `East()` / `Winds()` describe the hand that would come next. A start from a `FixedStart` has no draw for East; the seed seeds the next hands.

## Computer player

A computer never gets the `HandModel`: it gets `MakeTableView(model, seat)` (with the `rules`: **read from the view, never taken as the classic**), so **no peeking is true by construction**; the hints and the control API reuse the view. `TableView` has a defaulted `==` the no-peeking tests compare by, so a new field is covered at once. It chooses only from `view.legal`; its own `MahjongRng` only breaks ties.

- **Turn** (`TurnStep`), first rule that applies: (1) `DeclareWin`; (2) declare the calling hand with the discard that leaves the most unseen winning copies (skipped where declaring does not pay: `DeclarationPays`); (3) a kong when the hand without it is no worse; (4) a hand that is declared, or may win without it (`MayWinUndeclared`), keeps the wait with the most unseen copies; (5) `BestDiscard`: lowest `Shanten`, then highest acceptance, then lowest `KeepValue`, then the rng (with `readDanger` the lowest danger before `KeepValue` in 2, 4 and 5). Seven pairs, orphans and limit hands are never aimed at.
- **What the rules value** is asked of the table (`RuleQuestions.h`), never read from the values: the value tiles, and whether a declaration pays or a wait is kept. **No question inside a loop over discards or claims:** a rating takes the `ValueTiles` made once for its decision or call, and a rating function without that argument asks for itself.
- **Claims** (`ClaimStep`): (1) mahjong whenever listed; (2) a waiting hand passes all but a kong that keeps the wait and pays more; (3) a claim that lowers the shanten, or keeps it for a value pung/kong (a pung with a double under the rules), best by shanten, acceptance, rank, rng; (4) else `Pass`. No defence.
- The choosers `DecideTurn` / `DecideClaim` return the action with the rule that decided (`TurnStep`, `ClaimStep`), and the pieces of the rating are public. **`ComputerExplain` (the hints' advice) builds on those only: a new chooser rule goes into `TurnStep` / `ClaimStep` and there**, and `RateDiscards` and the advice follow the chooser's one order (`IsBetter`).
- **Levels** (`ComputerLevel.h`): 1..10, Easy 1, Normal 5 (default). 2..4 are skip-knob profiles between them; **6..10 are Normal placeholders**, because no player has been shown stronger than Normal (`docs/bot-search.md`, "Levels"). The players have no time limit in Debug: speed is checked in Release by tests, and no test holds a bound today (`docs/bot-search.md`, "Speed"). The search, own-draws, `weighted`, `readDanger` and plan knobs are off in every level. **A knob that is off draws nothing from the rng**; Normal is pinned by golden scores in `ComputerLevelTest`. `SeatLevels` keeps all four entries, also of person seats, so a seat that turns computer again keeps its level. A player change is judged by the arena's paired row (`../Arena/CLAUDE.md`).
- **Data orders** (`LevelProfile::rating`, `BotRating.h`; **in no level, and the advice is never given one**): two lists of compiled `Value<int32_t>` keys, higher is better, compared in turn: `discard` ranks step 5 over every kind held, `wait` steps 2 and 4 over the waiting discards; an order with no key is the C++ one. A key reads the levels `table`, `rules`, `candidate`, `accept`, `wait` (`BotFacts.h`), filled from the `TableView` alone, so a formula cannot peek; `candidate.danger` stays 0 without `readDanger`. `accept` and `wait` cost far more than the rest, so they are computed only for the candidates that a key reading them gets to. Candidates equal in every key reach the rng in the C++ order (tile ids in step 5, `view.legal` in 2 and 4), so **Normal's orders written as data are Normal, rng stream included**. A knob that replaces a step takes precedence; claims, kongs and the search's candidates stay C++. `Game/` compiles no text and reads no file: whoever sets a rating compiles it against `GetBotFactsDecl()` and keeps it alive.
- **Whole-hand plans** (`ComputerPlans.h`; knobs `handPlan`, `planFromDiscard`): one suit with honours, pungs, concealed. An active plan replaces step 5 and claim steps 3 and 4 and narrows the kongs of turn step 3 and claim step 2; no search runs, and the own-draws, weighted and skip knobs are not read in the replaced steps. Winning, declaring and the kept wait stay, so a plan never throws a ready hand away. Whether it is active is read from the view at each decision (too early, or the own melds rule it out: the play is the one without it, rng stream included); the player keeps no memory. The steps reported stay `TurnStep` / `ClaimStep`, and the advice is never given a plan profile.
- **Search** (`ComputerSearch.h`, `docs/bot-search.md`): when on, Normal's choice is the baseline and a candidate replaces it only beyond `searchMargin`, every candidate played in the same worlds with the same seed. A world is a hand of the view's `rules` at `AssumedLimit` (the view holds no limit); where a minimum is asked it lists what the view lists. A decision is a resumable `SearchRun`: begun = the one draw from the player's rng, after which it holds copies only and touches no rng or model. The worlds are independent: **`Game/` starts no thread and the answer is the stepped run's whatever the order.**
- **Own-draws value** (`OwnDraws.h`, `docs/own-draws-ev.md`): a pure function of a `TableView`, **fixed point only**, no rng, no static state, so one view gives one answer on every platform. A win the rules do not allow counts as none; the typical scores stay as measured under the classic.
- **Discard danger** (`DiscardDanger.h`) reads public data only. **A suit kind with all four copies seen is not safe by itself**, only an honour is.
- `ComputerTable`: four players seeded by `SeatSeed(tableSeed, i)`; a refusal of a computer's action is a defect, returned as the error. It knows no seat setup; that is `TableSession`.

## Display copies

A client of an online room draws a table it does not play: `HandModel::ForDisplay(HandState)`, `Match::ShowRemote`, `TableSession::ShowRemote` hold it in the types the scene reads. **Only a front end builds one, the rules never do.** `ForDisplay` checks nothing: hidden hands and wall are **invalid tiles**, so a reader asks `Tile::IsValid` before it reads a hidden place; the actions are refused. A remote `Match` refuses `EndHand` / `ApplySettlement`; a remote `TableSession` plays, logs and reports nothing and takes the actor from its caller; an accepted `StartMatch` / `ResumeMatch` leaves the mode.

## Table session

The one object every front end drives (control API, table component, HUD), so "who acts next" exists once. `Version()` grows on every visible change, never on a refused call. A match started through the non-const `GetMatch()` has no computers. The move observer is told of an accepted `PerformPerson` only, never of computers, `Reveal`, `NextHand`, `ResumeMatch`. **The two halves:** `BeginComputerStep()` draws the player's rng on the caller's thread and gives a job of copies only; `FinishComputerStep(job)` changes nothing when `Version()` or `StartCount()` is no longer the job's.

**Hot seat:** one person is always the `Viewer()`; none: `kNoSeat` (spectator); two or more: the person who acted last. `HandoffPending()` while the person to act is not the viewer; `Reveal()` fixes it.

**Resume:** `ResumeMatch` checks the log on a scratch `Match` first (nothing changes on a `ReplayError`), then replays it. The computers' random state is not restored.

## Match log

**The hook is `TableSession::SetLogSink`**, so every front end is logged. Refused calls, `Reveal` and bad starts are not logged. `ReplayMatchLog` reports the first event that disagrees; a log may lack its `Hand` and `End` events. Its `echo` gets every applied event, also those before a later one is found wrong: check on a scratch match first to leave no trace. The JSON form and the file are `../CLAUDE.md` ("Match log").
