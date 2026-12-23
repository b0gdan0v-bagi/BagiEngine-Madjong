# The preset `riichi`

Japanese riichi, built over the classic: a hand scores **fu** and **han**, needs a **yaku** to win and is paid to the winner alone. The scoring is the file `config/rules/MahjongRulesRiichi.xml` and no C++ holds a number of it. How a preset file reads and what a formula may ask: `src/Mahjong/Rules/CLAUDE.md`, `docs/rules-in-data.md`.

The preset is in the game: `Setup` offers it, the control `reset` and `set_state` take its name and a tool `--rules=riichi`. A full match is 8 hands (East and South) and a short one 4 (East, going on into South while nobody has the target). Rooms play it too, unrated (choice 17): the `Host` form and the lobby say so. What the table shows of it: "The table" below.

## Sources

Two were read (2026-12-22): [T] https://tenhou.net/man/ (whole) and [W] https://en.wikipedia.org/wiki/Japanese_mahjong_scoring_rules (the first two thirds word for word, the rest retold). riichi.wiki, Mahjong Soul, M.League and EMA were **not** read. **What is marked `*` is unverified against a source**, and so is everything said about Mahjong Soul, M.League and EMA. The one-line conditions of the yaku and yakuman are unverified too: only their names and han were checked.

## The choices

The platforms differ. The owner approved every default on 2026-12-22.

| N | Question | Taken | Not taken |
|---|----------|-------|-----------|
| 1 | Open tanyao | yes `*` | no |
| 2 | Red fives | 3, one per suit [T] | none |
| 3 | Match length | East and South (8 dealer hands), East alone may be chosen | East and South only |
| 4 | Two ron | both are paid; three ron is a draw [T] | the nearest after the discarder alone (M.League `*`) |
| 5 | Abortive draws (all five) | yes [T] | none (EMA, M.League `*`) |
| 6 | Nagashi mangan | yes, own calls allowed [T] | closed hand only [W], or none `*` |
| 7 | Kiriage mangan (4 han 30 fu, 3 han 60 fu) | no [T, rated games] | yes (M.League `*`) |
| 8 | Kazoe yakuman (13 han and more) | a yakuman [T] | capped at sanbaiman (EMA, M.League `*`) |
| 9 | Double yakuman (suanko tanki, kokushi on 13 waits, pure nine gates, daisuushi) | all single [T]; different yakuman of one hand add up `*` | those four double (Mahjong Soul `*`) |
| 10 | Pair of a double wind | 4 fu [T] | 2 fu `*` |
| 11 | Riichi with less than 1000 | not allowed [T] | allowed `*` |
| 12 | A score below 0 | the match ends [T] | it goes on (M.League, EMA `*`) |
| 13 | Nobody has 30000 after South | West is played until one has [T] | the match ends `*` |
| 14 | The dealer is first in the last hand | the match ends [T] | it repeats |
| 15 | Pao | daisangen and daisuushi [T] | suukantsu too `*`, or none |
| 16 | Uma and oka | not counted: points and places are shown | as Tenhou (10-20 and oka) |
| 17 | Online rating | rooms play unrated | a measured unit |
| 18 | Computer levels | one riichi computer, lower levels skip as now; an even scale is work of its own | the even scale at once |
| 19 | Hints and coach | only once the computer knows the yaku | at once, with a note |
| 20 | Renhou | none [T] | a mangan `*` |

## Yaku

Han for a closed hand (no claimed meld; a concealed kong does not open it) and for an open one; `-`: never open. Names and han [T], conditions `*`. In brackets the `ScoreKind` of the line where the word differs from the yaku's.

