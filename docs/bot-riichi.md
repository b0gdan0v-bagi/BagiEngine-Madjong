# The computer player under riichi

What the computer of `src/Mahjong/Game/` does differently under the preset `riichi` (`docs/rules-riichi.md`). Every other preset plays as before, byte for byte.

## The gate

`PlaysForYaku(view, profile)` (`Game/HandAim.h`): the knob `LevelProfile::yakuPlay` (on in every level) and rules that both lock a declared hand (`lockedCalling`) and ask a minimum of a win. `hong-kong` asks a minimum and locks nothing, so it does not pass. Outside the gate the same calls run and the same numbers come from the rng. `yakuPlay=0` is the player of before, kept as the arena's comparator: `--focus=normal:yakuPlay=0,normal`.

**One player for all levels.** Behind the gate the choosers read no whole-hand plan, plan search, weights, own-draws value, data order or kong of a waiting hand by points (`ProfileUnderRules`, `Game/ComputerTurn.h`): each was tuned on classic points. Levels 1..8 differ by their skip knobs alone, so the scale of even steps does not hold here; an even scale of its own is later work.

## What a hand is measured towards

`HandAim` answers the distance of a hand and the kinds that bring it nearer, and every chooser, the advice, the coach and the search's candidates ask it. Outside the gate it is `Shanten` and `FixedImprovingTiles`.

- **No meld** (a concealed kong is one): the least of four sets and a pair, seven pairs and thirteen orphans. Seven pairs need seven different kinds, so a four of a kind is one pair. A shape is measured only where the rules let it win (`sevenPairsAnySuits`, the yakuman switch of thirteen orphans). The improving kinds are those of every shape that has the least.
- **An open meld** closes the declaration, so the hand is measured by the routes to a yaku its melds leave, the distance the least of them and the improving kinds those of every route that has it.

## The routes of an open hand

| Route | Open to the hand | Distance |
|-------|------------------|----------|
| Value set | a laid pung or kong of a value tile, or three of one in the hand | four sets and a pair with that set kept |
| | a pair of one with a copy unseen | the rest with one set more, plus one for the third copy |
| All simples | every meld of 2..8 | over the simples held |
| One suit | every meld of one suit or honours (each suit its own route) | over that suit and the honours held |

