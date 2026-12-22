# Rules/ — the rule presets

`RulePresets.h`: a `RuleSet` (`../Game/RuleSet.h`) under a name, with the hash of its values. Reading is here because `Game/` knows no XML. Nothing here needs a `CoreManager`: the tools have none.

The scoring, the payments and the conditions of a win and of claims are read from the rules data ("The score table"); before moving more of the rules there read `docs/rules-in-data.md` (what becomes data, the file, the hash, the proof).

## The classic

- **Its preset file is the one place its values are written.** `ClassicRules()` (declared in `../Game/RuleSet.h`) reads them at the first call (`ReadClassicRules`), as strictly as any preset's, and a default `RuleSet`, so default settings, score inputs and views, is a copy of it.
- **The read never asks for the classic:** it starts from the empty rules (`kEmptyRules`) and nothing on its way makes a default `RuleSet` or `MahjongSettings`, so it calls neither `ParseRulePreset` nor `ShippedRulePresets()`.
- **A file that does not read** (`classic` is not found, has a `base`, a value is wrong, the rules are not playable) logs an error and gives the empty rules: every value 0 and the table pointer null, and no match starts.
- **Not before `main`:** no object of namespace scope holds a default rule set.

## The files

`config/rules/MahjongRules<Name>.xml`, one preset each (the stem has to be unique under `config/`, which the engine scans as a whole): `classic`, the house variants `no-one-suit`, `no-east-factor`, `no-calling`, `classic-flowers` (the classic with the flower and season tiles) and `hong-kong` (fan: `docs/rules-hong-kong.md`). A new shipped preset also needs its row of words (`../Table/RulePresetWords.h`), a room code at the end of the table of `../Online/OnlineWire.h` and the measured computer ratings of that code (`docs/online-rating.md`, "Computers").

