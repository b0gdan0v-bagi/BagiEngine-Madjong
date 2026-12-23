# The bot arena

`BagiMahjongArena` is a command-line program that plays many hands of the computer players with no window and prints a table with
confidence intervals. It is the ruler for every change of a computer player (a level, a knob of `LevelProfile`, a stronger level, a
coach): "is it better, and by how much" is answered by a number with an interval, not by a feeling.

The charts of many decisions (when a claim gains points over passing, by class) are a program of their own: `docs/charts-claims.md`, and for the own-turn discard `docs/charts-discards.md`.

## What it is for

`ComputerStrengthTest` plays 240 hands, and a few hundred hands are what a gtest can afford in Debug. The noise of such a count is
large: the arena reads about 16 points a hand of half-width (the 95 percent interval) for Normal against three random seats on those
60 seeds, and about 4.7 on 1000 seeds, while the effects a lever of a computer player has are +1 to +4 points a hand (the Hard-lever
measurements of the entry `mahjong-computer-difficulty`: an oracle that sees the hidden hands or the declared waits gains only
about that much against three Normal seats; the oracle ladder of `bot-search.md` measured it again with the arena's own oracle
players: +2.9 points a hand for the defence oracle, +4.5 for the acceptance oracle, +3.7 to +4.9 for exact hands in an 8-world
search, over the same walls; `oracle-whole`, which knows its own draws, is a loose bound at +43 and +93, no limit of an honest
player). A Release build plays 1000 seeds (4000 hands for a focus player) in about 4 seconds, and the paired rows
(below) make a difference of a few points visible.

The program only measures. It reads `src/Mahjong/Game/` and changes nothing there; the numbers of a level are the owner's decision.

## Build and run

```bash
export PATH="$PWD/engine/.venv/bin:$PATH"          # the reflection generator needs jinja2
cmake --preset macos-release
cmake --build --preset macos-release --target BagiMahjongArena
build/macos-release/bin/BagiMahjongArena --help
```

Each preset builds into its own `build/<preset>/bin/`, so the Release arena and the Debug `MahjongTests` live side by side. Run the arena in Release: a Debug
build is much slower. The program is not part of `ctest`; the library it is made of (`src/Mahjong/Arena/`) is tested by
`ArenaPlayerTest`, `ArenaProfileFileTest`, `ArenaProfileEqualityTest`, `ArenaRunTest`, `ArenaStatsTest`, `ArenaReportJsonTest`, `ArenaTableTest`, `ArenaCliTest`, `ArenaCliTraceTest`, `ArenaOracleTest`, `ArenaMatrixTest`, the `ArenaRuleEffects*Test` files, the `ArenaCharts*Test` files, `ArenaPlanClassesTest`, `ArenaPlanStudyTest`, `ArenaPlanFailuresTest`, `ArenaNetSearchTest` and, for the log mode, `ArenaLogsTest`, `ArenaLogsReportTest` and `ArenaTesterTest` in `MahjongToolsTests`.

