# The rules as data: the record

The first slice of the entry `mahjong-scoring-in-data`: research, no switch. The game still scores in C++. This page says what of
the rules is C++ and who reads it, what becomes data and what stays the C++ skeleton of a hand, the candidate formulas and their
proof against that C++, what the engine's computed values give, and the proposed file. It describes the game commit `fb4bbc8`
(engine `f358a4955`); paths are under `src/Mahjong/` unless they say otherwise.

The owner's decisions it starts from: a C++ skeleton of a hand (phases, the claim window, draws) with conditions of legality and
values as programs over a reflected context of the hand's facts, new procedure as C++ modules switched by a preset (2026-11-14);
the current rules of every shipped preset move to data and the C++ that encodes them is deleted, the equality with today's scores is
the proof, and the interpreter's speed is accepted, so no gate depends on generated code (2026-12-01).

## Inventory

### The items

"Value" = already a field of `RuleSet` read from `config/rules/` (with a C++ default in `Game/RuleSet.h`); "C++" = no data today.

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
| Winning shapes: four sets and a pair, seven pairs (one suit or all honours), thirteen orphans | `Game/HandShape.cpp` (`IsWinningShape`, `IsSevenPairs`, `IsThirteenOrphans`, `Decompose`) | C++ | model, shanten, waits, `FindLimitHand` |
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

Every shipped preset is a change of values only; none changes a pattern, a condition or a formula.

| Preset | Changes against the classic | Hash |
|--------|-----------------------------|------|
| `classic` | (every value, the base) | `c54865f1b66b5faf` |
| `no-one-suit` | `doubles.oneSuitWithHonours` 0, `doubles.oneSuitNoHonours` 0 | `697c832cdc19083b` |
| `no-east-factor` | `eastPaymentFactor` 1 | `c544ddf1b66842c0` |
| `no-calling` | `play.callingRequired` false | `43d44c2b963a62c8` |
| `classic-flowers` | `flowers` true (the 144-tile set, so `Bonus`, `OwnBonus` and `RoundBonus` lines occur) | `a976d7f89641ae6c` |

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
| `Game/CLAUDE.md`, `CLAUDE.md`, `Online/CLAUDE.md` | docs that state the behaviour (follow in stage 5) |
| `Rules/RulePresets.cpp` | reads, bounds and applies presets; `flowers` |
| `Table/RulesText.cpp` | puts point, factor, threshold, minimum, rounding and East values into texts; lists doubles above 0 and limit hands that are on; picks text variants by switches |
| `Table/WindMarks.cpp` | `ownWindSet`, `roundWindSet` above 0 |
| `Components/MahjongTableComponent.cpp` | `play` for the buttons' sentences; `WindMarkOf` |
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

The preset's name is **shown on the rules page only** (`rules.match.preset` in `RulesText.cpp`): neither the end screen nor the score
reading names it.

## The line

**Skeleton** = C++ in `Game/` that data cannot change. **Value** = a named number or switch of `RuleSet`, as today. **Formula** =
a program in the rules data over the facts of a hand.