| Yaku | Closed | Open | Condition |
|------|--------|------|-----------|
| Riichi | 1 | - | a declared closed hand, where it is not double riichi |
| Double riichi | 2 | - | declared with the first own discard, before any claim or kong |
| Ippatsu (a bonus by [T], not a yaku) | 1 | - | won before the next own discard, with no claim or kong since the declaration |
| Menzen tsumo (`ConcealedSelfDraw`) | 1 | - | a self-draw |
| Pinfu | 1 | - | four chows, a pair of no value, a two-sided wait |
| Tanyao (`AllSimples`) | 1 | 1 | tiles 2..8 only |
| Iipeiko (`TwinChows`) | 1 | - | two identical chows |
| Ryanpeiko (`DoubleTwinChows`) | 3 | - | two pairs of identical chows, instead of iipeiko |
| Yakuhai (`DragonSet`, `OwnWindSet`, `RoundWindSet`) | 1 per set | 1 per set | a pung or kong of a dragon, the own wind or the round wind (a double wind: 2) |
| Haitei (`LastTile`) | 1 | 1 | a self-draw of the last tile of the wall |
| Houtei (`LastDiscard`) | 1 | 1 | a win on the last discard |
| Rinshan (`LooseTile`) | 1 | 1 | a self-draw of the replacement tile of a kong |
| Chankan (`RobbedKong`) | 1 | 1 | the tile that upgrades a pung to a kong |
| Seven pairs | 2 | - | seven different pairs of any tiles; always 25 fu |
| Sanshoku doujun (`ThreeSuitChows`) | 2 | 1 | the same chow in three suits |
| Sanshoku doukou (`ThreeSuitPungs`) | 2 | 2 | the same pung in three suits |
| Ittsu (`FullStraight`) | 2 | 1 | 123, 456, 789 of one suit |
| Chanta (`OutsideHand`) | 2 | 1 | a 1, 9 or honour in every set and in the pair, with a chow and an honour |
| Toitoi (`OnlyPungs`) | 2 | 2 | four pungs or kongs |
| Sanankou (`ThreeConcealedPungs`) | 2 | 2 | three concealed pungs (a pung finished by a discard is open [T]) |
| Sankantsu (`ThreeKongs`) | 2 | 2 | three kongs |
| Shousangen (`LittleThreeDragons`) | 2 | 2 | two dragon pungs and the pair of the third (their yakuhai add 2) |
| Honroutou (`MixedOrphans`) | 2 | 2 | 1, 9 and honours only, seven pairs too |
| Junchan (`TerminalOutsideHand`) | 3 | 2 | a 1 or 9 in every set and in the pair, with a chow, no honour |
| Honitsu (`OneSuitWithHonours`) | 3 | 2 | one suit and honours |
| Chinitsu (`OneSuitNoHonours`) | 6 | 5 | one suit, no honours |

A hand that reads both as sets and as seven pairs is scored as sets, so ryanpeiko is never seven pairs.

**Dora** is no yaku: each tile gives 1 han, but a hand with nothing else cannot win. They are the dora of the indicators, of the kong indicators, the ura dora (only to a winner who declared) and the red fives. The tile after an indicator: 9 to 1, East South West North East, white green red white `*`.

## Yakuman

Names [T], conditions `*`. Each is one yakuman; different ones of one hand add up, and dora adds nothing `*`.

| Yakuman (`ScoreKind`) | Condition |
|-----------------------|-----------|
| Kokushi musou (`ThirteenOrphans`) | the thirteen different 1, 9 and honours and a second of one of them; closed |
| Suuankou (`FourConcealedPungs`) | four concealed pungs or kongs (a pung finished by a discard is open) |
| Daisangen (`BigThreeDragons`) | three dragon pungs |
| Shousuushi (`LittleFourWinds`) | three wind pungs and the pair of the fourth |
| Daisuushi (`BigFourWinds`) | four wind pungs |
| Tsuuiisou (`HonoursOnly`) | honours only, seven pairs too |
| Chinroutou (`TerminalsOnly`) | 1 and 9 only |
| Ryuuiisou (`AllGreen`) | 2, 3, 4, 6, 8 of bamboo and the green dragon only |
| Chuuren poutou (`NineGates`) | 1112345678999 of one suit and any tile of it; closed |
| Suukantsu (`FourKongs`) | four kongs |
| Tenhou (`HeavenlyHand`) | East wins the dealt hand |
| Chiihou (`EarthlyHand`) | another seat wins on its first draw, before any claim or kong |

## Fu

Rounded up to the next 10, except the 25 of seven pairs [T].

| For | Fu |
|-----|----|
| Winning | 20 |
| A discard (or robbed kong) on a closed hand | 10 |
| A self-draw, the replacement tile of a kong too (not with pinfu) | 2 |
| An open pung: 2..8 / 1, 9, honours | 2 / 4 |
| A concealed pung | 4 / 8 |
| An open kong | 8 / 16 |
| A concealed kong | 16 / 32 |
| A pair of dragons, of the own or the round wind (a double wind: 4) | 2 |
| A wait in the middle of a chow, on its edge or on the pair | 2 |
| An open hand with no fu but the 20 | 10 more, so 30 |

A pinfu self-draw is 20 fu in all. Where the winning tile has several places in a hand, the place that scores the most is taken.

## Points, limits, payments

The score of a hand is its **base points**: fu x 2^(2 + han), up to the first limit [T].