The weights of the weighted player are tuned by self-play with `python3 tools/mahjong_tune.py train`, which drives this program through `--json` (the method, its budget and the pilot: `docs/bot-weights.md`), and `judge` plays the three judged calls of the final weights once (the verdict of the old rule, "not stronger than Normal", is in "The judged run (stage 4)" there; read by points a hand, the owner's criterion since 2026-12-01, they pass and are level 7: "By points a hand" there, and `docs/bot-search.md`, "Level 7: level 6 with the self-play weights").

A run that takes hours is not held open in a console: it is a task of the engine's arena runner, which plays this program in the background, can pause and resume it and keeps the register of the played seeds (`docs/arena-lab.md`).

Commands (`A` is `build/macos-release/bin/BagiMahjongArena`; every run prints the same bytes twice, `--time` apart):

```bash
A --focus=normal --others=random --first=4000 --seeds=1000         # one player against three random seats
A --focus=easy --others=normal --seeds=1000                        # head to head: easy against three normal seats
A --focus=normal,easy --others=random --seeds=1000                 # several players on the same walls, with the paired rows
A --focus=normal,normal:skipClaimPercent=20 --others=normal        # a profile with knobs against the plain Normal
A --focus=normal,normal@config/bots/MahjongBotNormal.xml --others=normal   # a profile file ("A bot profile in data")
A --focus=normal --seeds=100 --time                                # add the time per decision
A --focus=normal,normal:searchWorlds=8 --others=normal --seeds=1000 --jobs=0   # all the cores, the same bytes as --jobs=1
A --focus=normal,normal:weighted=1 --others=normal --seeds=20 --json   # the report as one JSON document
A --table-stats --first=4000 --seeds=1000 --jobs=14                # the table constants of the own-draws value (below)
A --focus=normal --others=normal --seeds=1000 --rules=no-calling   # the same walls under a house variant ("Rules")
A --compare-rules=no-calling --seeds=20000 --jobs=0                # what a rule changes ("What a rule changes")
A --matrix=classic,no-calling --focus=normal,easy --others=normal  # rules x player ("The matrix: rules x players")
A --plan-study --focus=normal,normal:handPlan=1 --others=normal    # per hand class ("The study of the whole-hand plans")
A --plan-failures --focus=7 --others=normal --seeds=20000 --jobs=0  # where the plan hands end ("Where the plan hands end")
A --focus=7,7:planLeaveFrom=6,planLeaveAbove=2 --others=normal --first=4000 --seeds=1000 --jobs=0   # a knob part goes on the player before it
A --focus=7,7:planDecideGap=2 --others=normal --first=4000 --seeds=1000 --jobs=0   # the plan decided once ("Where the plan hands end")
A --matrix=classic,no-one-suit --focus=normal,7,7:planWorthMin=0 --others=normal --first=4000 --seeds=1000 --jobs=0   # a level that reads the rules, and as it was
```

**The numbers 1..8 are the levels of the even steps** (`docs/bot-levels.md`) in every command, and the commands of the records of this page and of `docs/bot-search.md` that were typed before them (the examples above that say `7`, the records of the plan study, the weights, the search) played the levels as they were then: to repeat one, type `old1` .. `old7` where it says 1..7 (`docs/bot-search.md`, at the top, has the table). `normal` is Normal as before, `8:classicNet=0` too.

Options: `--focus=LIST` (default `normal`), `--others=SPEC` (default `random`), `--rules=NAME|FILE` (default `classic`: "Rules"), `--compare-rules=NAME|FILE` ("What a rule changes"), `--matrix=LIST` ("The matrix: rules x players"), `--plan-study` and `--classes-at=K` ("The study of the whole-hand plans"), `--plan-failures` ("Where the plan hands end"), `--first=N` (default 4000), `--seeds=COUNT` (default 250: 1000
hands per focus player; at most `kMaxSeeds` = 1 000 000, and seeds times focus players at most as many, since each keeps a result per seed), `--jobs=N` (default 1; see below), `--time`, `--json`, `--table-stats`, `--trace=FILE` (every mode; "A trace of a run"), `--logs=PATH`, `--check`, `--differences=N` (these three: "Logs of real games"), `--help`. A value is written `--name=value` (`--seeds 3` is `needs a value`), the first of a repeated option wins, an argument far from every option name is ignored without a word (`--verbose`, `normal`, `-seeds=3`) and a misspelt option is an error (`--seed=3`). `--json` prints the report as one JSON document and a newline instead of the text (the numbers of the text with six decimals; the schema is in `ArenaReportJson.h`, with `--compare-rules` in `ArenaRuleEffectsReport.h`, with `--matrix` in `ArenaMatrixReport.h`; not with `--time`, `--logs`, `--check`, `--differences`, `--table-stats`). Exit code 0 is done, 1 is an action the rules refused (a defect: the seed and the seat are
printed), a path of `--logs` that cannot be read or a file of `--trace` that cannot be written (the report is still printed), 2 is a bad argument (printed with the usage).

**Threads.** `--jobs=N` is N threads in all (1 to 256; `--jobs=0` is one thread per core, the hardware concurrency). The seeds come first: a seed is played whole by
one thread (all focus players, all four rotations) into a result slot of its own, and the slots are merged in seed order, so the report is the
same bytes at any N (only the `--time` table differs between runs, as always). When there are fewer seeds than N, each seed thread also owns
`N / seeds` threads (the integer division) that play the worlds of a search decision (`WorldThreads`), so the total never exceeds N and a
one-seed job uses all the cores; the worlds are summed in world order, so the answer is the same bytes too. `--time` prints the mean and the slowest decision of each player (`slowest us`) and is the wall time of a
decision: with the worlds level it is lower than the work in it, and the table sums the threads' microseconds, so it is not the wall time of the run. A hand the rules refuse stops the run, and the error printed is that of the lowest seed that
failed, whatever N is. The default stays 1. A search player (`searchWorlds`) plays hundreds of Normal decisions for each of its own, so use
`--jobs` for those runs; for the players without a search (`normal` and `easy`), on 14 cores in Debug, `--seeds=150` of two focus
players against `--others=normal` takes 2.8 s instead of 21 s (against `--others=random`: 2.5 s instead of 9.7 s). Time a decision at `--jobs=1`: the `--time` table sums the microseconds of all the threads, which
over-counts when the threads contend (shared cores, efficiency cores), so the time of a decision is not read from a `--jobs=14`
run (`docs/bot-search.md`, "Speed").

A player is `random`, a level `1` .. `8` (the scale of even steps, `docs/bot-levels.md`), `normal` (the pinned Normal, which is no level of the scale), `easy` and `old1` .. `old7` (the profiles before the scale: `easy` is `old1`, `old5` is Normal), or a level with knobs of `LevelProfile`, `<level>:<knob>=<value>,...` (the knobs are
`skipAcceptancePercent`, `skipDeclarationPercent`, `skipClaimPercent` (0..100), `takeValueClaimsAtEqualShanten` (0 or 1, on in Normal: a pung or kong of a value tile is taken at an equal shanten), `waitingKongByPoints` (0 or 1, on in Normal: a waiting hand weighs a kong that keeps its wait by points, `ComputerClaim.h`), `waitsReachMinimum` (0 or 1, on in every level: a wait counts only the tiles whose win the rules accept, so a hand under a minimum of fan does not keep a wait that never wins; inert where no minimum is asked, 0 is the player of before: `docs/rules-hong-kong.md`), `yakuPlay` (0 or 1, on in every level: under `riichi` the seat plays for a yaku, `docs/bot-riichi.md`; inert under other rules, 0 is the player of before), `foldShanten` (0..14, 1 in every level: how far from a ready hand a seat that plays for a yaku gives way to a declaration, 0 = never; inert under other rules: `docs/bot-riichi.md`, "Defence") and `readDanger` (0 or 1: the danger tie-break against declared opponents, `DiscardDanger.h`; the own-draws knobs, `ownDrawsDepth`, `ownDrawsPickWait`, `ownDrawsDiscardWins`, `ownDrawsClaimDepth` and `ownDrawsDeclareDepth`, are rated in `docs/own-draws-ev.md`), the twelve of the weighted player (`weighted` 0 or 1, the ten weights `wShanten`, `wAcceptance`, `wKeep`, `wSafe`, `wClaimRank`, `wClaimValue`, `wClaimMargin`, `wClaimWall`, `wValueDiscard` and `wValueClaim`, each 0..65535, and `weightedValueDepth`, 0..`kOwnDrawsMaxDepth`: the horizon of the two value weights, read only when one is above 0; their defaults play as Normal: `docs/bot-weights.md`), `handPlan` (0..3: a whole-hand plan, 0 the fastest win, 1 one suit, 2 pungs, 3 a concealed hand) and `planFromDiscard` (0..24: the seat plays without the plan until it has made this many discards) and `planByHand` (0 or 1: the plan plays only while the own tiles suit the one-suit plan, as level 6 does; all three: `docs/bot-search.md`, "Whole-hand plans: the study") and `planMemory` (0 or 1: with `planByHand`, the seat reads its dealt hand once and keeps the answer for the hand, off in every level: `docs/bot-search.md`, "The chooser with the memory of the deal") and `planLeaveFrom` (0..24, 0 = never) with `planLeaveAbove` (0..6: from that many own discards on, the plan is off while its plan shanten is above this, a leave of a far plan; off in every level: `docs/bot-search.md`, "The leave probe (stage 2)") and `planDecideGap` (0..8, 0 = off: the seat decides once, at the first decision where its plan is active, and refuses the plan for the hand when the plan's shanten is this many steps or more behind the whole hand's) with `planDecideFrom` (0..24, 0 = off: it refuses when that decision comes after this many own discards; both set, either one refuses; a refused hand plays as the same profile with no plan, so it is the comparator's hand; unused with `planMemory`; on in level 8, off in 1..7: `docs/bot-search.md`, "Decide once (stage 3)" and "Level 8: level 7 that decides once"; the four knobs of the leave and the decision read the one-suit plan's shanten, so they are meant for `handPlan=1`) and `planDecideUnlessLifted` (0 or 1, on in level 8: neither decide knob is read under rules where the one-suit line is what lifts the typical hand to the minimum, as under `hong-kong`, so `8:planDecideUnlessLifted=0` is level 8 as it was before the rules were asked: `docs/rule-effects.md`, "Level 8 below level 7 under `hong-kong`") and `planWorthMin` (0..10000 permille, 0 = off: with it above 0 the plan plays only under rules where a one-suit hand pays at least this share of what its twin without the line pays, asked once per rules; levels 6..8 carry it, so `7:planWorthMin=0` is level 7 as it was before the rules were asked: `docs/rule-effects.md`, "Levels 6 and 7 read the rules") and `classicNet` (0 or 1, on in level 8 alone: under the classic rules the shipped network answers and no other knob is read, so a player with it on has to be level 8 as it stands: a knob or a profile file over `8` needs `classicNet=0` with it, and no other level takes `classicNet=1`: `docs/bot-net.md`, "Level 8 in the game") and the three knobs of
the search player, `searchWorlds` (0..4096, 0 = no search), `searchCandidates` (0..12, default 4) and `searchMargin` (0..100 tenths of a standard
error), see `CLAUDE.md`, "Computer player"; the level's profile is the start and the knobs are set on it). A search seat is slow: one decision
plays `searchWorlds` x candidates whole hands, so `normal:searchWorlds=2,searchCandidates=3` takes about 49 s on 20 seeds in Debug (one thread). A level with a profile file over it is `<level>@<path>.xml` ("A bot profile in data"). A trained network is `net:<path>` (`docs/bot-net.md`). In `--focus` a part with an `=`, no `:` and no `@` goes on the knobs of the player before it,
so `normal,easy:skipClaimPercent=20,skipDeclarationPercent=10` is two players. (Hard was removed on the owner's decision and stays removed: the search player of
`mahjong-bot-search` did not beat Normal, so it is only these knobs; no level of the scale uses them. Its measurements, its budget and the verdict are in
`docs/bot-search.md`.) `random` is the "seek win" seat of `ComputerStrengthTest` (wins when it can, declares when it can, builds a set
when it can, else any legal action).

The five knobs of the plan search (`ComputerPlanSearch.h`, off in every level) stand beside those of the search player: `planSearchWorlds`
(0..4096, 0 = no plan search) adds that many worlds at each decision it thinks at and plays every plan the seat can still reach in each
(speed, one suit and, with `planSearchPungs` 0 or 1, pungs); `planSearchDealWorlds` (0..4096, 0 = the same) is the budget of the first such
decision of a hand; `planSearchFade` (0..100) is the percent of weight earlier rollouts lose at a later such decision while the melds, kongs,
declarations and the one-suit target are the same, and `planSearchKeepChanged` (0..100, 0 = dropped) what they keep when one of those
changed. `searchMargin` is the margin by which a plan has to beat speed. With `planSearchWorlds` above 0 the search chooses the plan, so
`handPlan`, the other plan knobs but `planWorthMin` and `searchWorlds` are not read: `normal:planSearchWorlds=16,searchMargin=10`.
An oracle takes no `planSearch*` knob; `--plan-failures`, and `--plan-study` with `--classes-at` above 0, refuse a player with
`planSearchWorlds` above 0, since its plan is chosen by rollouts and cannot be read from the view. Both modes refuse a player with
`classicNet` on at any `--classes-at`: the network plays by no knob.

## Rules

`--rules=<name|file>` plays every hand under a rule preset (`src/Mahjong/Rules/CLAUDE.md`), in the table of players, in
`--table-stats` and, as the first of the two rules, in `--compare-rules` (`--matrix` has its rules in its own list). The value is the name of a shipped preset (`classic`, `no-one-suit`, `no-east-factor`, `no-calling`, `classic-flowers`, `hong-kong`) or the path of
a preset file ending in `.xml`; `--help` lists the shipped names. Rules other than the classic add a line `rules: <name> (hash ...)`
under the header of the text and a member `rules` (`{"hash":...,"name":...}`) to the JSON; without the option, and with `classic`,
the bytes are those of a run that knows no presets. `--logs` refuses it: a log carries its own rules.

A preset of your own is a file that names itself, a shipped base and only what it changes, tried with no build:

```xml
<rules name="rich-dragons" base="classic">
  <doubles dragonSet="2" />
</rules>
```

`config/rules/MahjongRulesClassic.xml` lists every value there is. The file is refused (exit 2, naming the value and the reason) when
it holds an unknown key, a bad value or one name twice in an element, names an unknown base, gives the name of a shipped preset to
other values, or describes rules no match can start with.

Under rules with several winners of one tile (`allRonWin`) the table of players and its JSON count every one of them: each has
its win, score and score lines, and none of them has lost the hand. `--table-stats` and `--compare-rules` count the first winner
alone. A hand is played alone, so no honba and no carried bets, and a bet put down in a drawn hand is gone from the points.

The numbers of this document are the classic's, and so are the constants of the own-draws value, which the players use under any
preset.

## What a rule changes

`--compare-rules=<name|file>` (the values of `--rules`) compares two rule sets with the same players at the table: the one player of
`--focus` (default `normal`; exactly one) sits on all four seats and plays every seed under the rules of `--rules` (A, default
`classic`) and under these (B). Four equal seats make the four rotations of a seed one game, so a seed is **one hand** under each of
the rules: give more `--seeds` than for the table of players. It goes with `--first`, `--seeds`, `--jobs`, `--json` and `--trace`
and refuses `--others`, `--time`, `--logs`, `--check`, `--differences` and `--table-stats`.

```bash
A --compare-rules=no-calling --seeds=20000 --jobs=0
A --rules=no-one-suit --compare-rules=no-east-factor --focus=easy --seeds=4000 --json
```

**Paired or unpaired**, as the header says. When both rules take the same tiles and cut the wall the same way (all shipped presets but `classic-flowers` and `hong-kong`, which have flowers, and `riichi`, whose wall has `doraWall`) a
seed's two hands share a wall: `B - A` is the mean of the per-seed differences with the interval of those, as a paired row. The
winning score and the losing seat score have no value in a drawn hand and are compared over the seeds with a value under both, so
such a `B - A` need not be the `B` column minus the `A` column. Rules that take other tiles (those with flowers against those
without) or cut the wall elsewhere (those with `doraWall`, `riichi`, against those without) play other walls: `B - A` is the difference of the two means and its half-width `sqrt(hA^2 + hB^2)`.

**The hands.** Compared: drawn %; discards per hand (how long a hand is); declared % (the seats that declared the calling hand); the
winning score; points moved per hand (what the seats that gained points gained together, 0 in a drawn hand, except under rules with tenpai payments or nagashi: `src/Mahjong/Rules/CLAUDE.md`, "The end of a hand"); the losing seat score
(the mean score of the three seats that did not win a won hand). Shown for each rules without a difference: the self-draw share of
the wins; the spread of the winning score (standard deviation, nearest-rank median and 90th percentile, maximum); the standard
deviation of a seat's change of points over all seat-hands.

**The score lines**, one table for the winners and one for the seats that did not win a won hand (counted per seat-hand). A row is a
kind of line; several lines of one kind in a hand (a pung per set) count once.

| Column | Meaning |
|--------|---------|
| `%` | the won hands (or the losing seat-hands) that hold the line |
| `points`, `doubles` | what the line gives, the mean over the hands that hold it |
| `added` | the mean of the seat's score minus the score of **the same reading** without the line, under the limit and rounding of the rules. The hand is not scored again, so another reading is not looked for; a hand far past the limit adds 0; the lines of a hand do not add up to its score. A limit hand has no added score: `- (n)` is its mean score |
| `B - A per 100 hands` | winners only: the hands whose winner holds the line, per 100 hands of all, drawn ones too |

A line held under neither rules has no row. **A line worth nothing under the rules is not written** (`Game/CLAUDE.md`, "Scoring"), so
a double a preset switches off reads as 0 % although hands of that shape are still won. The player is the same program under both: it
reads the rules from its view, and its measured constants stay the classic's ("Rules").

What the shipped presets measure at: `docs/rule-effects.md` (`hong-kong`, with its minimum of fan: `docs/rules-hong-kong.md`).

## The matrix: rules x players

`--matrix=<name|file>,...` (the values of `--rules`, a name once) asks how players stand under several rule sets. It runs the table of
players once under each rules of the list, over the same seeds, with the players of `--focus` (at least two; the first is the
baseline, `[1]`) against `--others`. Every row is therefore exactly the run of `--rules=<that one>`. It goes with `--focus`,
`--others`, `--first`, `--seeds`, `--jobs`, `--json` and `--trace` and refuses `--rules`, `--compare-rules`, `--time`, `--logs`,
`--check`, `--differences` and `--table-stats`. The rules times the seeds times the focus players are bounded like the seeds.

```bash
A --matrix=classic,no-calling --focus=normal,easy --others=normal --seeds=1000 --jobs=0
A --matrix=classic,no-one-suit,my-rules.xml --focus=normal,normal:weighted=1 --others=normal --seeds=1000 --json
```

The text numbers the players (a spec is long) and prints the rules with their hashes, then:

| Table | Cells |
|-------|-------|
| `[1] under each rules` | the baseline's own points a hand and wins % |
| `points/hand, paired difference against [1]` | rules x player: the paired row of "How to read the interval" |
| `wins %, paired difference against [1]` | the same for the wins |

**A cell is read within its row.** The two players of a cell met the same walls under the same rules; the rows are not paired with
each other here (what a rule changes: `--compare-rules`), and every cell is one more try for "one `significant` row among twenty".
When the baseline is also the `--others` player, its four rotations of a seed are one game, so it reads 0 points a hand by
construction and a difference against it is the other player's own result.

`--json` prints `bagi-arena-matrix`: a row per rules, each holding the whole `bagi-arena-report` document of that run (the text
shows two of its numbers; the rest, such as the paired `gaveWinPercent`, is in the document).

## The study of the whole-hand plans

`--plan-study` asks on which hands a player of `--focus` does better than the first one. The focus players play the same seeds on
every seat against `--others`, and their paired differences are read per class of the focus seat's hand; the plans, the classes, the
statistics and the rule that judges them are in `docs/bot-search.md`, "Whole-hand plans: the study". `--classes-at=K` (0..24,
default 0) is the hand the classes read: 0 the dealt hand, else the seat's hand right after its discard K. Above 0 every focus player
has to be the first one apart from the plan knobs (`handPlan`, `planFromDiscard`, `planByHand`, `planMemory`, `planLeaveFrom`, `planLeaveAbove`, `planDecideGap`, `planDecideFrom`, `planDecideUnlessLifted`, `planWorthMin`), and a player with a plan starts it at K or later, so a hand is
in the same class for every player; a hand that ends before that discard is in no class and is counted in the header. The mode takes
at least two focus players, no `random`, no oracle and no network. It goes with `--focus`, `--others`, `--rules`, `--first`, `--seeds`,
`--jobs` (threads of whole seeds) and `--trace` and refuses `--time`, `--json`, `--logs`, `--check`, `--differences`,
`--table-stats`, `--compare-rules` and `--matrix`.

```bash
A --plan-study --focus=normal,normal:handPlan=1,normal:handPlan=2 --others=normal --seeds=1000 --jobs=0
A --plan-study --classes-at=3 --focus=normal,normal:handPlan=1,planFromDiscard=3 --others=normal --seeds=1000 --jobs=0
```

The text numbers the players and gives each one after `[1]` a block: the row `all`, then a row per class of every table.

| Column | Meaning |
|--------|---------|
| `table`, `class` | how the hands are cut and which part the row is |
| `hands`, `seeds` | the hands of the class (a hand is a seed and a seat of the focus player) and the seeds they come from |
| `[1] wins %`, `[1] points` | what the first player did on them, wins in percent and points a hand |
| `points/hand`, `wins %` | this player minus `[1]` on the same hands, with the interval clustered by seed |
| the mark beside each | `significant` (the interval excludes 0) or `few` (too few hands or seeds: never significant) |

A class without a hand is blank. The study prints a row per class, so read it with "How to read the interval": among that many rows
some are `significant` by chance, and only the rule of the page judges a plan.

## Where the plan hands end

`--plan-failures` follows one plan player of `--focus` (a level with the one-suit plan, such as `7` or `6`, without `planMemory` and without a decide knob, whose refused hand the view alone does not show, so level 8 is refused; not `random`, not an oracle, not a network) through the seeds on every seat against `--others`, once as it is and once as its comparator: the same
weights with the plan knobs cleared (`handPlan`, `planFromDiscard`, `planByHand`, `planMemory`, `planLeaveFrom`, `planLeaveAbove`, `planDecideGap`, `planDecideFrom`, `planDecideUnlessLifted`, `planWorthMin`), played by the tool on the same wall. A **plan hand** is a hand in which
the plan was active at some own decision of the seat (`ActiveHandPlan`; under rules that the gate of `planWorthMin` finds not worth the plan, no hand is one); a hand where it never was plays as its comparator, and the header counts the ones that do not (expected 0). The mode
takes `--focus`, `--others`, `--rules`, `--first`, `--seeds`, `--jobs` (threads of whole seeds) and `--trace` and refuses the same options as `--plan-study`, `--plan-study` and
`--classes-at` too; the report is text only. Its five parts (the definitions, the bins, the ceiling rule and the threshold are in `docs/bot-search.md`, "Where the plan hands end"):

1. how the plan hands end (won one-suit, won other, lost on its own discard, lost otherwise, drawn), per end and for the plan hands and all hands together: points of the plan run and of the comparator, the paired difference, and the plan run's end by the comparator's;
2. the state at the first active decision (discards, plan shanten, plan minus whole shanten, honours, suit + honours, in fixed bins): the paired difference, the shares of the ends and the differences of wins and of gave-the-win;
3. the course by discards made and group (won, lost, drawn), the turns the plan switched off and on, and the legal claims it refused;
4. the ceilings: what a change that makes a set of plan hands play as the comparator could win, in points a hand over all hands (an upper estimate, since later play changes): the grid of leaving a far plan, turning on late, the danger of the seat's own discard, the refused claims. The part's last line holds the largest ceiling against the entry's threshold and names its row (of equal ones the first in the report's order).
5. the first active decision two features at a time (plan minus whole x discards, x honours, x suit + honours; discards x honours; the bins of part 2), and the plan hands two or more shanten above the whole hand cut by each exception candidate (`honours >= 5`, `>= 6`, `suit + honours >= 11`, `>= 12`) with the verdict of the criterion of `docs/bot-search.md`, "Decide once (stage 3)".

```bash
A --plan-failures --focus=7 --others=normal --first=4000 --seeds=60000 --jobs=0
```

Cells follow the marks of the plan study (`significant`, `few`); a cell without a hand is blank.

## A trace of a run

`--trace=FILE` writes a Chrome trace (Perfetto, `engine/tools/perf/trace_summary.py`) of the whole run, in every mode; the report on
stdout is the same as without it. The file is relative to the working folder and its folder must exist. The zones are compiled only
into a profiler build; any other writes a file without them and says so on stderr.

```bash
cmake --preset macos-profile
cmake --build --preset macos-profile --target BagiMahjongArena
build/macos-profile/bin/BagiMahjongArena --focus=normal --others=normal --seeds=60 --trace=arena-trace.json
python3 engine/tools/perf/perf.py --trace arena-decision           # the same for a benchmark, with the summary
```

| Zone | Covers |
|------|--------|
| `Arena::Seed` | one seed: every focus player on its four seats |
| `Arena::Hand` | one hand |
| `Arena::DiscardTurn` | one decision of a seat's own turn, from its view to the action |
| `Arena::ClaimWindow` | one decision on another seat's tile: a claim or a robbed kong |
| `Computer::TableView` | making the view of a seat (`MakeTableView`) |
| `Computer::DecideClaim` | the claim choice (`DecideClaim`) |
| `OwnDraws::Discards`, `OwnDraws::Claims` | the value of the discards of a turn and of the claims of a window from the seat's own draws (levels 7 and 8) |
| `OwnDraws::StandingScore`, `OwnDraws::WinScore` | one hand scored inside them, as it stands or as a win |
| `Search::*`, `SearchRun::*` | a search player: the sampled worlds and the rollouts |

Inside a rollout the turn choice has no zone of its own: it is self time of `Search::Rollout`. The times of a traced run carry the
profiler's cost: they say where the time goes and are not compared with the numbers of a Release run.

## The conventions

They are those of `ComputerStrengthTest`, so the old numbers come out exactly:

- **Walls.** The seed `s` is the wall `MakeWall(MahjongRng(s), settings, east)` with `east = s % 4`, round wind East, one hand
  per seed; the settings are the default ones with the rules of `--rules`, which move no tile unless they bring the flowers
  (`classic-flowers`: another set, so other walls). Every focus player plays the same walls, so any two of them can be compared hand
  by hand.
- **Seats.** For each seed the focus player plays each of the four seats in turn, against the "others" on the other three: four
  hands (one per seat, the rotations) per seed, so `--seeds=1000` is 4000 hands per focus player. A computer on seat `i` is
  `ComputerPlayer(SeatSeed(seed, i), level)`; the random seats share one `MahjongRng(seed * 13 + 5)`.
- **Seeds.** `--first=4000 --seeds=1000` is the seeds 4000 .. 4999. The seeds are a range you give, not a random draw, so a run is
  reproducible; the numbers below are for 4000 .. 4999.
- **Points** are the change of the focus seat in the hand (`deltas` of `SettleHand`); a drawn hand pays nothing, except under rules with tenpai payments, nagashi or a stake (`src/Mahjong/Rules/CLAUDE.md`, "The end of a hand").

## How to read the interval

- **The seed is the unit.** The four rotations of a seed play the same wall, so the four hands are not independent samples. A number
  is the mean over the seeds of the per-seed value (the four rotations divided by four) and `+-` is 1.96 standard errors of that mean,
  a 95 percent interval (a normal approximation: fine from about 100 seeds, rough below).
- **Two plain intervals that overlap do not mean "no difference".** The players play the same walls, so most of the luck of a wall is
  the same for both. Read the **paired difference** rows (`paired difference against <the first focus player>`): they take the
  difference of the two players seed by seed and the interval of that, which is much narrower. `significant` means that interval
  excludes 0.
- **The interval shrinks with the square root of the number of seeds:** to make a half-width ten times smaller you need a hundred
  times the seeds. A difference of 1 point a hand needs thousands of seeds, a few seconds of Release each thousand.
- **Do not pick the range after you have seen the result** (nor the knob value, nor the other player): decide the seeds first, or take
  a second range (`--first=20000`) to confirm what the first one suggests.
- **One `significant` row among twenty tried is expected by chance** (95 percent is one in twenty). Every knob value you try is one more
  try.
- Wins %, drawn % and declared % are per-seed means in the same way, not a binomial interval over the hands.

## Logs of real games

`A --logs=PATH` reads match logs (`*.jsonl`, a folder searched recursively, or one file) instead of playing; what a log holds and how
the logs of testers are collected: `docs/tester-match-logs.md`. Options with it: `--check`, `--focus=LIST` (the bots the people are
compared with; default `normal`; `random` and the oracles are refused, and so is a bot that remembers the hand (`planDecideGap`, `planDecideFrom`, `planMemory`, so level 8; `planSearchWorlds`): each logged position is asked of a fresh player, which would silently play without that memory), `--differences=N` (default 20; 0 lists none, the count of all is always
printed), `--jobs=N`; `--first`, `--seeds`, `--others` and `--time` are refused. Exit code 0 done (also when files do not replay: they
are counted), 1 the path cannot be read, 2 a bad argument.

```bash
A --logs=logs/matches --check                                  # one line per file: ok<TAB>name or bad<TAB>name<TAB>reason
A --logs=logs/collected --focus=normal,easy --jobs=0           # the corpus, the agreement, the real-game numbers, the differences
A --logs=logs/matches/2026-11-09T18-30-10_seed1.jsonl --differences=0
```

- **`--check`** prints nothing but those lines, in name order, and exits 0 even when files are bad (`tools/collect_logs.py` relies on this
  format byte for byte). A log that does not parse is `unreadable: line N: ...`; one that parses and does not replay on the rules of
  this build is `does not replay: event N (Problem)`, so that a rules change that stops old logs replaying is told, not lost. A log that
  stops early (given up) is ok.
- **The corpus** is counted over the logs that replay; the dropped ones are counted by the kind of reason.
- **Agreement.** Every decision of a person seat (`by: person` in the log) with more than one legal action is a `TableView` built by the
  analyzer's `PositionsOfSeat` from what that seat saw, and each bot chooses on that view and nothing else; the tie-breaking rng is seeded
  from the log name, the hand and the action index, so a log gives one answer. Equal means the same action, `declareCalling` included.
  Shown for discards and claim windows apart and together, with a 95 % interval whose unit is the **match** (the mean of the per-match
  shares). Testers are not experts: this is how people play, not what is best.
- **Real games by the level of the computers met.** For every seat-hand of a person at a table with at least one computer seat, from
  the logged settlements: wins % (the person won), points a hand (the person's change), drawn %, declared % (the person declared a
  calling in that hand) and the average winning score; the same definitions as the arena's own table. The group is the level 1..8 when
  all the computers of the table have one level, else `mixed`; the match is the unit of the intervals; a hand that was not finished is
  not counted. Put beside each row the arena run with the computers of that level on the other seats, for example
  `A --focus=normal --others=<L> --first=4000 --seeds=1000`: the arena player takes each seat in turn, so as strong as the others it wins
  25 % of the hands. The sample of testers is small and the walls differ: read the order of magnitude.
- **Differences.** Where a person's action differs from the first bot, in log order: the log, the hand (from 1), the action index (from
  0), the seat, both actions in the notation of the analyzer, and the line `--log=NAME --hand=K --action=I` for `BagiMahjongAnalyzer`.