A hand with no route is `kNoRouteDistance` away: it can win only by a yaku of the moment (the last tile, a kong's loose tile). A route that leaves tiles out is held to at least the tiles it is short of, since the count of `Shanten` supposes a spare tile to start each set from.

- **Claims** follow from the measure: the distance after the claim, counted with the meld it lays, has to be below the one before, or equal for a value pung or kong. So no claim leaves a hand with no route, and a claim from a closed hand, which gives up the declaration, is made only towards a route that is nearer, or a value set at the same distance.
- **Discards** of an open hand keep the route, and a concealed kong that breaks the only one is not made (`RateKong` counts the meld it lays).

## The declaration and the wait

A wait is judged as the discard leaves the hand (`WaitTerms`, `Game/WaitReach.h`): declared only when the seat has declared or the discard declares, and in **furiten** when a tile that completes it is among the seat's discards (the discard under rating too), or a win has gone by. A wait in furiten counts only the tiles whose self-draw wins. The same terms make the advice's numbers, the coach's and the waiting row of the hints.

- **Declaring** asks no `DeclarationPays` (the rows of this preset say a declaration is worth nothing there, yet it is the yaku that lets a closed hand win on a discard): the best listed declaring discard is taken when its wait has an unseen copy and the seat has a draw of its own ahead (`kSeatCount` live tiles). A skip knob still rolls.
- **Which wait:** one with an unseen copy that is not in furiten above any other, then the most copies (`WaitRank`).
- **A claim** is passed by any hand whose wait the rules accept, one on a yaku the routes do not know included, so no claim breaks it.
- **A concealed or added kong** of a hand that waits is made only if the hand, with the kong laid, still waits on a tile with an unseen copy whose win the rules accept (`KongIsNoWorse`, so the advice and the coach say the same). The measure alone does not see it: the routes can call such a hand on another yaku no farther with the kong laid than without.
- **The coach** never says a declaration was for nothing here.
- **The card** says "no yaku" in place of the steps of an open hand with no route (a person's bad claim gets there), and compares
  the kong of a declared hand with the one discard the lock leaves (`RatingBesideKong`).
- **Dora and red fives** are kept as value tiles, among discards that rate the same otherwise.

## Defence

The reading of danger (`Game/DiscardDanger.h`) follows furiten under any profile, so the marks of the table read it too: a kind the declared seat has discarded is safe, and a two-sided way is dead when the seat discarded its other end.

- **Fold** (`GivesUpTheHand`, `Game/ComputerTurn.h`): with an opponent declared, a seat that has not declared and is at least `foldShanten` from a ready hand gives the hand up. It discards the least dangerous tile (then the lower distance, the higher acceptance, the lower keep value), declares nothing, makes no kong and claims nothing but mahjong. A hand that waits, on a yaku the routes do not know too, is at no distance and pushes on. Nine terminals are still called first.
- **Advice and coach:** the card says the computer defends; the coach agrees with any discard of the same danger grade that does not declare.
- `foldShanten=0` never folds, the arena's comparator.

## Nine terminals

Where the abort is listed, a seat with at most `kMaxAbortedOrphanKinds` different terminals and honours calls it (`TurnStep::Abort`, after the win); with more it plays on towards thirteen orphans.

## Not aimed at

All pungs, three suits, the straight and the outside hands are yaku the routes do not know, so such a hand is opened only towards one of the three above. Nor are limit hands other than thirteen orphans, and the hand's value: dora, han and fu are not weighed against speed.

## What it measures

Points a hand under `--rules=riichi`, paired over the same seeds: `BagiMahjongArena` in the Release build with `--seeds=4000 --jobs=0`. A row is what the second player of `--focus` scores over the first one; a plain `normal` folds from a distance of 1, every hand that does not wait.

| `--focus` | `--others` | points a hand | what it shows |
|-----------|------------|---------------|---------------|
| `normal:yakuPlay=0,normal` | `normal:yakuPlay=0` | +903.65 +- 58.08 | the riichi player at a table of the old one |
| `normal:yakuPlay=0,normal` | `normal` | +828.74 +- 56.89 | the old one loses at a table of the new |
| `normal:foldShanten=0,normal` | `normal` | +83.18 +- 44.89 | folding over never folding |
| `normal,normal:foldShanten=2` | `normal` | -15.96 +- 39.38 | pushing a hand one tile off gains nothing clear |
| `normal,normal:foldShanten=3` | `normal` | -69.89 +- 44.30 | pushing two tiles off loses |
| `normal,normal:skipClaimPercent=100` | `normal` | -129.79 +- 42.97 | the claims that keep a yaku earn |
| `normal,normal:skipDeclarationPercent=100` | `normal` | -400.06 +- 36.38 | the declaration earns |
| `3,8` | `normal` | +201.46 +- 52.87 | the skip knobs of a low level still cost points |

`foldShanten=1` against 2 is close, so it was also measured on more seeds (`--first=100000 --seeds=16000`, `--focus=normal:foldShanten=2,normal:foldShanten=1`): +63.06 +- 17.42 at a table that folds from 2 (`--others=normal:foldShanten=2`), +14.18 +- 20.71 at one that folds from 1. Folding from 1 wins fewer hands, gives away fewer and leaves more of them drawn.

**What the arena leaves out.** Each hand is played alone: no honba, no bets carried from an earlier hand, no repeat of the dealer and no places at the end of a match, and the bet of a declared seat in a drawn hand is lost, so the points of a table do not add up to zero. A second winner of a tile is counted as a winner in the arena's main report only (`docs/bot-arena.md`, "Rules").