| Limit | Han | Base points |
|-------|-----|-------------|
| Mangan | 5; or a base of 2000 or more (4 han from 40 fu, 3 han from 70 fu) | 2000 |
| Haneman | 6-7 | 3000 |
| Baiman | 8-10 | 4000 |
| Sanbaiman | 11-12 | 6000 |
| Yakuman | 13 and more, or a yakuman hand | 8000 per yakuman |

Each payment is the base points times its factor, rounded up to 100:

| Winner | Discard or robbed kong: the giver alone pays | Self-draw |
|--------|----------------------------------------------|-----------|
| East | 6 | each of the three pays 2 |
| Another seat | 4 | East pays 2, the other two 1 |

So a mangan is 8000 by a discard and 2000 + 4000 by a self-draw, for East 12000 and 4000 from each. Only the winners are paid: the other seats do not settle among themselves (in the classic they do), and several winners of one tile (below) settle nothing among themselves either. The end screen says the han, the fu or the limit's name and what the hand pays the winner, never the base points; after a drawn hand it names the draw and marks who waits.

The limit of a match under this preset (`limit` of the file) is above any hand, so it cuts nothing.

## The wall, dora, kongs and the last tile

As built; the switches and their exact procedure: `src/Mahjong/Rules/CLAUDE.md`, "The wall with dora" and the kong switches.

- **Wall:** the classic ring and dice, cut into 4 replacement tiles, the live wall (70 tiles after the deal) and a dead part of 5 dora and 5 ura indicators `*`. A replacement is refilled from the live tail, so each kong makes the live wall one tile shorter.
- **Dora:** one indicator is open at the deal and each kong adds one. A concealed kong opens its own at once; an added or a claimed one after the next discard, before anyone may claim it, or before the next replacement draw [T]. A robbed kong opens none. The ura indicators count only for a winner who declared.
- **Kongs:** at most 4 a hand over all seats `*`, and none without a live tile. A concealed or an added kong is declared only on a turn with a drawn tile, not right after a chow or a pung, and any own fourth tile may be added `*`. Only kokushi robs a concealed kong `*`.
- **A concealed kong lies open** [T]: every seat sees its tiles (`shownConcealedKong`), so the computer, the hints and the analyzer count them.
- **Last tile** `*`: with the live wall empty a discard is claimed only for mahjong and no kong is declared.

## Riichi, furiten and kuikae

As built; the switches and their exact procedure: `src/Mahjong/Rules/CLAUDE.md`, "The declaration", "Furiten" and "Kuikae".

- **Riichi** [T]: the calling-hand declaration, only on a waiting hand with no open meld (a concealed kong is fine), with a tile left to draw `*` and at least 1000 points (choice 11). The bet moves when the hand is settled ("The end of a hand"). The hand is then locked: only the drawn tile is discarded, nothing but a win is claimed, and a concealed kong is made only of the drawn tile and only when the waits stay the same and every reading of them has the three tiles as a pung `*`. A hand in furiten may declare.
- **Ippatsu** falls out of the declaration: a win before the seat's next own discard, with no claim and no kong of any seat in between.
- **Furiten** [T]: no ron, a robbed kong included, on a hand that waits on a tile it has discarded (one that was claimed away too), or after a winning tile has passed, until the seat's next discard; after riichi, to the end of the hand. A tile that completes the hand but gives no yaku passes too `*`. A self-draw is always open.
- **Kuikae:** right after a claimed chow or pung the seat may not discard the claimed tile, nor, for a chow taken at one end, the tile of the other end. A claim that would leave nothing else to discard is not offered `*`.

## Red fives

One five of each suit is red (choice 2), written `0p` `0s` `0m`. It is a five in every shape, wait, call, furiten and kuikae; only the face differs.