- **`--jobs=N`** plays whole matches in threads into slots of their own and merges them in name order: the same bytes at any N, and for
  files in any order (the report sorts by name). A match that replayed but whose positions cannot be built is named and counted, not
  hidden; its real-game numbers, which need no positions, still count.

## The first check

The first check reproduces the numbers of the Hard-lever measurements of `mahjong-computer-difficulty` (made with a throw-away harness
that the arena replaces). Seeds 4000 .. 4999, Release, on the machine it was written on (one thread, the default `--jobs=1`): the run of
1000 seeds takes 3.9 s for one focus player (60 seeds 0.26 s, 250 seeds 1.0 s, three focus players on 1000 seeds 12 s); `--jobs` divides
these by about the number of cores and does not change a byte of the report.

**(1) Normal against three random seats**, `A --focus=normal --others=random --first=4000 --seeds=1000`:

```
player                    hands            wins %           points/hand     drawn %  declared %   avg win score
normal                     4000     82.20 +- 1.20        155.16 +- 4.67       10.68       95.80           43.30
  others (per seat)        4000              2.38                -51.72       10.68       11.60           55.86
```

That is 3288 wins of 4000 (82.20 %), 620620 points (155.155 a hand), 427 drawn hands (10.68 %) and an average winning score of 43,
exactly the numbers of the old harness. The 60-seed run (`--seeds=60`) gives 186 wins of 240 (77.50 %) and +31730 points (132.21 a
hand), the numbers of `ComputerStrengthTest`. Since Normal takes a kong that keeps its wait by points (`waitingKongByPoints`,
2026-11-12) the same run gives 82.20 % wins, 156.91 points a hand, 10.65 % drawn; the 60 seeds 187 wins and +34090 points.
Since a claim window settles as soon as no seat still to decide can beat the best claim (2026-11-12: fewer decisions, so other
rng draws, the same strength) it gives 82.33 % wins, 157.50 points a hand, 10.55 % drawn; the 60 seeds 190 wins and +35270 points
(`ArenaRunTest`). The tables of this file before that date are the older Normal.