- **Compiled in:** the root `CMakeLists.txt` writes their text into `Generated/MahjongRulePresetFiles.h`, because the tools have no content roots and the room server's image holds the executable only. The game reads none through `ConfigManager`; an edit needs a build (which configures again by itself).
- **Format:** root `rules` with `name` (`a-z0-9-`) and an optional `base`, the preset the file is read over. The rest is the reflection's XML form of `RuleSet`: its numbers and switches as attributes of the root; `points`, `doubles`, `limitHands` and `play` as elements. A file lists only what it changes; an absent value keeps the base's, inside an element too (no base: the classic). The element `table` changes the base's score table (below).
- `classic` lists every value, as the template of a new preset; a new field of `RuleSet` goes there, or it is 0 in every preset.
- **Strict:** an unknown key, a bad value, a name used twice in one element (the XML reader would drop the second without a word), rules no match starts with at the default settings (under the preset's limit) and a rounding above that limit are errors.
- A file of one's own, outside the build, is given to a tool as `--rules=<file>` (`ToolsCommon/RulesOption`); the game and the server know the shipped names only.
- **The draft `riichi`** is such a file, `tools/rules/MahjongRulesRiichi.xml` (fu and han, a win needs a yaku, stacked yakuman): `docs/rules-riichi.md`.

## The score table

`ScoreTableReader.h` reads the element `table` of a preset file into a `ScoreRuleTable` (`../Game/ScoreTable.h`); the classic file holds the table of the classic. `Game/` scores, pays and allows a win or a claim by it, and holds the numbers the formulas answer to bounds (`../Game/CLAUDE.md`, "Scoring").

- **It travels with the rules:** `RuleSet::table`, not reflected; **null means the classic's**, and a table whose text is the classic's is stored as null, so default rules equal the classic preset's and equality of settings sees a table. Ask `ScoreTableOf(rules)`. `ParseRulePreset` reads a file's `table` over its base's; **a file with no base reads over the classic's**, table and values alike.
- **`ClassicScoreTable()`** reads the classic file's `table` element alone at its first call: it makes no `RuleSet` and does not ask `ShippedRulePresets()`, which are made over it. If it does not read, no rules are playable.
- **Groups** are child elements, one per family of lines: `winner`, `setPoints`, `pair`, `bonusPoints`, `setDoubles`, `suits`, `bonusDoubles`, `shape`, `circumstances`. The order of the groups is fixed (the order in a file says nothing); `winner`, `shape` and `circumstances` are of a winner only.
- **A row** is `<line kind tile when points doubles>`: `kind` a `ScoreKind`; `when` a condition (absent: always); `points`, `doubles` numbers (absent: 0); `tile` what the line is about: `winning` (any group), `set` (`setPoints`, `setDoubles`), `tile` (`pair`, `bonusPoints`, `bonusDoubles`), `pair` (`shape`); absent: no tile. **Row order is line order inside a group.** A kind may stand in any group and among the limits, once in each.
- **Limits:** `<limits><limit kind when score>`; **row order is priority**. The optional `stack="true"` of `limits` (kept from the base) has a winner score every row that holds instead of the first: a line each, the numbers added up and then held to the limit as one is.
- **Totals:** `<totals raw cap score>`, evaluated in this order, each result stored for the next (`total.raw`, `total.cap`). The optional `unit` (`points`, the default, `fan` or `han`) says what the doubles of the lines count (`ScoreUnitOf(rules)`); no formula reads it. `han` stands beside points that are fu, and only the lines of the end screen say it so far. `total.dora` is how many of `total.doubles` the lines of the kinds `Dora` and `UraDora` gave, for a table where those are no yaku. `unit` and `stack` are in the canonical text only when not the default, so a table without them keeps its digest.
- **Payment:** `<payment amount>` is what one seat gives another after a won hand, asked for every ordered pair of seats; levels `rules` and `pay` (`../Game/ScoreFacts.h`). It reads the scores held to `0..kMaxLimit`; an answer is held to `0..kMaxPayment` (`../Game/Payments.h`), a negative one is 0, so a payment goes one way only. A drawn hand pays nothing and asks nothing. The computer players value their hands by the same formula.
- **Win:** `<win may minimumAsked minimumMet>`. `may`: whether a seat may win this way at all (levels `rules`, `call`); `minimumAsked` (`rules`): whether a win has to be scored to be allowed; `minimumMet` (`rules`, `scored`): whether that score is enough. `scored` is the win's breakdown, so **a limit hand has no `points` and no `doubles` there**, only its `score`: a minimum counted in doubles refuses every limit hand unless the formula says otherwise.
- **Claims:** `<claim chow robKong>`, asked for each claimant (`rules`, `claim`; `claim.fromPrevious`: it is the next seat after the one the tile comes from), so a preset may allow a chow from any seat: the priority of the claim window settles two.
- **Readers ask rows by group and kind** (`../Game/RuleQuestions.h`): a value tile of the computer player and the arena's charts is one some `setDoubles` row, of any kind, doubles in an open pung; the table's wind marks are the `OwnWindSet` and `RoundWindSet` rows of that group, on wind tiles only; a declaration that pays without being needed is the `CallingFirstHand` row of `circumstances`. A preset that moves such a double to another group, or such a row under another kind, still scores it and those readers do not see it.
- **Formulas** are computed values (`engine/src/Modules/BECore/Values/`) over the facts of `../Game/ScoreFacts.h`; the group or element decides the levels (`ScoreScope`), and the `pair` group has no `lines`. A parameter is read from `rules` (`rules.points.win`), so a preset changes it as a value. `&&` and `<` are XML-escaped; a long formula may break across lines.
- **Over a base** a file lists only what changes: a row is found by group and kind and replaced attribute by attribute (an attribute cannot be taken away, only set); `off="true"` removes it; a new row goes to the end of its group, or `before="Kind"`, a row the group has at that point; a new limit row needs `score`. `totals`, `payment`, `win` and `claim` are replaced per attribute. A moved row is `off` in one preset and added again in one based on it. A preset may score in fan (`unit="fan"`, kept by a preset over it): a fan is the `doubles` of a line, the table of fan to points is the `at` list of `totals raw` (its last entry is the limit), and the minimum is `play.minimumScore` in points (`hong-kong`).
- **A table with no base** has every group (an empty element for none), `limits`, and every attribute of `totals` (but `unit`; `stack` of `limits` is optional too), `payment`, `win` and `claim`.
- **Load errors** name the preset, the group, the row, the attribute and for a formula its column: an unknown element, attribute, kind or tile source, one the group has not, a name written twice, a kind twice in a group, `off` of a row the base lacks or with another attribute, `before` on a row the base has or naming none, a formula the compiler refuses.
- **Identity:** the canonical text of a table is its rows in order, then the formulas of the other elements, every formula as `PrintExpression` writes it, so comments, spaces, attribute order and spare parentheses move nothing. Equal texts give one object, which lives as long as the process: tables compare by pointer.

## The tile set

`flowers` of a preset says its match is played with the 144-tile set. A hand reads `MahjongSettings::flowers` alone, which `ApplyPreset` sets: on under such a preset; under any other it stays on only when something else turned it on (the `flowers` option beside rules without them), so the tiles a preset brought go with it. Settings with flowers in the rules and the switch off are not playable (`IsPlayable`), so no start, log or request makes a preset name mean another tile set.

## The limit of a hand

`limit` of a preset is the `MahjongSettings::limit` it brings, for rules whose numbers make no sense under the default one; 0 brings none. `ApplyPreset` sets it, and rules without one give the default back only while the setting still is the earlier preset's own; `startingScore` and `handsPerMatch` go the same way, but a length the earlier preset brought never stays. Whoever reads one beside the rules (a log, `set_state`, `reset`) reads it after them, so it wins. A reader of a view, which holds no limit, takes the preset's (`AssumedLimit`, `../Game/ComputerView.h`).

## Seven pairs

`sevenPairsAnySuits` lets seven pairs of mixed suits and honours win too (`../Game/HandShape.h`: each function there takes it, so a new caller passes the rules' own). Such a winner is read with no sets and no pair. The classic limit row `SevenPairsOneSuit` takes every seven pairs that are not all honours, so a preset with the switch turns it off.

## The wall with dora

`doraWall` plays riichi's wall (`WallShapeOf`, `../Game/Wall.h`): a reserve of four replacement tiles, refilled from the live tail, so each kong makes the live wall one shorter, and a dead wall of the five dora indicators in the order they open, then the five ura ones. The shuffle and the dice are the classic wall's, so a seed gives the same ring. A fixed deal names them `dora` and `ura`. It never plays with flowers, whose replacements the reserve could not hold: the rules and the settings refuse the pair and `ApplyPreset` drops flowers turned on apart.

The hand under this wall (`../Game/HandModel.h`):

- One indicator is open at the deal. A completed kong first turns up every waiting indicator, then a concealed kong turns its own up at once, while an added or claimed one leaves it waiting; all before the replacement draw. So a win on a concealed kong's replacement counts the new dora and one on an open kong's does not.
- A discard turns up every waiting indicator before its claim window, so a win on it counts them. A robbed kong turns up nothing.
- A kong of any sort is offered only while fewer than four lie on the table and the live wall has a tile: there is a replacement and an indicator for no more.
- The open indicators are public (`TableView`); the ura indicators under them count only for a winner who declared the calling hand.

## Kongs and the last tile

Three switches of their own, each with or without the wall above:

- `heldTileKongs`: a concealed or an added kong is declared only on a turn with a drawn tile, so never right after a chow or a pung, and an added kong takes any held fourth tile, not only the drawn one.
- `orphansRobConcealedKong`: thirteen orphans may rob a concealed kong, under the conditions of any claim (the calling hand, `claim robKong`, the minimum). The kong is made only when the window closes unclaimed: until then its owner holds the four tiles and no indicator opens. A robbed one never was.
- `quietLastTile`: with the live wall empty a discard is claimed only for mahjong, and no kong is declared.

## The declaration

Two switches narrow when the calling hand may be declared; a waiting hand is asked besides (`../Game/HandModel.h`, `Discard`):

- `closedCalling`: only with no open meld (concealed kongs are fine) and while the live wall has a tile.
- `callingStake`: a seat with fewer points cannot declare; the points move when the hand is settled ("The end of a hand"). A hand keeps no scores, so its `Begin` is told who is short: the match does, from the scores after the last settlement. A hand begun without a match lets every seat declare.

`lockedCalling` keeps a declared hand as it is: the seat discards only what it has drawn, adds no kong and claims nothing but mahjong. A claim would open the hand, and any other discard would change the wait that was declared. A concealed kong is made only of the drawn tile and only when the wait stays (`KongKeepsWait`, `../Game/HandShape.h`). Which tile was drawn then decides the legal actions, so the view names it (`TableView::drawnTile`) and a sampled world takes it instead of guessing. A computer decides such a turn with no search: a sampled hand of a declared opponent need not wait, so a choice made from its tiles could be a refused one. With `closedCalling` too, no play gives a declared seat an open meld, and `Restore` refuses one.

## The end of a hand

`Settle` moves what the scores come to; what lies on the table moves beside it (`SettleTableMoney`, `../Game/Payments.h`), so a drawn hand can move points and the deltas of a hand need not sum to zero.

- `callingStake`: every seat that declared pays it, but not the one whose declaring discard was won on. The winner takes these and the stakes earlier hands left; a drawn hand leaves them all, and the match gives them to the next deal.
- `honbaPayment`: what one honba adds per payer of a self-draw; the giver of a discard or a robbed kong pays all three.
- A hand is told of both at `Begin` and drops what its rules have no number for; they are public (`TableView`).
- `drawPool`: tenpai payments of a drawn wall. A seat waits by its tiles and melds alone: no yaku is asked, and a wait whose copies all lie open counts too.
- `nagashiScore`: nagashi mangan, paid through the table's `payment` as a self-draw. It replaces the tenpai payments of that draw; it is no win, so it takes no honba and leaves the stakes. Claims the seat made itself do not spoil it.
- `liability` (pao): the liable seat is the one whose tile a pung or kong claimed for the third dragon set, or the fourth wind set, of a winner whose hand scores that yakuman; a concealed kong or a set in the hand makes nobody liable. After a self-draw it pays all the winner is paid for the hand, after another seat's tile it and the giver pay halves, and the honba are its own. It pays the whole hand, other yakuman of it too.
- `allRonWin`: every mahjong claim of one tile wins, so the window waits for each seat that could make one. `winner` is then the claimer nearest after the giver (without the switch the farthest one wins alone) and the only one to hold the tile, so the tiles stay the set's; the others are `alsoWon`. Each is scored and paid by a `Settle` of its own, so the payment formula has to pay the winner alone, each with its own pao; the stakes and the honba are `winner`'s. East keeps the deal when it is any of them.
- `abortiveDraws`: a hand may end with no winner before the wall runs out (`DrawnKind`), with no tenpai payments and no nagashi; the stakes stay. Nine terminals is the one a seat chooses, on its first turn with no meld on the table (no computer does). A discard that leaves four equal winds as the first four discards, all four seats declared, or four kongs of more than one seat is offered for mahjong only, and with no win ends the hand; three wins on one tile end it too (with `allRonWin`). Every one is read from what a view holds.

## The match

- `dealerRepeats`: East deals again after its win, its wait at a drawn wall or an abortive draw, else the deal passes. Only passes count as hands and a round wind is a deal per seat; the drawn hand's replay setting is not read.
- Honba (`Match::Honba`) are counted wherever `honbaPayment` pays them, repeats or not.
- The ends (`targetScore`, `bankruptEnds`, `dealerFirstEnds`, the bound of the deals, stakes left over): `Match::EndsMatch`, `../Game/Match.h`. A target and the dealer's end need `dealerRepeats`.

## Furiten

`furiten` takes the win on another seat's tile (a discard, a robbed kong) from a seat that waits on a kind it has discarded, claimed tiles included, or that let a winning tile go by (`IsFuriten`, `../Game/HandShape.h`). A self-draw and the declaration stay. A tile goes by every seat whose hand it completes, with a yaku or without: when its window closes with no win, or when none opens. The seat's next discard forgets it; after the declaration nothing does. The record is in the hand (`PlayerHand`), so a view names every seat's discarded kinds even without a move log, and never whether another seat let a tile pass: a sampled world works that out for a declared seat alone.

## Kuikae

`noKuikae` bars a discard right after a claimed chow or pung (`BarredAfter`, `../Game/HandShape.h`): the claimed kind, and for a chow taken at one end the kind that would fill the other end, so that a claim cannot be a mere swap of a tile. The seat's discard or kong ends it. A claim that would leave only barred tiles is not offered. The barred kinds are in the view (`TableView::barredDiscards`) and every chooser that picks a discard from tile counts skips them, a claim's rating included.

## The wait of a reading

`waitShapes` has a winner read once per place of the winning tile, a self-draw too, so that `reading.wait` can say what it waited on. It is off where no row asks: more readings are more to score at every win and every computer's question.

## The hash

A match log, and so a save, carries a preset as its name and hash; the settings carry the name (`MahjongSettings::rulesName`, the classic as empty: `ApplyPreset`). `RulesHash` is over the values and the score table, not the name or the text of a file, so a comment or a changed order of attributes in a file moves nothing. The table is mixed in (its canonical text) only when its digest is not `kClassicScoreTableDigest`, so rules with the classic table hash as their values alone. `ResolvePresetIdentity(name, hashText)` is the one check of such a pair, for every reader (the log, the room's view); the words of a refusal stay the reader's. Changing a value or the table of a shipped preset is changing its identity: add a preset under a new name instead. **A change of the classic table moves every rule set's hash**, and a test refuses it; the pinned digest is moved only when the text changes and the play does not. A field added to `RuleSet` must stay out of the hash at the value that keeps the old play (`HashFields` in `RuleSet.cpp`, as `flowers` while false).