- **Han:** each red five a winner holds, melds and kongs included, is a dora (`RedDora`, apart from the indicators' `Dora`; one that an indicator points at counts in both).
- **Claims:** a seat that holds the red five and enough plain copies may claim with it or without it, and the two are different actions (`"red": true` in the control API). A kong takes it with the other copies.
- **Computer:** it never gives a red five away for nothing (a plain five is discarded before it, a claim lays it down), keeps it as a value tile among discards that rate the same, and weighs its han nowhere else.
- **Analyzer:** `0p` in any tile word of a position, `red` at the end of a `meld` line whose meld holds the red five (`docs/ev-analyzer.md`).

## The end of a hand

As built; the switches and their exact procedure: `src/Mahjong/Rules/CLAUDE.md`, "The end of a hand".

- **Riichi bet** [T]: 1000, paid when the hand is settled; a seat whose declaring discard is won on pays none. The winner takes the bets of the hand and those earlier drawn hands left; at a drawn hand they stay on the table for the next deal.
- **Honba** [W]: 300 on a discard or a robbed kong, 100 from each payer of a self-draw; how they are counted is in "The match".
- **Tenpai payments** [W]: at a drawn wall with 1 to 3 waiting seats, 3000 goes from the seats that do not wait to those that do, in equal parts. No yaku is asked. A wait whose copies all lie open counts, one on a tile the seat holds four of does not `*`.
- **Nagashi mangan**: a seat whose discards are all 1, 9 and honours, none claimed, is paid a mangan as a self-draw at a drawn wall. It replaces the tenpai payments, takes no honba and leaves the bets `*`.
- **Pao** (choice 15): the seat that fed the third dragon set or the fourth wind set of a daisangen or daisuushi. After a self-draw it pays all; after a discard it and the discarder pay halves; the honba are its own. It pays the whole hand, other yakuman of it too `*`. A third set closed by a concealed kong or in the hand makes nobody liable `*`.
- **Several winners** (choice 4): each is paid by the giver for its own hand, with its own pao. The bets and the honba go to the one nearest after the giver, and East keeps the deal when it is any of them.
- **Abortive draws** (choice 5) [T]: no tenpai payments and no nagashi, the bets stay.
  - nine different 1, 9 and honours on a seat's first turn with no meld on the table, when the seat calls it;
  - four equal winds as the first four discards, with no meld;
  - all four seats declared riichi;
  - four kongs of more than one seat;
  - three ron on one tile.

  The discard that makes four winds, four riichi or four kongs can be claimed only for a win `*`; with no win the hand ends there.

## The match

As built; the switches: `src/Mahjong/Rules/CLAUDE.md`, "The match", and `Match::EndsMatch` (`src/Mahjong/Game/Match.h`).

- **Start and length** [T] (choice 3): 25000 points a seat, East and South. A round wind is one deal per seat, and only a deal that passes counts, so a repeat makes the match longer.
- **Repeats** [T]: the dealer deals again after its win (as any of several winners), a drawn wall it waits at and an abortive draw; else the deal passes.
- **Honba** `*`: one more after every drawn hand and every win of the dealer, none after another seat's win.
- **The target and West** [T] (choice 13): when the last scheduled deal passes with no seat at 30000, one more wind is played, and it ends after the first hand that leaves a seat there, a repeat too `*`. It ends when its fourth deal passes, whatever the scores are `*`. An East match goes on into South the same way.
- **A score below 0** ends the match (choice 12) [T]; exactly 0 plays on.
- **The leading dealer** (choice 14) [T]: on the last scheduled deal a dealer that would deal again, is first and has 30000 ends the match, after a win or a tenpai draw and not after an abortive one `*`.
- **Places** [T]: equal scores rank by the starting order, the first dealer first. Bets left on the table at the end go to first place.
- **The bound:** the deal of number `kMaxDealsPerMatch` ends the match, so that repeats cannot go on for ever; no rule of riichi.

## The table

As built (`src/Mahjong/Table/CLAUDE.md`, `src/Mahjong/Components/CLAUDE.md`); the control state carries its public facts (`src/Mahjong/CLAUDE.md`, "Control API").

- **Tiles:** the red fives have faces of their own. Another seat's concealed kong lies with its outer tiles face down and the inner two face up. Beside the wall ring are the dora indicators, five places with backs for the closed ones, and the ura row under them once a declared winner takes it; the screen after a hand shows both.
- **On the table:** a stick for each declared seat, the honba and the bets of earlier hands in words, and "Furiten" by the viewer's own hand while it is in furiten.
- **The turn:** the declaration is "Riichi", nine terminals have a button of their own, a claim with the red five and one without are two buttons told apart by their pictures, and the tiles a locked hand or kuikae bars are veiled.
- **Words:** hints and the coach speak of riichi and yaku.
- **Statistics:** every winner of a hand has won it, at what the hand alone pays it (no bets, no honba), and the best hand says its han. Over all rules no score is averaged while numbers of this preset stand beside those of another scale.

## What the preset does not have yet

The computer players know riichi (`docs/bot-riichi.md`). The list below is what later work brings.

- **The computer** aims at no yaku of all pungs, three suits, the straight or the outside hands, and weighs no han or fu against speed (`docs/bot-riichi.md`, "Not aimed at").
- **Online:** a rating; rooms play the preset unrated.