**(2) Normal against three Normal seats**, `A --focus=normal --others=normal --first=4000 --seeds=1000`:

```
player                    hands            wins %           points/hand     drawn %  declared %   avg win score
normal                     4000     25.00 +- 0.00          0.00 +- 0.00        0.00       55.77           45.46
  others (per seat)        4000             25.00                  0.00        0.00       55.77           45.46
```

Exactly 1000 wins of 4000, 0 points, an interval of 0 (the mirror identity: the four rotations of a seed replay one game with the
seats turned, so the focus player wins exactly once in each of them). The 0 drawn hands is a fact of these 1000 walls and of
four Normal players (they all build a hand, and not one of the 1000 games ran the wall out), not a property of the arena: against
random seats 427 of the same walls are drawn. It is the same as the old harness found ("drawn hands 0 in that setup").

**(3) Easy, new numbers** (not expected from before): `A --focus=easy --others=random ...` and `A --focus=easy --others=normal ...`

```
easy against three random seats
player                    hands            wins %           points/hand     drawn %  declared %   avg win score
easy                       4000     40.45 +- 1.50         77.34 +- 4.91       45.42       59.55           47.93
  others (per seat)        4000              4.71                -25.78       45.42       19.50           50.44

easy against three Normal seats
easy                       4000      7.33 +- 0.78        -47.92 +- 2.85        0.40       18.27           44.51
  others (per seat)        4000             30.76                 15.97        0.40       62.32           43.74
```

