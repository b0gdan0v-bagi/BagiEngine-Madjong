# The rules as data: the record

The record of the entry `mahjong-scoring-in-data`. **Every value, line, formula and condition of the shipped presets is read
from `config/rules/`**: the values and the score table of the classic preset file, of which the other presets change a few values.
The record is complete. This page says what of the rules was C++ and who read it, what became data and what stays the C++ skeleton
of a hand, the candidate formulas and their proof against that C++, what the engine's computed values give, the data format, the
interpreter's cost, what is recorded to prove each switch and what was done.
The research (the inventory, the proof of the formulas, the cost) describes the game commit `fb4bbc8` (engine `f358a4955`), before
any switch; paths are under `src/Mahjong/` unless they say otherwise.

The owner's decisions it starts from: a C++ skeleton of a hand (phases, the claim window, draws) with conditions of legality and
values as programs over a reflected context of the hand's facts, new procedure as C++ modules switched by a preset (2026-11-14);
the current rules of every shipped preset move to data and the C++ that encodes them is deleted, the equality with today's scores is
the proof, and the interpreter's speed is accepted, so no gate depends on generated code (2026-12-01).

## Inventory

Kept as the record of that commit: its "C++ place" and "Data today" columns speak of it. **Its scoring places are gone**
(`ScoreWinner.cpp`, `ScoreLimit.cpp` and the scoring functions of `Score.cpp` and `ScoreReading.cpp`): those rules are rows of the
classic table. **So are its payments, conditions and readers**: the payment and the conditions are formulas of the table, the
readers ask it (`Game/RuleQuestions.h`), and both end screens name the preset. **So are the values written in `Game/RuleSet.h`**
and the defaults in arguments. What stays C++: "What stays C++".

### The items

"Value" = already a field of `RuleSet` then, which `config/rules/` set over a value written in C++; "C++" = no data then.

