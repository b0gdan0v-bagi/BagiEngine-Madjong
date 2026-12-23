# The computer player under riichi

What the computer of `src/Mahjong/Game/` does differently under the draft preset `riichi` (`docs/rules-riichi.md`). Every other preset plays as before, byte for byte.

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

## Nine terminals

Where the abort is listed, a seat with at most `kMaxAbortedOrphanKinds` different terminals and honours calls it (`TurnStep::Abort`, after the win); with more it plays on towards thirteen orphans.

## Not aimed at

All pungs, three suits, the straight and the outside hands are yaku the routes do not know, so such a hand is opened only towards one of the three above. Nor are limit hands other than thirteen orphans, and the hand's value: dora, han and fu are not weighed against speed.