Easy wins about half of Normal's wins against random seats (1618 wins against 3288) and earns half the points, and against three
Normal seats it wins 293 of its 4000 hands (a fair share would be 1000) and loses 48 points a hand. With both on the same walls
(`--focus=normal,easy --others=random`) the paired row is -77.82 +- 6.30 points a hand and -41.75 +- 1.90 wins %, both `significant`.

**(4) One of the Hard levers, the suit focus** (lever A of the entry's measurements: aim at one suit when the hand holds at least 5 tiles
of it, with a tolerance of 6 copies of acceptance, off-suit claims not passed). The lever is not in the tree: it was applied in a
scratch state (`experiments.diff` and `ComputerAim.*` of the measurements, with three rows added to `kProfileKnobs`), run, and
removed again. Normal and the lever on the same walls, seeds 4000 .. 4999 (the name of the lever's row is shortened and the
unused columns are cut):

```
others: random
normal                                                  4000     82.20 +- 1.20        155.16 +- 4.67       10.68       95.80           43.30
lever A (flushAimTiles=5,flushAcceptanceTolerance=6)    4000     77.78 +- 1.25        163.16 +- 6.01       14.43       92.97           48.04
paired difference                                       points/hand +8.01 +- 5.73 significant       wins % -4.42 +- 1.46 significant

others: normal
normal                                                  4000     25.00 +- 0.00          0.00 +- 0.00        0.00       55.77           45.46
lever A                                                 4000     22.23 +- 1.11         -2.94 +- 3.75        0.17       49.83           48.14
paired difference                                       points/hand -2.94 +- 3.75                   wins % -2.77 +- 1.11 significant
```