| Item | C++ place | Data today | Readers |
|------|-----------|------------|---------|
| `Win`, `WinTileFromWall`, `OnlyWinningTile` points | `Game/ScoreWinner.cpp` (`AddWinnerPoints`, `WaitsOnlyForTheWinningTile`) | amounts: value (`points.*`); conditions: C++ | `ScoreSeat`, rules page |
| `Pung`, `Kong` points | `Game/Score.cpp` (`SetPoints`: base x honour x concealed x kong factor) | base and factors: value; the product: C++ | `ScoreSeat`; `Table/RulesText.cpp` multiplies the same factors a second time |
| `Pair` points | `Game/ScoreReading.cpp` (`PairPoints`: once per dragon, own wind, round wind) | amount: value; the count of reasons: C++ | `ScoreSeat`, the choice of a standing hand's pair, rules page |
| `Bonus` points | `Game/Score.cpp` (`AddBonusPoints`) | value | `ScoreSeat`, rules page |
| `DragonSet`, `OwnWindSet`, `RoundWindSet` | `Game/Score.cpp` (`AddSetDoubles`) | doubles: value; conditions: C++ | also `IsValueTile` (computer, hints, charts), `WindMarkOf` |
| `OneSuitWithHonours`, `OneSuitNoHonours` | `Game/Score.cpp` (`AddOneSuitDoubles`), `ScoreReading.cpp` (`SummariseSuits`) | doubles: value | `ScoreSeat`, rules page |
| `OwnBonus`, `RoundBonus` | `Game/Score.cpp` (`AddBonusDoubles`, `BonusNumber`) | doubles: value | `ScoreSeat`, rules page |
| `OnlyPungs`, `NoPoints`, `LittleFourWinds`, `LittleThreeDragons`, `TerminalsOrHonoursEverywhere`, `FullyConcealed`, `SeveralKongs` | `Game/ScoreWinner.cpp` (shape doubles, only on a reading of four sets and a pair) | doubles: value; conditions: C++ | `ScoreSeat`, rules page |
| `LooseTile`, `LastTile`, `RobbedKong`, `ObviouslyLast`, `CallingFirstHand` | `Game/ScoreWinner.cpp` (`AddHandCircumstances`, every winning reading) | doubles: value; conditions: C++ | `ScoreSeat`, rules page; `CallingFirstHand` also `DeclarationPays`, `ValueLater` |
| Limit hands (the 12 kinds from `ConcealedPungsOneSuit` to `LooseTileFiveDots`) | `Game/ScoreLimit.cpp` (`FindLimitHand`) | switches: value (`limitHands.*`); conditions, priority, "scores the limit": C++ | `ScoreSeat`, rules page, `Table/ScoreText.cpp` |
| Line order and the written-line rule | `Game/Score.cpp` (`ScoreReading`), `ScoreWinner.cpp`, `AddLine` | C++ | the score table prints the order; `kViewMaxScoreLines`; the log |
| The best reading | `Game/Score.cpp` (`ScoreSeat`: largest `raw`, first on a tie), `ScoreReading.cpp` (`BuildReadings`, the standing hand's best pair) | C++ | `ScoreSeat`, `FindLimitHand` |
| Final formula: points x 2^doubles saturating, the limit, round up | `Game/Score.cpp` (`TotalsOf`, `ShiftSaturating`), `Score.h` (`LimitCap`, `RoundDownTo`, `RoundUpTo`) | `rounding`: value; limit: setting; the formula: C++ | `ScoreSeat`, `Arena/ArenaRuleEffects.cpp`, `Match`, rules page, `AssumedLimit` |
| Payments: who pays what, East's factor, a drawn hand pays nothing | `Game/Payments.cpp` (`Settle`), `ScoreHand.cpp` (`SettleHand`) | `eastPaymentFactor`: value; the rule: C++ | `Match::EndHand`, the search, the arena, and a second copy in `Game/OwnDrawsValue.cpp` (`WinPayoff`, `NotWinningValue`) |
| "Obviously the last of four" | `Game/ScoreHand.cpp` (`CountVisibleCopies`) against `obviousCopies` | threshold: value; the count: C++ | `MakeWinInput`; `OwnDraws.cpp` counts its own |
| A win needs the declaration | `Game/HandModel.cpp` (`MayWin`) | switch `play.callingRequired` | `LegalActions`, claims, `DeclarationPays`, `KeepsItsWait`, `ValueLater`, button texts, rules page |
| Minimum score | `Game/HandModel.cpp` (`ReachesMinimum`) | `play.minimumScore` | `LegalActions`, claims, `OwnDraws`, `ComputerWorld`, `AssumedLimit`, `Match` bounds, rules page |
| Chow; robbing a kong | `Game/HandModel.cpp` (`ClaimOptionsFor`, `UpgradeKong`, `Restore`) | `play.chowAllowed`, `play.robbingKongAllowed` | claims, rules page |
| Winning shapes: four sets and a pair, seven pairs (one suit or all honours; any under `sevenPairsAnySuits`), thirteen orphans | `Game/HandShape.cpp` (`IsWinningShape`, `IsSevenPairs`, `IsThirteenOrphans`, `Decompose`) | C++ | model, shanten, waits, `FindLimitHand` |
| Claim priority (mahjong, pung or kong, chow; the farther of two mahjongs), chow from the previous seat only, kong upgrade with the drawn tile only | `Game/HandModel.cpp` (`ClaimPriority`, `BestClaimant`, `ClaimOptionsFor`, `UpgradeKong`) | C++ | claim window |
| Flower and season tiles | `Game/Wall.cpp`, `HandModel::Receive` | `flowers` of a preset and of the settings | wall, options, log, sampled worlds, rules page |
| The kongs that double, bounds of every number | `Game/RuleSet.{h,cpp}` (`IsPlayable`, `kMaxSeveralKongsCount`, `kMaxRule*`) | `severalKongsCount`: value; bounds: C++ | preset reader, `Match::Start` |

### Constants outside `RuleSet`

| Constant | Place | What it is |
|----------|-------|------------|
| `kLittleFourWindsSets`, `kLittleThreeDragonsSets` | `Game/Score.h` | part of two conditions |
| `kLastTileLimitRank`, `kLooseTileLimitRank` | `Game/ScoreLimit.cpp` | the tiles of two limit hands |
| `kSetsInHand`, `kLastChowStartRank`, `kPairsInSevenPairs`, `kOrphanKinds` | `Game/HandShape.h` | shapes |
| `kEastRepeatCountsAsHand` | `Game/Match.h` | match procedure; the bound proof of `Match.cpp` and the rules page `static_assert` on it |
| `kChowPriority`, `kPungPriority`, `kMahjongPriority` | `Game/HandModel.cpp` | claim window |
| `kDefaultLimit`, `kStartingScore`, `kFullMatchHands`, `kShortMatchHands` | `Game/MahjongSettings.h` | settings of a match, not of a rule set; `AssumedLimit` assumes the default limit |
| `kMaxLimit`, `kMaxScore`, `kMaxRulePoints`, `kMaxRuleFactor`, `kMaxRuleDoubles`, `kMaxScoreRounding`, `kMaxEastPaymentFactor` | `MahjongSettings.h`, `RuleSet.h` | safety bounds: no sum leaves an `int` |
| `kViewMaxScoreLines` | `Online/OnlineTable.h` | the most lines a hand can have, **derived from the shape of the scoring code** (the enum ranges) |
| `kMaxScoreLines` | `Table/ScoreText.h` | rows of the end screen, not a rule |
| `kTypicalScores*`, `kOpponentWinPerRoundPermille`, `kDiscardHitPermille` | `Game/OwnDrawsValue.h` | measurements under the classic for the computer player, **not rules** |

### What each preset changes

Every shipped preset but `hong-kong` and `riichi` is a change of values only; none of them changes a pattern, a condition or a formula.

| Preset | Changes against the classic | Hash |
|--------|-----------------------------|------|
| `classic` | (every value, the base) | `c54865f1b66b5faf` |
| `no-one-suit` | `doubles.oneSuitWithHonours` 0, `doubles.oneSuitNoHonours` 0 | `697c832cdc19083b` |
| `no-east-factor` | `eastPaymentFactor` 1 | `c544ddf1b66842c0` |
| `no-calling` | `play.callingRequired` false | `43d44c2b963a62c8` |
| `classic-flowers` | `flowers` true (the 144-tile set, so `Bonus`, `OwnBonus` and `RoundBonus` lines occur) | `a976d7f89641ae6c` |
| `hong-kong` | fan as `doubles`, a table of its own (`totals`, `payment`, rows), `flowers`, minimum 8 points = 3 fan (`docs/rules-hong-kong.md`) | `18c75ac933e7d05e` |

### Every reader of the rules

The files `grep -rnE "rules\.(points|doubles|limitHands|play|rounding|severalKongsCount|obviousCopies|eastPaymentFactor|flowers)|\.rules\b" src/Mahjong`
finds, then the readers it misses. "Name" rows touch the preset's name, not a rule value.

| File | What it reads |
|------|---------------|
| `Game/Score.cpp`, `Game/Score.h` | points, set and one-suit and bonus doubles, rounding; `ScoreInput::rules` |
| `Game/ScoreReading.cpp` | `points.pair` (the standing hand's pair) |
| `Game/ScoreWinner.cpp` | winner points and doubles, `severalKongsCount`, `obviousCopies`; `NoPoints` compares the point sum with `points.win` |
| `Game/ScoreLimit.cpp`, `Game/ScoreLimit.h` | `limitHands` |
| `Game/ScoreHand.cpp` | copies `rules` into a score input; `eastPaymentFactor` into `Settle` |
| `Game/RuleSet.cpp` | bounds and hash |
| `Game/HandModel.cpp`, `Game/HandModel.h` | the four `play` fields (conditions, `Restore`) |
| `Game/Match.cpp` | `IsPlayable`, minimum against `LimitCap`, flowers |
| `Game/MatchLog.cpp` | equality of settings (`rules`, `rulesName`) |
| `Game/ComputerView.cpp` | copies `rules` into the view; `AssumedLimit` (minimum, rounding) |
| `Game/ComputerTurn.cpp`, `Game/ComputerTurn.h` | `callingRequired`, `doubles.callingFirstHand` (`DeclarationPays`, `KeepsItsWait`); `IsValueTile` / `KeepValue` (three set doubles) |
| `Game/ComputerClaim.cpp` | `IsValueClaim` through `IsValueTile` |
| `Game/ComputerSearch.cpp` | `KeepValue`; rollouts score by `SettleHand` |
| `Game/ComputerWorld.cpp`, `Game/ComputerWorld.h` | `flowers`, `rules` into the sampled world, `AssumedLimit`, minimum |
| `Game/OwnDraws.cpp`, `Game/OwnDraws.h` | scores by `ScoreSeat` under the view's rules, minimum, `eastPaymentFactor`, `callingRequired`; `ValueLater` scores with `callingFirstHand` set to 0 (a counterfactual) |
| `Game/CLAUDE.md`, `CLAUDE.md`, `Online/CLAUDE.md` | docs that state the behaviour |
| `Rules/RulePresets.cpp` | reads, bounds and applies presets; `flowers` |
| `Table/RulesText.cpp` | puts point, factor, threshold, minimum, rounding and East values into texts; lists doubles above 0 and limit hands that are on; picks text variants by switches |
| `Table/WindMarks.cpp` | `ownWindSet`, `roundWindSet` above 0 |
| `Components/MahjongTableComponent.cpp` | `play` for the buttons' sentences |
| `Components/MahjongTableModel.cpp` | `WindMarkOf` |
| `Arena/ArenaRuleEffects.cpp` | `rounding` and the limit: the added score of a line is `TotalsOf` without it (a counterfactual) |
| `Arena/ArenaChartsClasses.cpp`, `Arena/ArenaChartsDiscards.cpp` | `IsValueTile` classes |
| `Arena/ArenaCli.cpp`, `Arena/ArenaMatrix.cpp` | name rows: lists of settings under rules |
| `Analyzer/AnalyzerPosition.cpp` | `flowers` |
| `Analyzer/AnalyzerReport.cpp` | copies the view's `rules` into the reported settings |
| `ToolsCommon/RulesOption.cpp` | name and hash line of a report; `--rules=<file>` |
| `MahjongOptions.cpp` | `flowers` against the preset's |
| `MahjongSetState.cpp`, `MahjongWireJson.cpp`, `MatchLogJson.cpp`, `MatchLogJson.h` | name and hash rows (`RulesHash`, `ResolvePresetIdentity`); the log reader holds `flowers` to the preset |
| `Online/OnlineClient.cpp`, `Online/OnlineScreens.cpp`, `Online/OnlineWords.h` | name rows: the host's preset name in the room options, the refusal's words |
| `Online/OnlineTable.cpp`, `Online/OnlineMirror.cpp` | the view's preset resolved by name and hash and applied |

Readers the pattern does not find: `Game/OwnDrawsValue.cpp` (the payment rule a second time), `Table/ActionButtons.cpp`
(`play.callingRequired` through a `PlayRules` argument whose default is `{}`), `Components/MahjongHudComponent.cpp`,
`MahjongStateJson.cpp`, `Arena/ArenaHand.cpp` (`SettleHand`), `Table/ScoreText.cpp` (kind names; **a kind at or after
`ConcealedPungsOneSuit` is printed as a limit hand**), `Online/OnlineTable.h` (`kViewMaxScoreLines`), `Table/PracticePuzzle.cpp`
(default settings mean the classic), `Game/Payments.h` and `Game/Score.h` (defaults of the East factor and the rounding in
arguments), `Components/MahjongOnlineComponent.cpp` (the host's preset name).

The preset's name was **shown on the rules page only** (`rules.match.preset` in `RulesText.cpp`): neither the end screen nor the score
reading names it.

## The line

**Skeleton** = C++ in `Game/` that data cannot change. **Value** = a named number or switch of `RuleSet`. **Formula** =
a program in the rules data over the facts of a hand.

| Item | Becomes | Reason |
|------|---------|--------|
| Phases, draws, the claim window and its priority, kongs, replacement tiles | skeleton | the owner's skeleton; a change is new procedure |
| What a set is, how a hand splits into sets and a pair, which set a claimed tile opens | skeleton (the readings) | shapes and readings are what formulas read |
| Winning shapes, the suit rule of seven pairs included | skeleton | asked in shanten and wait searches that take no rules but a switch and allocate nothing; another shape is new code (or a new `RuleSet` switch, as `sevenPairsAnySuits`, left out of the hash at today's value) |
| The best reading, the first on a tie; a standing hand's pair is the one the pair rows give the most points, first on a tie, none at 0 | skeleton, calling the pair formulas | the choice is part of reading; the worth of a pair is data |
| The families of lines and their order (winner points, set points, pair, bonus, set doubles, suit, bonus doubles, shape doubles, circumstances) and the loop over sets or bonus tiles | skeleton; **row order inside a family is data** | a formula yields one value, so the skeleton loops the scope; the order is visible in the score table and the log |
| "A line worth nothing is not written"; a limit hand's one line always is | skeleton | part of the log's bytes |
| Points and doubles of every line and its condition | formula | the score table |
| Every amount, factor, threshold and switch of `RuleSet` | value, read by the formulas | the preset's surface, the rules page and the hash stay as they are |
| The little four winds' 3 sets, the little three dragons' 2, the 1 and 5 dots of two limit hands | formula (literals in their rows) | they are those rows' conditions |
| Which limit hands there are, their conditions, priority and score | formula; row order is priority | a house rule chooses which count and for how much |
| Final score, cap and rounding | formula (`raw`, `cap`, `score`) | the entry's "final formula" |
| Payment between two seats | formula | "how payments go" |
| Walking the pairs of seats, zero sum, a drawn hand pays nothing, clamps | skeleton | keeps `Settle`'s contract and the bound proof |
| May the seat win (declaration), whether a minimum is needed and whether it is met | formula | conditions of legality |
| May the discard be taken for a chow; may a kong be robbed | formula | conditions of legality; the skeleton supplies "from the previous seat" |
| Facts: only winning tile, visible copies of the winning kind, suits and honours of the hand, point sum so far | skeleton computes, formulas read | searches and counting over the table |
| `kEastRepeatCountsAsHand`, settings (limit, starting score, hands) | skeleton and settings | match procedure with a bound proof; a later house rule adds a value |
| Bounds of every number, clamps of every formula result | skeleton | a formula's result is not bounded by its file |
| Computer heuristics and measured constants (`KeepValue` ranks, typical scores, search knobs) | skeleton (not rules) | |
| `ScoreKind` and its words | skeleton | the log, the room's view and both languages name the kind: **a new pattern name is a new enumerator and strings**; its condition and worth are data |

The house rules the entry names:

| House rule | How data reaches it |
|------------|---------------------|
| A minimum score to win | the value `play.minimumScore`; the formula `minimumMet` may count doubles instead (tested) |
| The limit | the setting `limit`; the `cap` formula and a limit row's `score` |
| Which special hands count and for how much | the switches `limitHands.*`; a limit row's `score` (`min(300, total.cap)`, tested); a hand counted as doubles instead is an added row in a family of doubles (tested; `Table/ScoreText.cpp` then needs to stop reading "limit" from the kind) |
| How payments go | the payment formula: losers do not settle among themselves, or the seat that gave the winning tile pays for all (both tested) |

No second copy is left beside the formulas: `NotWinningValue` and `WinPayoff` evaluate the payment formula, and what the computer
player, the arena's charts and the table's marks want to know are questions of `Game/RuleQuestions.h`. A value tile is one whose
open pung some set-doubles row gives a double; the wind marks are the `OwnWindSet` and `RoundWindSet` rows; a declaration pays
when some source refuses an undeclared seat or the `CallingFirstHand` row gives it a double; a waiting hand may be kept
undeclared when some source allows an undeclared win. A question that costs many evaluations is asked once per decision or hand.

## The facts and the formulas

### Levels

A formula reads fields of objects at named levels. Each scope declares only its own levels, so a formula that reads a level its
scope has not is a load error ("unknown level"), never a null read.

| Level | Fields | Declared in |
|-------|--------|-------------|
| `rules` | the reflected `RuleSet` (`rules.points.win`, `rules.doubles.*`, `rules.limitHands.*`, `rules.play.*`, `rules.rounding`, `rules.obviousCopies`, ...) | every scope |
| `hand` | `won`, `source`, `loose`, `lastLiveTile`, `winning` (a tile), `seatWindTile`, `roundWindTile`, `seatWindNumber`, `roundWindNumber`, `callingDeclared`, `callingAtDiscardCount`, `onlyWinningTile`, `visibleWinningCopies`, `suits` (how many), `honours`, `sevenPairs`, `thirteenOrphans`, `openMelds` (melds made by a claim: a concealed kong is none, nor is a set a winning discard completes), `flowers`, `seasons` (the seat's bonus tiles of each sort), `dora`, `uraDora` (held tiles the indicators point at, per indicator), `redDora` (the red fives held, melds included; one that is an indicator's dora counts in both), `ippatsu`, `doubleCalling`, `firstTurn`, `lastDiscard` (what the moves before the win say), `held` (tiles, melds included), `readings` (list of readings, for limit rows) | line and limit scopes |
| `lines` | `points`: the sum of the point lines written before this row | line scopes |
| `set` | `kind`, `concealed`, `first` (a tile) | set rows |
| `tile` | the pair or the bonus tile | pair and bonus rows |
| `reading` | `sets`, `pair` (a tile), `complete` (four sets and a pair), `wait` (`None` unless `rules.waitShapes`) | shape rows |
| `total` | `points`, `doubles`, `dora` (those of the doubles that dora lines gave), `limit`, `raw`, `cap` | totals, limit rows |
| `pay` | `payerScore`, `payeeScore`, `payerEast`, `payeeEast`, `payerWins`, `payeeWins`, `payerGaveWin`, `selfDraw` | payment |
| `call` | `callingDeclared`, `source` | may-win |
| `scored` | `points`, `doubles`, `score` of the win asked about | the minimum |
| `claim` | `fromPrevious` | chow, robbing |

A tile is `valid`, `notation` (a text, `'Rd'`), `suit`, `rank`, `suited`, `simple`, `terminal`, `honour`, `wind`, `dragon`,
`green`, `bonusNumber` (-1 for no bonus tile).

**No peeking:** every fact of a hand comes from a `ScoreInput`, which holds one seat's own hand, the public result and a count of
copies lying open; a computer player builds it from its `TableView` as `OwnDraws` does. No level holds a model. `pay` takes
the four scores, which exist at a settlement; the computer player feeds it typical scores.

### Rows, in line order

`kind: when -> points or doubles [line's tile]`. No `when`: always.

```
winner (a winning seat only)
  Win:                 -> points rules.points.win
  WinTileFromWall:     hand.source == SelfDraw -> points rules.points.winTileFromWall [winning]
  OnlyWinningTile:     hand.onlyWinningTile -> points rules.points.onlyWinningTile [winning]
setPoints (each set)
  Pung:  set.kind == Pung -> points rules.points.openSimplePung * select(set.first.simple, 1, rules.points.honourFactor)
                                    * select(set.concealed, rules.points.concealedFactor, 1) [set]
  Kong:  set.kind == Kong -> points <the product of Pung> * rules.points.kongFactor [set]
pair (the reading's pair, if any)
  Pair:  -> points rules.points.pair * ((select(tile.dragon, 1, 0) + select(tile.notation == hand.seatWindTile, 1, 0))
                    + select(tile.notation == hand.roundWindTile, 1, 0)) [tile]
bonusPoints (each bonus tile)
  Bonus: -> points rules.points.bonus [tile]
setDoubles (each set)
  DragonSet:    set.kind != Chow && set.first.dragon -> doubles rules.doubles.dragonSet [set]
  OwnWindSet:   set.kind != Chow && set.first.notation == hand.seatWindTile -> doubles rules.doubles.ownWindSet [set]
  RoundWindSet: set.kind != Chow && set.first.notation == hand.roundWindTile -> doubles rules.doubles.roundWindSet [set]
suits
  OneSuitWithHonours: hand.suits == 1 && hand.honours -> doubles rules.doubles.oneSuitWithHonours
  OneSuitNoHonours:   hand.suits == 1 && !hand.honours -> doubles rules.doubles.oneSuitNoHonours
bonusDoubles (each bonus tile)
  OwnBonus:   tile.bonusNumber == hand.seatWindNumber -> doubles rules.doubles.ownBonus [tile]
  RoundBonus: tile.bonusNumber == hand.roundWindNumber -> doubles rules.doubles.roundBonus [tile]
shape (a winning seat only; doubles rules.doubles.<kind>)
  OnlyPungs:       reading.complete && count(reading.sets, s, s.kind != Chow) == 4
  NoPoints:        reading.complete && lines.points == rules.points.win
  LittleFourWinds: reading.complete && count(reading.sets, s, s.kind != Chow && s.first.wind) == 3 && reading.pair.wind [pair]
  LittleThreeDragons: reading.complete && count(reading.sets, s, s.kind != Chow && s.first.dragon) == 2 && reading.pair.dragon [pair]
  TerminalsOrHonoursEverywhere: reading.complete
        && all(reading.sets, s, select(s.kind == Chow, s.first.rank == 1 || s.first.rank == 7, s.first.terminal || s.first.honour))
        && (reading.pair.terminal || reading.pair.honour)
  FullyConcealed:  reading.complete && all(reading.sets, s, s.concealed)
  SeveralKongs:    reading.complete && count(reading.sets, s, s.kind == Kong) >= rules.severalKongsCount
                   && count(reading.sets, s, s.kind == Kong) < 4
circumstances (a winning seat only; doubles rules.doubles.<kind>)
  LooseTile:        hand.loose [winning]
  LastTile:         hand.lastLiveTile [winning]
  RobbedKong:       hand.source == RobbedKong [winning]
  ObviouslyLast:    hand.visibleWinningCopies >= rules.obviousCopies [winning]
  CallingFirstHand: hand.callingDeclared && hand.callingAtDiscardCount == 0
```

The owner's readings of the limit hands (2026-11-08): one suit means no honours (`ConcealedPungsOneSuit`), all green is pungs and a pair, the big three dragons' fourth set is a pung or kong of the pair's suit, four kongs count open or concealed.

Limit rows, in priority order (the first that holds wins; each also asks its switch `rules.limitHands.<kind>`; score `total.cap`):

```
SevenPairsHonours:     hand.sevenPairs && all(hand.held, t, t.honour)
SevenPairsOneSuit:     hand.sevenPairs && !all(hand.held, t, t.honour)
ConcealedPungsOneSuit: hand.suits == 1 && !hand.honours && any(hand.readings, r, r.complete && all(r.sets, s, s.kind != Chow && s.concealed))
HonoursOnly:           all(hand.held, t, t.honour) && any(hand.readings, r, r.complete)
TerminalsOnly:         any(hand.readings, r, r.complete) && all(hand.held, t, t.terminal)
AllGreen:              all(hand.held, t, t.green) && any(hand.readings, r, r.complete && all(r.sets, s, s.kind != Chow))
BigThreeDragons:       any(hand.readings, r, r.complete && count(r.sets, s, s.kind != Chow && s.first.dragon) == 3
                           && any(r.sets, s, s.kind != Chow && s.first.notation == 'Rd')      (and the same for 'Wd', 'Gd')
                           && any(r.sets, s, s.kind != Chow && s.first.suited && r.pair.suited && s.first.suit == r.pair.suit))
BigFourWinds:          any(hand.readings, r, r.complete && any(r.sets, s, s.kind != Chow && s.first.notation == 'Ew')
                           (and the same for 'Sw', 'Ww', 'Nw'))
FourKongs:             any(hand.readings, r, r.complete && all(r.sets, s, s.kind == Kong))
ThirteenOrphans:       hand.thirteenOrphans
LastTileOneDot:        hand.lastLiveTile && hand.winning.notation == '1p' && any(hand.readings, r, r.complete)
LooseTileFiveDots:     hand.loose && hand.winning.notation == '5p' && any(hand.readings, r, r.complete)
```

Totals, evaluated in this order, each result written into `total` for the next:

```
raw:   int(min(int64(total.points) * at(total.doubles, 1, 2, 4, <every power of two up to>, 2147483648), 2147483647))
cap:   select(total.limit > 0, total.limit - (total.limit % rules.rounding), 0)
score: select(min(total.raw, total.cap) % rules.rounding == 0, min(total.raw, total.cap),
              (min(total.raw, total.cap) + rules.rounding) - (min(total.raw, total.cap) % rules.rounding))
```

Payment (the skeleton asks it for every ordered pair of seats and moves the answer from payer to payee), and the conditions:

```
payment:       select(pay.payerWins, 0, select(pay.payeeWins, pay.payeeScore, max(pay.payeeScore - pay.payerScore, 0)))
                 * select(pay.payerEast || pay.payeeEast, rules.eastPaymentFactor, 1)
may win:       call.callingDeclared || !rules.play.callingRequired
minimum asked: rules.play.minimumScore > 0              (only then is anything scored)
minimum met:   scored.score >= rules.play.minimumScore
chow:          claim.fromPrevious && rules.play.chowAllowed
robbing:       rules.play.robbingKongAllowed
```

What the skeleton feeds and holds them to:

- **Payment:** the scores enter `pay` held to `0..kMaxLimit`; an answer is held to `0..kMaxPayment` (`Game/Payments.h`) and a
  negative one is 0, so money goes one way between two seats and the bound proof of `Match.cpp` holds whatever the formula says.
  `pay.payerGaveWin`: the hand was won on this payer's discard or robbed kong. A drawn hand asks nothing.
- **The computer's averages** are the same formula: East is the seat itself or one fixed other seat; a hand that does not win meets
  each of the three others as a winner by self-draw; its own win on another seat's tile is averaged over the three that can have
  given it. The seats a payoff does not value stand at the typical score.
- **Claims** are asked per claimant with its own `claim.fromPrevious`, so a preset may open chows to any seat, and a kong upgrade
  opens a window exactly when some seat has a claim in it. A replayed state with a chow or a robbing window is refused only when
  no value of `fromPrevious` allows it.
- **A minimum** is asked of the breakdown (`scored`), where a limit hand has a `score` and no points or doubles.

### The proof

A temporary test (`ScoreFormulaProbeTest` with the facts types and an interpreted scorer; not committed) compiled these formulas
with `CompileValue<T>` and compared them with the C++, in `macos-debug`. The readings stayed the C++ ones; the C++ score of one
reading was exported for the run.

| Comparison | Over | Mismatches |
|------------|------|------------|
| every reading: kind, tile, points, doubles of each line in order, points, doubles, raw, score; and `ScoreSeat` with the limit hand | 98 853 inputs, each under its own rules, the five shipped presets that read the classic's table (`hong-kong` is not in `kGoldenRuleSets`: `HongKongScoreTest` holds it), a rule set with every number moved and one with every limit hand off: 790 824 inputs scored, 845 552 readings, 3 991 653 lines | 0 |
| `TotalsOf`: raw and score | 21 420 cases of points up to `INT_MAX`, doubles up to `INT_MAX`, limits from `INT_MIN` to `INT_MAX`, six roundings (12 264 saturated, 17 403 above the cap) | 0 |
| `Settle` | 100 000 random score sets, winners (19 968 drawn), Easts and factors, seed 20261203 | 0 |
| `WinPayoff`, `NotWinningValue` from the payment formula | 16 016 and 48 048 cases, every East factor | 0 |
| `IsValueTile`, `PairPoints`, `WindMarkOf` from the rows; `DeclarationPays` and `KeepsItsWait` against their one-line expressions | 207 rule sets, 112 608 tile cases | 0 |
| listed `DeclareWin` and mahjong claims, listed chows, whether a window opens on every kong upgrade | 12 rule sets (the presets, minimum scores 30, 60, 300 with and without the declaration, no chow and no robbing) x 120 hands from seed 20261203, a third of them by a seat that never declares: 109 210 states, 1 293 winning shapes (548 legal), 10 510 listed chows, 429 upgrades (3 opened a robbing window) | 0 |

The corpus of the first row: 800 hands (495 won) of computer matches, 160 per shipped preset from seed 20261201, half Normal, half a
random seat that takes every win, sampling standing hands and every winning shape (38 562 inputs); 40 000 random winning and
20 000 random standing hands from seed 20261202, each under random rules too; 291 hand-built cases (the shapes of the limit
tests with every source, circumstance and two winds). **Every row's condition and every limit condition answered both true and
false**, and every `ScoreKind` occurred. The conditions of play in their own run (false / true): may win 11 / 1 288, minimum asked
336 / 952, minimum met 737 / 215, chow 31 479 / 14 462, robbing 35 / 398.

Limits of the proof: no limit hand came out of played hands (they are the random and hand-built ones); few robbing windows opened
(the score of a robbed kong is covered by the random and built hands); the shapes, the readings, the points of play where a
condition is asked and the walk over seats stayed C++ and are not proved by this.

## The engine

What each item needed from the computed values (`engine/src/Modules/BECore/Values/`) **at the research** (engine `f358a4955`):
this section's table speaks of that engine. No gap blocked a switch.

| Need | Expressible then? |
|------|--------------|
| numbers, switches, enum comparisons, a parameter inside a nested struct | yes (`rules.points.win`, `hand.source == RobbedKong`) |
| loops over sets, tiles and readings, nested, reading the outer variable | yes (`count`, `all`, `any`); the longest formula is 414 bytes of 4 096, the longest program 85 instructions, the most registers 12 of 32 |
| naming a tile | yes: a `PoolString` fact against a literal (`== 'Rd'`). Generated C++ never binds a program with a text constant (`Values/Programs/Native/`), so the four limit rows that name a tile stay interpreted even there; an index fact (or `suit` and `rank`) avoids it |
| 2 to the doubles, saturating | no power, shift or saturating operation; **an `at(...)` table of 32 `int64` entries with `min` gives the same results** (proved at the boundaries) |
| a line per set or tile; points and doubles of one row | one value per formula: the skeleton loops the scope and a row holds a formula each for `when`, `points`, `doubles` |
| a named value used twice | not there: `score` writes `min(total.raw, total.cap)` four times and `Kong` repeats `Pung`'s product. Workaround: stages that write into a level (`raw`, `cap`, `score`) or repeated text |
| parameters | the reflected `rules` level. `ByLevel` through `IValueTables` would copy the numbers into the programs at load: a program per preset, and values the rules page could not read |
| compiling and running with no `CoreManager` | yes: the compiler, the program pool and the type registry are enough (what the tools and the room server need) |
| a stable text of a formula for a hash | `ParseExpression` and `PrintExpression`: the printed form of each of the 87 texts of the rows prints to itself, and one that is a program compiles to the same program. The engine promises "the same tree", not the same bytes across versions: the game pins its hashes in a test |
| `--rules=<file>` | the pool only grows, one entry per distinct program, refused past 2^18: the table is 43 programs (of 108 formulas, the rest folded to a constant or one field) |
| zero allocations | `Evaluate` allocates nothing; compiling allocates at load only. The facts are the skeleton's objects: lists in them are `FixedVector` |
| one answer on every platform | integer programs: operations wrap, division by zero is 0, no floating point |
| refusing hostile or wrong content | compile errors carry the column; a wrong level, an unknown name and an unknown operator are load errors; a result is not bounded, so the skeleton clamps |

A reflected facts type (`BE_CLASS`) has a virtual table pointer, so the facts are not plain aggregates: build them in place.

Three engine entries were drafted from the gaps, and all three are in the engine since:

| Entry | What the engine has now | Since |
|-------|-------------------------|-------|
| `data-values-native-text-constants` | generated code binds a program with a text constant | 0.32.2 |
| `data-values-power-saturate` | saturating add, multiply and shift left (`add_sat`, `mul_sat`, `shl_sat`) | 0.32.3 |
| `data-values-named-values` | named formulas of a document (`<formulas>`), computed once per run | 0.32.4 |

The classic table uses none of them: a change of its text moves its digest and with it every hash ("The hash").

## The data format

Built; the format, override rules and load errors are written once, in `src/Mahjong/Rules/CLAUDE.md`, "The score table".

### The file

The table lives in the classic preset file, `config/rules/MahjongRulesClassic.xml`, in one element beside the values; it is compiled
into the programs like the rest of the file. `&&` and `<` are XML-escaped in an attribute.

```xml
<rules name="classic" rounding="10" ...>
  <points .../> <doubles .../> <limitHands .../> <play .../>
  <table>
    <winner>
      <line kind="Win" points="rules.points.win" />
      <line kind="WinTileFromWall" tile="winning" when="hand.source == SelfDraw" points="rules.points.winTileFromWall" />
    </winner>
    <!-- setPoints, pair, bonusPoints, setDoubles, suits, bonusDoubles, shape, circumstances -->
    <limits>
      <limit kind="ThirteenOrphans" when="rules.limitHands.thirteenOrphans &amp;&amp; hand.thirteenOrphans" score="total.cap" />
    </limits>
    <totals raw="..." cap="..." score="..." unit="points|fan|han" />
    <payment amount="..." />
    <win may="..." minimumAsked="..." minimumMet="..." />
    <claim chow="..." robKong="..." />
  </table>
</rules>
```

Where what is built differs from what was proposed:

- Any score kind may stand in any group and among the limits, once in each: the words say "limit" because the breakdown scored one,
  not because of the kind.
- The most lines of a score is held by the scorer, not by a load error: the loader cannot see that rows exclude each other, and the
  classic's rows, counted once per element of their scope, could write more than the room's view takes. It holds for a hand of the
  tile set; an input with more bonus tiles than the set has keeps every line (a record holds one).
- The pair rows have no `lines` level, because they also choose a standing hand's pair before any line exists.

### How `Game/` receives it

`Game/` has a plain `ScoreRuleTable` (kinds and `Value<bool>` / `Value<int32_t>`), the facts types and their declarations; `Rules/`
reads the XML and compiles the texts. `MahjongSettings::rules` stays a `RuleSet`, the values as before, plus a member that is not
reflected, a pointer to the table, null meaning the classic's: tables are immutable, shared when their text is the same and live as
long as the process (as programs do), so rules stay cheap to copy and the table travels with them into views, sampled worlds and the
log's settings. `IsPlayable` refuses rules with no table. The skeleton clamps what formulas answer: a line's points and doubles to
the bounds of the rules, `raw` to not below 0, `cap` and `score` to `0..LimitCap` and down to the rounding; the sums of the lines
saturate; a payment as above ("The facts and the formulas").

**Default-constructed settings** are the classic, and no value of it is written in C++. `RuleSet()` is a copy of
`ClassicRules()`, declared in `Game/` and defined in `Rules/` (read from the compiled-in classic preset file at the first call, no
`CoreManager`), so default `MahjongSettings`, a `ScoreInput` and a `TableView` hold the classic. **The reader starts from an
explicitly empty rule set** (`kEmptyRules`), never from a default one, or reading the classic would ask for the classic. If the
file does not read, the default is the empty rules and no match starts. The other choice, a default that is empty and unplayable,
would have changed some 270 test lines for no gain in behaviour. The payment and the button functions take the rules, and the
rounding functions of `Score.h` their step, with no default.

**The rules page** reads the values (`rules.points.win`, the switches) for its numbers and lists, except the points of its example
sets, which it asks the rows (`SetPointsOf`); what it says of the declaration, chows, robbing and the minimum it asks
`Game/RuleQuestions.h` too. Its sentences describe the classic structure: a preset that overrides a formula needs words of its
own, which a test per shipped preset holds it to.

### The hash

`RulesHash` is the walk over the names and values of `RuleSet`, then, **only when the table is not the one the shipped hashes were
made with** (the digest of its canonical text against one pinned in C++), mixes in that text: group, kind, tile and the printed form
of each formula in row order, the limit rows (and `stack` when on), the totals (and their `unit` when it is not `points`), the formulas of the payment, the win and the claims. So the
hashes above of the presets on the classic's table stay, a comment or a changed layout moves nothing, a changed formula or row order is another identity, and
an edit of the classic table moves every hash, which the pinning test refuses, as a changed value does. The digest is an identity,
not a rule. **No change of the log, save or wire format**: they carry the name and the hash; a log older than the preset member
reads as the classic. No owner question comes out of this.

## Cost

**Information, not a gate** (owner, 2026-12-01). Up to "Measured after the switch" it is **an estimate** made before any switch:
its interpreted scorer is the temporary probe (it builds the facts, evaluates every row of a family and asks the pair rows for a
standing hand), not the final scorer.

Machine: Apple M4 Pro (14 cores, 48 GB), macOS 26.2, `macos-release`, one thread, game commit `fb4bbc8` (the probe added),
engine `f358a4955`, 2026-12-01, while other loops built on the same Mac (load average 10 to 50). `BagiMahjongArena` with
`--jobs=1 --others=normal --first=4000` and:

| Run | Options | Hands |
|-----|---------|-------|
| normal | `--focus=normal --seeds=1000` | 4 000 |
| search | `--focus=normal:searchWorlds=2,searchCandidates=3 --seeds=24` | 96 |
| own draws | `--focus=normal:ownDrawsDepth=1,ownDrawsPickWait=1,ownDrawsDiscardWins=1,ownDrawsClaimDepth=1,ownDrawsDeclareDepth=1 --seeds=100` | 400 |
| minimum | `--focus=normal --seeds=1000 --rules=<file>`: `<rules name="minimum-40" base="classic"><play minimumScore="40" /></rules>` | 4 000 |

A temporary hook in `ScoreSeat` counted the calls and timed the C++ inside the run, kept an even sample of the inputs (every call,
every 16th in the own-draws run) and then timed both scorers over that sample (lowest of 7 passes). The two last rows are the
whole run, the same program with the hook off and with the probe's scorer in place.

| | normal | search | own draws | minimum |
|---|---|---|---|---|
| `ScoreSeat` calls | 16 732 | 22 126 | 879 488 | 35 680 |
| calls a hand | 4.2 | 230 | 2 199 | 8.9 |
| C++ scoring inside the run, clock included | 10.7 ms | 14.0 ms | 172 ms | 31 ms |
| share of the run's time | 0.1 % | 0.1 % | 3.9 % | 0.2 % |
| C++ a call (sample) | 440 ns | 480 ns | 228 ns | 701 ns |
| interpreted a call (sample) | 1 216 ns | 1 205 ns | 651 ns | 1 910 ns |
| of it readings and facts, no formula | 421 ns | 445 ns | 212 ns | 670 ns |
| run with the C++ rules, lowest of 5 | 10.59 s | 9.09 s | 4.36 s | 11.43 s |
| estimate with the table: calls x the difference a call | +13 ms (+0.1 %) | +16 ms (+0.2 %) | +372 ms (+8.5 %) | +43 ms (+0.4 %) |
| run with the probe's scorer in place, lowest of 5 | 10.76 s | 9.14 s | 4.77 s | 11.44 s |

- The report on stdout was **the same bytes** with the probe's scorer in place of `ScoreSeat` in all four runs, and the two scorers
  agreed on every sampled input. This replaced the score only: payments and the conditions of a win stayed C++.
- A payment of a hand costs about 7 ns in C++ and 230 ns as 12 evaluations of the payment formula: about 1 ms in the normal run.
- The two rows of runs were taken in turns. Their lowest times agree with the estimate (own draws +9 %, the others under 2 %,
  while single runs of one command differed by up to twice under this load): the table costs nothing visible where hands are mostly
  settled, and **some percent for a caller that scores during play** (the own-draws knobs, which are off in every level). The
  shanten search is what takes the arena's time.
- Generated code (`data-values-codegen`, not required): at the engine's measured ratios (about 4 to 7 times faster than the
  interpreter on scalar formulas, about 5 times on list loops: `Values/CLAUDE.md`, "Benchmark") it would cut most of the formula
  part, two thirds of an interpreted call, and nothing of the readings and facts.

### Measured after the switch

**Information, not a gate.** The arena of the rules from data (game commit `9fd4596`) against the arena of the C++ rules (`main`,
commit `ed95603`), the same engine (`ffb78b81c`), both `macos-release`, on the machine above, 2026-12-01, load average 7 to 15
over the runs. **It is after the merge of `main`'s shanten table**, which both programs have and which took most of a run's time
away, so compare the two columns with each other, not with the table above. The four runs of that table, the two programs in turns,
5 times each:

| Run | C++ rules, lowest of 5 | rules from data, lowest of 5 | difference |
|-----|------------------------|------------------------------|------------|
| normal | 1.29 s | 1.53 s | +0.24 s, +19 % |
| search | 1.41 s | 1.65 s | +0.24 s, +17 % |
| own draws | 1.44 s | 2.53 s | +1.09 s, +75 % |
| minimum | 1.48 s | 1.80 s | +0.32 s, +22 % |

- The report on stdout was **the same bytes** from both programs in all four runs, every time.
- Before the shanten table the same runs took 4 to 11 s and the rules from data added 0.16, 0.17, 1.13 and 0.28 s to them (load 3
  to 5): about the same time, now a larger share of a shorter run.
- The estimate above covered the scorer alone. The own-draws run, which scores during play, costs far more than it said; how the
  difference splits between scoring, payments, conditions and the readers' questions was not measured.

## The proof before the deletion

### The guards before the records

| Guard | Rules | What it holds |
|-------|-------|---------------|
| `Score*Test`, `PaymentsTest` | classic | lines, limits and payments of hand-built hands against numbers written in the tests |
| `RuleSetScoreTest`, `RuleSetHandModelTest`, `RuleSetMinimumScoreTest`, `RuleSetComputerTest` | values and switches changed one or a few at a time | behaviour, not the whole answer over a corpus |
| `RulePresetsTest` | every preset | values and hashes |
| `RulePresetMatchTest` | every preset | a match replays from its own lines: written and replayed by the same code, so no memory of today |
| `RuleSetClassicGoldenTest` | classic, and the classic with the flowers option | a hash of every log line, breakdowns included, of 3 matches |
| `MatchLogGoldenTest` | classic | 10 real old logs read; 4 of them replay as far as they go, with 3 settlements in all |
| `ComputerLevelTest`, `ArenaClassicRulesTest`, `ArenaReportJsonTest`, `ArenaChartsRunTest`, `AnalyzerReportTest` | classic | the computer's scores and report bytes |

Their recorded bytes are the classic's; the other presets had none, and whole played hands are no source of limit hands (the
800 hands of the probe's computer matches had none).

### What is recorded

The records are in `tests/golden/rules/`, written from the C++ rules (`SOURCE.txt` there names the product commit, the engine
commit and what wrote each file) and read by `tests/RulesGolden*Test.cpp` and `tests/ArenaRulesGoldenTest.cpp`.

**The rule sets**, 32 (`kGoldenRuleSets` of `tests/RulesGoldenSupport.h`): the five shipped presets of the classic's table (not `hong-kong`) and 27 variant files of values
over the classic (`presets/`), so they read before and after the switch: each limit switch off and all of them off; no chow; no
robbing; minimum 30, 60 and 300, each with and without the declaration; each of the three set doubles off alone; every number moved
off the classic (which shows a formula that holds a number of its own); every number 0; every number at its bound.

| Record | Files | Content | Compared |
|--------|-------|---------|----------|
| score breakdowns | `score_inputs.txt`, `scores/` | 1 122 score inputs (284 hand-built by the scoring tests, 30 of their played hands, 318 added, 40 readings of equal `raw`, 450 of computer matches); per rule set the lines, totals and limit hand of each, a set other than the classic as the lines that differ from it | line by line |
| corpus | `corpus.txt` | 8 000 inputs made from seeds by the test's own generator, in 16 batches | a hash of the inputs per batch, a hash of the breakdowns per rule set and batch |
| payments | `payments.txt` | the East factor of each rule set; per such factor 16 score lists, the drawn hand and every winner, every East | the factor of each rule set and the four changes |
| readers | `readers.txt` | per rule set and pair of winds the tiles `IsValueTile` names and what `WindMarkOf` answers | line by line |
| conditions | `conditions/` | per rule set 48 seeded hands (one in eight under a limit of 20) played by the test's own chooser, with a seat that never declares: the phase, the seats asked and the legal actions of all four seats at every state, and the settlement; 17 positions laid out by hand where a condition decides (54 position and rule set records) | a hash per hand, the whole text of 6 hands and of the positions |
| match logs | `logs/` | 23 stored logs with their breakdowns: two matches of eight hands per shipped preset, the last hand of a match for each of the 12 limit hands and for a robbed kong | each replays to its end and echoes the stored bytes after the first line |
| arena reports | `arena/`, and `golden/arena_classic_rules.txt` for the classic | per rule set of `classic-flowers`, `no-calling`, `no-east-factor`, `no-one-suit` and `min-60` easy, normal and the own-draws knobs on 4 seeds and a search player on 1; a matrix over the five presets of the classic's table and `min-60`; a paired (`no-calling`) and an unpaired (`classic-flowers`) rules comparison with the classic | byte for byte, at one job and at several |

- **What the records do not reach:** a robbing window opens in no seeded hand (the positions and a log hold it); a minimum of 300 is
  reached by a played hand about never, so its wins are the positions'; the logs are of shipped presets only (a log names a preset);
  the arena's games hold no limit hand, so a changed limit row fails the scores and the corpus, and an arena report only where it
  prints the rules' hash.
- **Size and time:** about 2 MB. In `macos-debug` on an Apple M4 Pro, shared with other builds, every case of `MahjongTests` takes
  under 1 s and all of them some 15 to 25 s; the arena's cases are in `MahjongToolsTests`, a few seconds each.
- **Checkable with the C++ gone:** the tests call only what stayed (`ScoreSeat`, `SettleHand`, `HandModel` and its shapes,
  `Match`, `TableSession`, `ReplayMatchLog`, the arena's runs, the preset reader), the inputs are data and the logs are stored. A
  call that changes its shape goes through an adapter of `tests/RulesGoldenSupport.h`, so such a change edits that header and no
  golden file.

### Writing the records

A normal run writes nothing. **Only the arena reports have a writer**, a `DISABLED_Write...` case beside their check, and writing
twice changes nothing. `score_inputs.txt`, `presets/` and the classic's arena report have none.

```bash
cd build/macos-debug
bin/MahjongToolsTests --gtest_also_run_disabled_tests --gtest_filter='ArenaRulesGolden*DISABLED_Write*'
```

- **Never written again:** scores, corpus hashes, payments, readers, conditions and match logs. The C++ rules they record are
  deleted, and so are their writers (commit `700b66f` is the last that holds them). The corpus generator, the chooser and the
  positions the checks play do not change either. A change of what these records hold is a change of the rules.
- **Follow the computer player:** the arena reports, written again for a deliberate change of a player.
- **Work on the computer player:** the records did not wait for it. Every record but the arena's is independent of the player
  (stored inputs and logs, a generator and a chooser of the tests' own). The merge of `main` on 2026-12-01, with the shanten table,
  the discard orders as data and the whole-hand plans, kept the arena's too.

### The comparison before the deletion

The scoring was switched on 2026-12-01. Before the C++ scorer was deleted, a temporary test (not committed) ran it, as of commit
`efe9d4c`, beside the scorer of the table in `macos-debug`:

| Comparison | Over | Mismatches |
|------------|------|------------|
| the whole breakdown: won, points, doubles, raw, score, limit hand, each line's kind, tile, points and doubles | 200 000 inputs of the corpus generator (400 batches of 500, seeds 20261201 to 20261600; the first 16 are the stored batches) under each of the 32 rule sets: 6 400 000 scores, 4 486 848 of a winner, 1 468 086 limit hands, 42 105 996 lines | 0 |
| `TotalsOf`: raw and score | 200 000 cases from seed 20261701: points and doubles up to `INT_MAX`, 13 limits from `INT_MIN` to `INT_MAX`, six roundings | 0 |

The payment, the conditions and the readers were switched after it with no temporary comparison: their proof is the records of
`tests/golden/rules/`, equal byte for byte, and the arena's reports against the C++ rules ("Cost").

## What was done

| Stage | Work |
|-------|------|
| 3, the scoring: **done** | the facts, the table and the scorer in `Game/`, the reader in `Rules/`, the classic table, a limit hand read from the breakdown; the C++ scorer is deleted and `TotalsOf` evaluates the table |
| 4, payments, conditions, readers: **done** | the payment and the conditions as formulas of the table with their clamps, `Game/RuleQuestions.*` for the model, the computer player, the marks, the buttons, the rules page and the arena's charts, the preset's name on both end screens, tests per preset; the second copy of the payment in `OwnDrawsValue.cpp` and the argument defaults of `Payments.h` and `ActionButtons.h` are gone |
| 5, the deletion: **done** | the classic values written in `RuleSet.h` are gone and `ClassicRules()` stands for them, as are the argument defaults of the rounding in `Score.h`; the rules page asks the rows for its example sets; the writers of the permanent records are gone; the arena compared with the C++ one again ("Cost") |

- **Hot paths:** `KeepValue` runs for every rated discard, and all 34 kinds under one pair of winds are about a hundred
  evaluations, so the value tiles are asked once per decision or hand, never per rating. The minimum and own-draws callers score
  during play (see "Cost").
- **The scorer keeps the allocation contract of the C++ one** (no more per score): `Context` objects on the stack, the lists of the
  facts with inline room, the shape checks untouched.
- **The second user of facts and formulas:** the discard orders of the computer player written as data (`Game/BotFacts.h`).
  Their context is apart from the rules' facts, and what the rules value reaches it through `Game/RuleQuestions.h`.

## What stays C++

The skeleton ("The line"); moving one of these into data is new work.

- **Shapes and readings:** what a set is, how a hand splits into sets and a pair, which shapes win, which reading counts.
- **The procedure of a hand:** phases, draws, the claim window and its priority, kongs, replacement tiles; the families of lines and
  their order, what is written as a line, the walk over the pairs of seats.
- **The match:** its procedure and settings (`kDefaultLimit`, `kStartingScore`, the hand counts, `kEastRepeatCountsAsHand`).
- **Bounds and clamps** of every number of the rules and every answer of a formula.
- **Names and words:** `ScoreKind`; the rules page's sentences, its lists made from the values, and the end screen's summary
  (points times 2 to the doubles, `Table/ScoreText.cpp`) describe the classic table, so a preset with another structure needs
  words of its own.
- **The computer player:** its heuristics and measured constants, which are no rules.