| Item | Becomes | Reason |
|------|---------|--------|
| Phases, draws, the claim window and its priority, kongs, replacement tiles | skeleton | the owner's skeleton; a change is new procedure |
| What a set is, how a hand splits into sets and a pair, which set a claimed tile opens | skeleton (the readings) | shapes and readings are what formulas read |
| Winning shapes, the suit rule of seven pairs included | skeleton | asked in shanten and wait searches that take no rules and allocate nothing; another shape is new code (or a new `RuleSet` switch, left out of the hash at today's value) |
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
| A minimum score to win | the value `play.minimumScore` as today; the formula `minimumMet` may count doubles instead (tested) |
| The limit | the setting `limit` as today; the `cap` formula and a limit row's `score` |
| Which special hands count and for how much | the switches `limitHands.*`; a limit row's `score` (`min(300, total.cap)`, tested); a hand counted as doubles instead is an added row in a family of doubles (tested; `Table/ScoreText.cpp` then needs to stop reading "limit" from the kind) |
| How payments go | the payment formula: losers do not settle among themselves, or the seat that gave the winning tile pays for all (both tested) |

Before the switch: `NotWinningValue` and `WinPayoff` stop being a second copy by evaluating the payment formula over the three
possible winners (the average equals today's integers, tested), and `IsValueTile`, `WindMarkOf`, `DeclarationPays` and
`KeepsItsWait` become questions to the rows (tested): a tile is a value tile when the set-doubles rows give an open pung of it a
double; a declaration pays when the seat may not win undeclared or the `CallingFirstHand` row gives a double.

## The facts and the formulas

### Levels

A formula reads fields of objects at named levels. Each scope declares only its own levels, so a formula that reads a level its
scope has not is a load error ("unknown level"), never a null read.

| Level | Fields | Declared in |
|-------|--------|-------------|
| `rules` | the reflected `RuleSet` (`rules.points.win`, `rules.doubles.*`, `rules.limitHands.*`, `rules.play.*`, `rules.rounding`, `rules.obviousCopies`, ...) | every scope |
| `hand` | `won`, `source`, `loose`, `lastLiveTile`, `winning` (a tile), `seatWindTile`, `roundWindTile`, `seatWindNumber`, `roundWindNumber`, `callingDeclared`, `callingAtDiscardCount`, `onlyWinningTile`, `visibleWinningCopies`, `suits` (how many), `honours`, `sevenPairs`, `thirteenOrphans`, `held` (tiles, melds included), `readings` (list of readings, for limit rows) | line and limit scopes |
| `lines` | `points`: the sum of the point lines written before this row | line scopes |
| `set` | `kind`, `concealed`, `first` (a tile) | set rows |
| `tile` | the pair or the bonus tile | pair and bonus rows |
| `reading` | `sets`, `pair` (a tile), `complete` (four sets and a pair) | shape rows |
| `total` | `points`, `doubles`, `limit`, `raw`, `cap` | totals, limit rows |
| `pay` | `payerScore`, `payeeScore`, `payerEast`, `payeeEast`, `payerWins`, `payeeWins`, `payerGaveWin`, `selfDraw` | payment |
| `call` | `callingDeclared`, `source` | may-win |
| `scored` | `points`, `doubles`, `score` of the win asked about | the minimum |
| `claim` | `fromPrevious` | chow, robbing |

A tile is `valid`, `notation` (a text, `'Rd'`), `suit`, `rank`, `suited`, `simple`, `terminal`, `honour`, `wind`, `dragon`,
`green`, `bonusNumber` (-1 for no bonus tile).

**No peeking:** every fact of a hand comes from a `ScoreInput`, which holds one seat's own hand, the public result and a count of
copies lying open; a computer player builds it from its `TableView` as `OwnDraws` does today. No level holds a model. `pay` takes
the four scores, which exist at a settlement; the computer player feeds it typical scores, as today.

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

### The proof

A temporary test (`ScoreFormulaProbeTest` with the facts types and an interpreted scorer; not committed) compiled these formulas
with `CompileValue<T>` and compared them with the C++, in `macos-debug`. The readings stayed the C++ ones; the C++ score of one
reading was exported for the run.

| Comparison | Over | Mismatches |
|------------|------|------------|
| every reading: kind, tile, points, doubles of each line in order, points, doubles, raw, score; and `ScoreSeat` with the limit hand | 98 853 inputs, each under its own rules, the five shipped presets, a rule set with every number moved and one with every limit hand off: 790 824 inputs scored, 845 552 readings, 3 991 653 lines | 0 |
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

What each item needs from the computed values (`engine/src/Modules/BECore/Values/`). **No gap blocks stage 3 or 4.**

| Need | Expressible? |
|------|--------------|
| numbers, switches, enum comparisons, a parameter inside a nested struct | yes (`rules.points.win`, `hand.source == RobbedKong`) |
| loops over sets, tiles and readings, nested, reading the outer variable | yes (`count`, `all`, `any`); the longest formula is 414 bytes of 4 096, the longest program 85 instructions, the most registers 12 of 32 |
| naming a tile | yes: a `PoolString` fact against a literal (`== 'Rd'`) |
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

Drafted engine entries (both wait for nothing here and nothing waits for them):

1. `data-values-named-values`: "Computed values: a formula cannot name a value, so data repeats subexpressions". Where:
   `engine/src/Modules/BECore/Values/Programs/` (`ExprParser`, `ExprChecker`, `ProgramCompiler`), `ValueLinkScope`. What is
   missing: a named formula of a document (or a `let` in a formula) that others read, computed once per evaluation and type checked
   against the same declaration; a rules table repeats `min(total.raw, total.cap)` and the pung's product. How to check: a document
   with a value used twice computes the same bits as the repeated text, a cycle and an unknown name are load errors. Stage 3 or 4
   waits: no.
2. `data-values-power-saturate`: "Computed values: no power, shift or saturating integer arithmetic". Where: `Opcode.h`
   (`BE_PROGRAM_ROWS`), `Kernels.h`, `ExprFunctions.h`. What is missing: `shl` or `pow` for integers and saturating `+ *`;
   `points x 2^doubles` is a 32-entry `at` table over `int64`. How to check: `ProgramInterpreterTest` rows against C++ at the
   limits of the types, in the interpreter and the generated code. Stage 3 or 4 waits: no.

## The data format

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
    <totals raw="..." cap="..." score="..." />
    <payment amount="..." />
    <win may="..." minimumAsked="..." minimumMet="..." />
    <claim chow="..." robKong="..." />
  </table>
</rules>
```

- **Groups** are the families of lines, a fixed set in a fixed order; the group's name decides the scope (the levels a formula may
  read) and whether only a winner has it. A row: `kind`, `when` (absent: always), `points`, `doubles` (absent: 0), `tile`
  (`set`, `tile`, `pair`, `winning`; absent: none). **Row order is line order inside a group and priority among the limits.**
- **Override:** a preset with a `base` lists only the rows it changes, by group and kind; an attribute it names replaces the
  base's, `off="true"` removes the row, a new row goes to the end of its group or before `before="Kind"`; a single formula
  (`totals`, `payment`, `win`, `claim`) is replaced per attribute. The shipped variants need none of this: they change values.
- **`--rules=<file>`** keeps working: the same reader over the shipped bases, compiled when the file is read.
- **Load errors**, naming preset, row and column: an unknown group, attribute or kind; a kind twice in a group; a limit kind in a
  line group or the reverse (until `ScoreText` stops reading it from the kind); a formula the compiler refuses; a missing single
  formula or a base chain with no table; a table that could write more lines than `kViewMaxScoreLines` (the bound of the room's
  view stays where it is; the loader holds the data to it).

### How `Game/` receives it

`Game/` gets a plain `ScoreTable` (kinds and `Value<bool>` / `Value<int32_t>`), the facts types and their declarations; `Rules/`
reads the XML and compiles the texts. `MahjongSettings::rules` stays a `RuleSet`, the values as today, plus a member that is not
reflected, `const ScoreTable*`: tables are immutable, shared when their text is the same and live as long as the process (as
programs do), so rules stay cheap to copy and the table travels with them into views, sampled worlds and the log's settings.
`IsPlayable` refuses rules without a table. The skeleton clamps what formulas answer: a line's points and doubles to bounds the
sum proves, `score` to `0..LimitCap`, a net payment between two seats to `kMaxLimit * kMaxEastPaymentFactor`, which keeps the
`static_assert` of `Match.cpp`.

**Default-constructed settings** once the C++ defaults are deleted. Today 207 lines in 69 test files (and the game's settings, the
log reader, the practice, the room's mirror, two arena calls) default-construct `MahjongSettings`, and 65 lines in 11 test files a
`RuleSet`, all meaning the classic. Recommended: they still do, through one `ClassicRules()` declared in `Game/` and defined in
`Rules/` (read from the compiled-in text at the first call, no `CoreManager`); **the reader itself starts from an explicitly empty
rule set**, never from a default one, or reading the classic would ask for the classic. If the shipped file does not read, the
default has no table and no match starts. The other choice, a default that is empty and unplayable, changes some 270 test lines for
no gain in behaviour. The defaults in arguments (`PlayRules{}` in `ActionButtons.h`, the East factor in `Payments.h`, the rounding
in `Score.h`) go away.

**The rules page** keeps reading the values (`rules.points.win`, the switches). Its sentences describe the classic structure: a
preset that overrides a formula needs words of its own, which a test per shipped preset should hold it to.

### The hash

`RulesHash` stays the walk over the names and values of `RuleSet`, then, **only when the table is not the one the shipped hashes
were made with** (its canonical text against a digest pinned in C++), mixes in that text: group, kind, tile and the printed form of
each formula in row order, then the single formulas. So the five shipped hashes above stay, a comment or a changed layout moves
nothing, a changed formula or row order is another identity, and an edit of the classic table moves every hash, which the pinning
test refuses, as a changed value does today. The digest is an identity, not a rule. **No change of the log, save or wire format**: they
carry the name and the hash; a log older than the preset member reads as the classic. No owner question comes out of this.