That is 3111 wins and +652650 points against random seats and 889 wins and -11740 points against three Normal seats, again the numbers of
the old harness. The reading is the one of the entry: the lever earns about 8 more points a hand against random seats at 4 percent fewer
wins, and against equal seats it wins fewer hands (the points are not significantly below Normal's here, the wins are), so it is no
stronger than Normal head to head.

## Running on another machine

One seed is one match on every platform, so a report made on one machine is compared with one made on another by the digits, not by
the intervals. On Windows (the toolchain needs no developer prompt: `engine/cmake/CLAUDE.md`, "The Windows toolchain"), in Git Bash:

```bash
export PATH="$PWD/engine/.venv/Scripts:$PATH"
cmake --preset windows-clang-release
cmake --build --preset windows-clang-release --target BagiMahjongArena MahjongTests MahjongToolsTests
build/windows-clang-release/bin/BagiMahjongArena.exe --focus=normal --others=random --first=4000 --seeds=1000 --jobs=0
ctest --preset windows-clang-release -R 'MahjongTests|MahjongToolsTests'
```

**The check.** A table is compared only with a run of the same players and rules: the tables older than 2026-11-12 are another Normal.
Run on an Intel i7-13700K (8 P + 8 E cores, 24 threads), Windows 11, commit `c08e9da`, against the numbers recorded on the Mac; every
number compared is equal in all the digits written:

| Run | Recorded in |
|-----|-------------|
| Normal against random, 1000 seeds (82.33 %, 157.50 points, 10.55 % drawn) and 60 seeds (190 wins, +35270) | "The first check" |
| Normal against Normal, 1000 seeds (25.00 %, 0 points, average win score 45.93) | `own-draws-ev.md` |
| level 6's profile, `--first=3000000`, 250 000 seeds; level 7's against random, `--first=5000000`, 50 000 seeds | `bot-search.md`, "Whole-hand plans: the study" |
| the oracle ladder, decision range: the searches of 2 and 8 worlds and the oracles | `bot-search.md`, "The record: the ceilings measured" |
| `--compare-rules=no-one-suit`, 20 000 seeds | `rule-effects.md` |
| the thousand seeds of `ArenaProfileEqualityTest` (turns and windows counted) | "Normal as data is Normal" |

The older tables come out as well once the two changes of 2026-11-12 are undone (`waitingKongByPoints=0` for every seat, and a claim
window that waits for every seat): "The first check" (1), (2) and the Easy rows of (3), and the exploration column of levels 1..5 in
`bot-search.md`. The levels 1..5 of today on `--first=4000 --seeds=1000 --others=5`, the reference for the next machine:

| Level | Wins % | Points a hand |
|-------|--------|---------------|
| 1 | 7.20 +- 0.77 | -48.48 +- 2.93 |
| 2 | 13.55 +- 0.96 | -31.70 +- 3.44 |
| 3 | 17.43 +- 1.02 | -20.20 +- 3.52 |
| 4 | 21.85 +- 1.03 | -8.22 +- 3.54 |
| 5 (Normal) | 25.00 +- 0.00 | 0.00 +- 0.00 |

`--jobs=1` and `--jobs=0` (24 threads) give the same bytes for the players without a search, for a search player over many seeds and
for one over fewer seeds than threads (the worlds level), and so does a repeated run.

**The times** on that PC, wall time, the best of five runs (of two for the search), other programs taking 30 to 55 % of the processor:

| Run | `--jobs=1` | `--jobs=0` |
|-----|------------|------------|
| 1000 seeds, one focus player, `--others=random` | 2.1 s | 0.31 s |
| 1000 seeds, three focus players (`normal`, `easy`, `normal:readDanger=1`), `--others=random` | 8.2 s | 0.71 s |
| 250 seeds, Normal and the search of 32 worlds (16x), `--others=normal`, `--first=30000` | | 45 s |

The Mac's are 3.9 s and 12 s at `--jobs=1` ("The first check") and 175 to 196 s for the 16x run on 14 shared cores (`bot-search.md`,
"The head-to-head numbers"), both measured with an older build.

**The GPU of that PC:** an RTX 3070 (8 GB), seen by PyTorch 2.14.1+cu130 in the Python 3.13 of the portable ComfyUI
(`D:/ComfyUI/python_embeded`). Nothing here uses it.

## How a player wins and loses

Under the main table the report prints a second one, "how the hands end", with the same rows (the focus player, and `others (per seat)`
without intervals). The main table says how often a player wins; this one says how it wins and what it pays when another seat does.
Terms:

- **Lost hand:** a hand another seat won (a drawn hand is neither won nor lost). This is the "standing" of `docs/own-draws-ev.md`.
- **gave win %:** the lost hands whose winning tile the seat discarded (a win on a discard) or whose kong it owned (a robbed kong), as a
  percent of all the seat's hands. A win by a self-draw is nobody's gift. It has an interval, and a paired row.
- **self-draw % of wins:** the seat's wins that were self-draws, of its wins (a ratio of the totals, no interval).
- **standing score:** the mean rounded score (`ScoreSeat`) the seat holds over its lost hands: the number the own-draws value uses for the
  hand it does not win. It has an interval over the seeds (a seed's standing scores divided by the seed's lost hands; a seed in which the
  focus player lost no hand has no value and is left out, and a paired difference uses the seeds where both players have one), and a
  paired row.
- **points/lost hand:** the mean change of the seat's points over its lost hands (a ratio of the totals, no interval).

Read the columns together with the win rate: a player can win often and still give many wins.
(The Suphx paper, arXiv 2003.13590, reads the win rate with the deal-in rate for the same reason.) The table is always printed; the main
table and the paired table are the same bytes with or without it.

Normal and Easy against three Normal seats, `A --focus=normal,easy --others=normal --first=4000 --seeds=1000`, Release (the main-table
lines are those of "The first check" (2) and (3)):

```
how the hands end
player                        gave win %  self-draw % of wins      standing score  points/lost hand
normal                     19.10 +- 0.66                23.60        9.18 +- 0.40            -69.65
  others (per seat)                19.10                23.60                9.18            -69.65
easy                       23.98 +- 1.32                22.18        8.71 +- 0.33            -68.15
  others (per seat)                17.28                24.00                9.46            -66.09

paired difference against normal (the same seeds), how the hands end
player                        gave win %                   standing score
easy                       +4.88 +- 1.42  significant       -0.47 +- 0.35  significant
```

Normal against three Normal is the mirror, so its row and its others' row are equal. Easy gives the win on about 24 of 100 hands against
Normal's 19 (the paired row, `significant`) and wins 7.33 % of its hands against 25.00 %, while the share of its wins that are self-draws
(22.18 against 23.60) and what a lost hand costs it (-68.15 against -69.65 points) are close to Normal's: the standing score differs by
half a point of about nine.

## The rating of a player

Only with `--others=8` under the classic rules (the default `--rules`) the report prints one more table, "rating of the points a hand", after "how the hands end":
what each focus player's points a hand stand for on the scale of the rated room, `2000 + 100 * points/hand / U`, with the main table's interval scaled
the same way. `U` is `RatingUnitOf` of the classic (`docs/rating-by-points.md`): the points a hand against three equal opponents that are worth one level,
so level 8 among level 8 seats is 2000 and a player of another level comes out near the number `ComputerRatingOf` gives its level. In `--json` it is the
member `rating` of a focus entry, an interval like `pointsPerHand`, and only in the same runs; the version of the document does not change.

Any other `--others` (`8:classicNet=0`, `normal`, `old5`, a file player, `random`, an oracle) and any other rules get no table and no member, because
the points of such a run are not the points the unit was measured on. **The number counts the hands dealt**: the room's formula divides a match's points
by its 8 or 16 hands, a match deals a little more (about 16.2 of 16 under the classic), so a rating here sits slightly closer to 2000 than the
room's for the same play. Read it for the order and the size of a gap, not for a rating to the unit; with fewer than a few hundred seeds its interval is wide.

## A bot profile in data

The order in which the computer player prefers its discards can be written in a file and measured with no rebuild. A player is
`<level>@<path>.xml`: a level `1` .. `10`, `easy` or `normal`, then the knobs and the discard orders of the file over it. The path is
relative to the working directory and runs to the end of the player, so no `:knobs` follow it (knobs go into the file) and it can hold
no comma in `--focus`. `random` and the oracles take no file. `--others` takes the same form; the report names the player as it was
typed. Only the arena reads such a file: no level, game or hint plays one.

```bash
A --focus=normal,normal@config/bots/MahjongBotNormal.xml --others=normal --seeds=1000
```

`config/bots/MahjongBotNormal.xml` is Normal written as data, with every knob: copy it to start a profile.

### The file

```xml
<botProfile>
  <knobs readDanger="1" skipClaimPercent="10" />
  <discard>
    <key expr="-candidate.shanten" />
    <key expr="accept.acceptance" />
  </discard>
  <wait>
    <key expr="wait.copies" />
  </wait>
</botProfile>
```

All three elements are optional. `knobs` holds knobs of `LevelProfile` by the names and ranges of `--focus` ("Build and run"), over
the level's values. `discard` and `wait` are orders of at most `kBotOrderKeyMax` (8) keys; an order the file does not have is the
C++ one. The reader is strict: an unknown element or attribute, text, a repeated element or attribute, an empty order, too many keys,
an unknown or out-of-range knob and a formula that does not compile end the run (exit 2) with an error that names the file, the
element and, for a formula, the column.

### The orders

A key is a formula whose value is a whole number (`int`), **higher is better**. The keys are compared in turn: a later one decides only
among the discards equal in all the ones before it. Discards equal in every key go to the seat's rng as in the C++ order (a number
is drawn only when more than one is left; the ties stand in the order of the tile kinds in `discard` and of the listed discards in
`wait`), so Normal's keys are Normal, rng stream included.

| Order | Asked at | Chooses among |
|-------|----------|---------------|
| `discard` | step 5 of the own turn | every kind held |
| `wait` | steps 2 (declaring) and 4 (keeping the wait) | the listed discards that leave a waiting hand |

A knob that replaces such a step still replaces it, whatever the file says: the `skipAcceptancePercent` roll, `ownDrawsDepth`,
`weighted` and an active `handPlan` in step 5, `ownDrawsPickWait` in steps 2 and 4. Wins, kongs, claims and the candidates a search
ranks are C++ (a search takes the order's choice as its baseline). `--plan-study` with `--classes-at` above 0 refuses a profile file:
it compares the profiles of the focus players, and each file has orders of its own.

### What a formula reads

The formulas are the engine's computed values (`engine/src/Modules/BECore/Values/Programs/CLAUDE.md`): arithmetic, comparisons,
`&&`, `||`, `!`, `min`, `max`, `abs`, `clamp`, `select(condition, a, b)`. A condition is no number: write
`select(candidate.honour, 1, 0)`. Inside an XML attribute `&` is written `&amp;` and `<` is `&lt;`. Every object is made from the
view of the seat alone, so a formula cannot peek. The fields are in `src/Mahjong/Game/BotFacts.h`:

| Level | Fields |
|-------|--------|
| `table` (one for the decision) | `seatWind`, `roundWind` (`East`, `South`, `West`, `North`), `liveCount`, `discards` and `melds` (the seat's own), `callingDeclared`, `declaredOpponents`, `opponentMelds` |
| `rules` | the rules of the hand, as a preset file nests them: `rules.play.chowAllowed`, `rules.doubles.dragonSet`, ... (`src/Mahjong/Game/RuleSet.h`) |
| `candidate` (one discard) | `suit` (`None`, `Dots`, `Bamboo`, `Characters`), `rank` (0 for an honour); the conditions `suited`, `honour`, `wind`, `dragon`, `terminal`, `simple`, `valueTile`; `held`, `unseen`, `discarded` (the copies the four seats have discarded in the hand), `shanten` of the tiles left, `keep` (`KeepValue`), `danger` (the grade against declared opponents, 0 safe to 3; **always 0 without the knob `readDanger`**) |
| `accept` | `acceptance`: the unseen copies that improve the tiles left |
| `wait` | `copies`: the unseen winning copies of the tiles left, 0 when they wait on nothing |

`accept` and `wait` cost far more than the other levels, so they are computed only for the discards that a key reading them gets to,
and no key is asked once one discard is left. Put what is cheap and decides most in front.

### Normal as data is Normal

The shipped file against `normal`, and a copy of it with `readDanger="1"` against `normal:readDanger=1`, at every decision of every
computer seat, each with its own rng seeded as the seat's (`ArenaProfileEqualityTest`; a few seeds of it run with the tests, the
thousand seeds by hand in Release):

```bash
cmake --preset macos-release
cmake --build --preset macos-release --target BagiMahjongArena MahjongToolsTests
(cd build/macos-release && bin/MahjongToolsTests --gtest_also_run_disabled_tests --gtest_filter='ArenaProfileEqualityTest.*')
F=config/bots/MahjongBotNormal.xml                                        # O is normal and then random
A --focus=normal --others=O --seeds=1000 --json > code.json
A --focus=normal@$F --others=O --seeds=1000 --json | sed "s#normal@$F#normal#g" | cmp - code.json
A --focus=normal,normal@$F --others=O --seeds=1000
```

Passed on seeds 4000..4999, every seat in turn:

| Others | Profile | Own turns | Claim windows | Actions that differ | Rng positions that differ |
|--------|---------|-----------|---------------|---------------------|---------------------------|
| normal | Normal | 143492 | 36256 | 0 | 0 |
| normal | `readDanger` | 144426 | 36331 | 0 | 0 |
| random | Normal | 50190 | 15527 | 0 | 0 |
| random | `readDanger` | 50183 | 15530 | 0 | 0 |

The `--json` reports are the same bytes under the same name with either `--others`, and the paired rows of the file against `normal`
are `+0.00 +- 0.00`.

### What it costs

`--others=normal --seeds=1000 --jobs=1 --time`, Release, MacBook Pro M4 Pro (10 + 4 cores), macOS 26.2, commit `a3a4702`, engine
`f358a4955`, a loaded machine (load average 10 to 14). The medians of five runs; microseconds per decision (mean / slowest), the
file being `normal@config/bots/MahjongBotNormal.xml`:

| `--focus=` | `normal` | the file | file / `normal` (means) |
|------------|----------|----------|-------------------------|
| each alone, a run apiece | 7.88 / 77324 | 8.07 / 77329 | 1.02 |
| `normal,<file>` | 7.89 / 77625 | 5.76 / 92 | 0.73 |
| `<file>,normal` | 5.64 / 77 | 8.26 / 77825 | 1.46 |

**Two players of one run are not comparable by time.** The first one pays for the shanten tables, built at the first decision that
asks (the slowest decision of about 77 ms, some 1.7 us of that player's mean), and plays every wall first. Compare the same place:
first against first is 1.05, second against second 1.02, as alone. The means are over all decisions, claim windows among them, which
are the same C++ for both.

**Proposed bound, not yet agreed by the owner:** a rating of Normal's size costs at most **1.5 times** `normal`'s mean time per
decision, each player timed alone. The measured ratio is about 1.02, but a loaded machine moves a mean by several percent and
Normal's keys are the cheapest kind (a field, negated or not), while a longer formula runs for every discard that reaches it. A
rating that needs more than this is the case for generated native code (`engine/src/Modules/BECore/Values/Programs/Native/CLAUDE.md`).

### An idea tried from a file

"Far from ready against a declared opponent, safety comes before speed", written as `safety-first.xml` and played by the arena
already built:

```xml
<botProfile>
  <knobs readDanger="1" />
  <discard>
    <key expr="select(table.declaredOpponents > 0 &amp;&amp; candidate.shanten >= 2, -candidate.danger, 0)" />
    <key expr="-candidate.shanten" />
    <key expr="accept.acceptance" />
    <key expr="-candidate.danger" />
    <key expr="-candidate.keep" />
  </discard>
</botProfile>
```

`A --focus=normal,normal:readDanger=1,normal@safety-first.xml --others=normal --seeds=1000 --jobs=0`, paired against `normal`:

```
player                            points/hand                         wins %
normal:readDanger=1             -1.29 +- 1.28  significant     +0.03 +- 0.38
normal@safety-first.xml         -2.35 +- 1.52  significant     -0.33 +- 0.44

player                         gave win %                   standing score
normal:readDanger=1         -1.68 +- 0.62  significant       -0.10 +- 0.11
normal@safety-first.xml     -2.42 +- 0.77  significant       -0.18 +- 0.15  significant
```

On these seeds the seat gives the win less often and still loses points: the idea is not stronger than Normal. No level changes, and
the file is not part of the repository.

## Adding a knob for an experiment

A knob is a field of `LevelProfile` (`src/Mahjong/Game/ComputerLevel.h`) that the choosers read. To make it a thing the arena can set from
the command line, add one row to `kProfileKnobs` in `src/Mahjong/Arena/ArenaPlayer.h` (the name of the field, a pointer to it, the largest
value) and raise `kProfileFieldCount`; the structured binding in `ArenaPlayer.cpp` that names every field stops compiling until it
lists the new one, and `ArenaPlayerTest` fails when a row does not move its own field. The template profile
`config/bots/MahjongBotNormal.xml` gets a line with Normal's value (`ArenaProfileFileTest` fails without it). Then
`--focus=normal,normal:<knob>=<value>` measures it against Normal, paired.

## Oracle players (arena only)

Four players that cheat exist only in the arena, to measure ceilings: how much a kind of player could win if it knew something it cannot
know. A spec is `oracle-<name>` with the optional knobs of a level on the Normal profile (`oracle-hands:searchWorlds=8,searchMargin=10`), in
`--focus` or `--others` (`oracle-acceptance` plays no search and refuses the three search knobs by name):

- `oracle-acceptance`: Normal that counts the copies that can still come exactly (the live wall and the loose tiles; the dead wall and the
  opponents' concealed hands count as seen).
- `oracle-hands`: the search player (2 worlds, 4 candidates, margin 30 unless a knob says otherwise) whose worlds are the real table with
  the wall's tiles shuffled: the opponents' concealed hands are exact.
- `oracle-whole`: the same search with every world equal to the real table, wall order included (a loose bound).
- `oracle-defence`: Normal, except that a discard that wins for a declared opponent is replaced by the best safe discard of equal
  shanten when one exists.

They are not levels: an oracle is an `ArenaPlayer` kind, not a `LevelProfile` field, so no level, no `TableSession`, no control API and no
hint can name one, and `Game/` knows none of them (the one seam, a source of worlds in `SearchRun`, is pinned by a test that no level uses
it). The arena pairs every focus player against the first one, so an oracle is read against Normal when Normal is the first; the record
and the reading rules are in `docs/bot-search.md`.

## The search with the network's rollouts (arena only)

`netsearch:<base>:<rollouts>:<worlds>:<candidates>:<margin>:<path>` is the search of the game with a trained network (`docs/bot-net.md`)
in the place of Normal's choosers, to ask whether the network's rollouts make a search stronger (`docs/bot-search.md`, "The network in the
rollouts"). `<path>` is the network file and runs to the end of the spec (a drive letter's colon is fine, a comma is not: `--focus` splits
on commas, so nothing may follow it); the other five parts are each named in the error of a bad one.

- `<base>` is who proposes the candidates and is the baseline. `net`: the network's own best action is the baseline and its best
  `<candidates>` actions (`RankByNet`) the candidates. `normal`: the search of the game over Normal's choosers (`<worlds>`, `<candidates>`
  and `<margin>` are the knobs `searchWorlds`, `searchCandidates`, `searchMargin` of a Normal player).
- `<rollouts>` is who plays the hands out in every world: `net` (the file's network on all four seats, `SearchRun::UseRolloutNet`) or
  `normal`. `normal:normal` is refused: it is the plain `normal:searchWorlds=...`.
- `<worlds>` is 1..`kSearchMaxWorlds`, `<candidates>` `kSearchMinCandidates`..`kSearchMaxCandidates`, `<margin>` 0..`kSearchMaxMargin` (tenths
  of a standard error, as `searchMargin`). The name of the player in a report is its spec.
- **The classic rules only**, the ones the network was trained under: any other rules are refused when the arguments are read (also by
  `--compare-rules`, `--matrix` and `--rules`). A decision with a win listed or one legal action is the network's answer at once and is
  never searched, as the game's search never looks at them.
- **It is slow**: a decision at the same budget costs 15 to 19 times that of the search with Normal's rollouts
  (the numbers: `docs/bot-search.md`). Mind `--seeds` before a long run.
- It is one player among the others: in `--focus` and in `--others`, the same bytes at any `--jobs`. The modes that read a profile or a
  player's own view refuse it by name, as they refuse `net:`: the plan study, the plan failures, the log mode's bots (`--focus` of `--logs`)
  and the net rows of `BagiMahjongNet`.

Like the oracles it is an `ArenaPlayer` kind, never a level: `Game/` has only the seam (`SearchRun::UseRolloutNet`), which no level,
`ComputerPlayer` or `TableSession` sets, a test pins it.

## The danger tie-break (`readDanger`)

`A --focus=normal,normal:readDanger=1 --others=normal --jobs=0 --seeds=1000 --first=F`, Release, paired against plain Normal (decided
before the run: on in Normal only if wins and points are not negative beyond their interval on both ranges and the pooled points are
not below 0):

```
                          points/hand           wins %             gave win %
F=4000,  others normal    -1.09 +- 1.30         +0.05 +- 0.39      -1.77 +- 0.63 significant
F=12000, others normal    +0.03 +- 1.52         +0.33 +- 0.36      -1.70 +- 0.61 significant
F=4000,  others random    -0.59 +- 1.24         +0.00 +- 0.30      -0.17 +- 0.20
```

The seat gives the win on about 1.7 hands in 100 fewer, and that does not show in wins or points: the two ranges pool to -0.53 points a
hand, so the rule says off and no level plays it (levels 1..4 stay off by design). The hints, the reasons and the marks read the danger
whatever the knob says.

## The table statistics

`--table-stats` does not compare players: it plays each seed once with four Normal seats (`--first`, `--seeds`, `--jobs`; it refuses `--focus`,
`--others`, `--time` and `--logs`) and prints what the own-draws value of `docs/own-draws-ev.md` needs as constants: for each number of declared
opponents `d` (0..3) the own turns observed, the per mille chance that another seat wins in the next round and the survival after 1..4 rounds
next to `(1 - h)^i`; the mean score of a winner and the mean standing score of a seat that did not win, East and not East, with intervals; the
share of the won hands won on a discard, on a self-draw and on a robbed kong; and, for a declared, waiting seat, how often a tile is a
winning kind against what its unseen copies predict (exposures, expected hits, hits, hit per mille), for the discards of the other seats and, as
a check, for the seat's own draws. A round is the stretch between a seat's own turn and its next one.
The same bytes at any `--jobs`; the measured numbers are in `docs/own-draws-ev.md`.

## What is not built

A line-up of four different players (round robin) or two against two: one against three covers the measurements so far, and a shell
loop over `--others` covers the rest.
