# Table/ — the scene as pure functions

Everything here is plain C++ over the model, a `TableView` or a `UIStrings&`: no scene, no renderer, no engine services, so the tests need none (the XML reader takes a pugixml node and knows no `ConfigManager`). The components in `../Components/` draw and publish what these functions return.

## Files

What a header does is in the header; this table keeps only the contracts.

| File | Contract |
|------|----------|
| `TableLayout*`, `TableSolver`, `TableRegions` | the table as rectangles and its named regions (below) |
| `TileAtlas.h`, `EmblemAtlas.h` | cells by arithmetic; must match `tools/make_tiles.py` / `tools/make_emblems.py` (change both together). A theme changes the backs and wall stacks, never the faces. `WhiteRect()`: the atlas's solid white, for a flat colour that stays in the atlas's batch |
| `TablePalette`, `UiPalette.h` | the colours the table paints itself, from tokens of `config/UIThemes.xml` (a missing token is `kMissingTokenColor`); the marks are constants, since they sit on tiles no theme changes. The UI style: `config/CLAUDE.md`, "UI style" |
| `TableLook` | the felt pixels; no random generator, so the same every run |
| `SeatName`, `SeatPlates` | **the one definition** of how a seat is named (`SeatWho`: every sentence that names a seat takes one), of the seat at the bottom (`BottomSeat`) and of whose turn it is (`TurnSeat`). What the table marks a seat with is `MakeSeatPlateFacts` (no strings: asked in every frame); `SeatPlateText` and `CenterPanelText` are the HUD's words only |
| `HintCard` | the coach's card; numbers from `Game/ComputerExplain.h` or the note, never a plural form: a number follows a colon |
| `Coach` | `CoachLedger` records only while enabled and with one person at the table |
| `HandReview` | replays a match log with an `IReplayWatcher`, so a view is the live one and no other seat's hand is read; the last hand by default, finished or not; a log that does not replay gives its `ReplayError` |
| `PracticePuzzle`, `PracticeSession` | only a clear best discard (`IsClearBest`), never against a declared opponent or near seven pairs; all the seat cannot see is masked. The one answer is a plain discard; right means no coach's note |
| `DangerMarks` | none unless an opponent has declared and the viewer is to discard |
| `Hints`, `CallingMarks` | `AdviceFor` is a Normal `ComputerPlayer` with `kAdviceSeed`, so the advice is the same each time for the same view |
| `AnimationSpeed.h` | the base times are the Normal ones |
| `HudFacts` | phases and `Moves()` only, no seat and no tile, so a HUD value cannot peek; a field added comes with its test |
| `HudValues` | pure, its own `ValueLinkScope`; the root refuses an unknown key and a second `<context>`, errors name document, field and path; an unnamed value stays a `Const` false; a document with an error is never used |
| `TileFlights` | `FlightRect` is the screen rectangle the marks follow; `kTileFlightSeconds` must stay below `kComputerStepSeconds` |
| `TileHover` | `TileOfSlot` is **the draw's own rule** (none for a back): no peeking |
| `TouchRegime.h` | `TouchDensity` is the density the rules divide by (on a phone the display scale); every rule takes the size of the **active view** (default: the landscape one), the profile is for `Landscape` and `Wide` only; the compact-row constants must match the scene file (`MahjongTableScreenTest`) |

## Rules

- **No peeking.** Hints, marks and advice read only `MakeTableView(hand, viewer)` or public data (the rules, open melds, the pile, declarations, `Moves()`), never another seat's hand or the live wall.
- **The table's rules, never the classic:** what a button's sentence (`HintKey`), a wind mark or a coach's line says follows the rules of the match on the table. A wind mark is what the rows of its score table double (`WindDoublesOf`).
- **The coach judges by the chooser's own pieces** (`ExplainAdvice`, `RateDiscards`, `WaitingDiscards`, `RateKong` / `KongIsNoWorse`, `RateClaims`), never a second rule, and only on the view the person had before the action (`IPersonMoveObserver`): equal numbers agree, so the note never blames a tie. The advice that ends the hand (`DeclareWin`, a mahjong claim) differs from everything else. The tally keys a hand like `MahjongTableComponent::SeenHand` (`HandKeyOf`; change both together); a hand nobody moved in has no tally. `FormatCoachTally` is empty with no match move and gives the match only with no move in the hand.
- **Words:** one key with `{placeholders}` per sentence; word order belongs to the translation, never pieces joined in code. Rules pages never retype a number or a button word: numbers are placeholders filled from the settings of the table's match (a named constant for what no setting changes), button words come from `WordOf`. What they say of the bonus tiles follows `MahjongSettings::flowers`, the tile set on the table (turned on by the option too), never `RuleSet::flowers`. A sentence that some settings make false gets a key that takes its place or is left out (`kLineVariants` in `RulesText.cpp`; a new rule switch adds its rows there and its field to `GiveSameRulesPages`, else an open screen keeps the old text), and what cannot score is not listed.

## The table layout

`MakeTableLayout` gives slots (screen rectangles with a role, seat, index, rotation) and zones. The layout knows no tile; the component maps `index` to tiles.

- **The zones are data.** `config/TableLayout.xml` (how to edit it: `config/CLAUDE.md`) is read into a `TableLayoutSpec`. A zone is fractions of the design view of its shape, snapped to a quarter unit, so the float noise of a fraction never reaches a tile. **No tile size is written down:** `TableSolver.h` takes the largest integer width (height at the atlas proportions) that fits the zone for the most the rules let it hold (a side seat's zone must hold the turned tile). So a zone is never too small for its tiles, a larger one gives a larger tile, and `minTileW` refuses a file that would solve smaller. An overlong discard pile squeezes inside its block (a zone never grows).
- **Who builds, who checks.** The builder is pure and takes the spec; none is kept here (the table component holds the one of the screen: `Components/CLAUDE.md`). `CheckTableLayoutSpec` builds the worst table for every shape and viewer (the phone profile too); `OfferTableLayoutSpec` judges a file against the spec in use and hands out a new one only when it reads, is sound and differs, so a bad edit leaves the last good spec.
- **Named numbers that stay in code** are each held to the file by a test (`kViewerHandTileW/H` because the touch rules use them). **The scene files rely on the regions** (`TableRegions.h`), never on numbers of the layout: the zone regions (plates by screen position, `table.centerPanel`, `table.wall`) follow every edit of the file; the free regions (`<Free>`, in every shape; Wide borrows Landscape's) are held by the check inside the view and clear of every tile of the worst-case table. An element names one with `region=`.
- **Four shapes** (`TableShape`), each a view with a design size and its own `viewVariants` entry in `config/SceneConfig.xml`; the one rule is `ShapeOfView` (a size that is not positive is landscape). The layout is built in the shape's design and fitted uniformly, centred.
  - **Landscape**: the base geometry.
  - **Wide**: Landscape shifted by `kWideWingWidth` per side, not a second geometry: the tiles do not grow, the wings are free ground.
  - **Narrow**: Landscape's sides and middle with the viewer's side laid out as the phone profile does (the 14 tiles one row); no profile.
  - **Portrait**: from the top, the top seat, a band of the opponents' discard blocks with the side columns at the edges, the plates, the wall ring, the viewer's discards, free ground for the canvases, the viewer's plate, bonus row, meld row and hand. Every opponent's tile is no smaller than in landscape; the viewer's hand is one row of desktop-size tiles, so on a phone the tap rule (`UsesTapToSelect`) is what makes it playable. No profile.
- **Touch rules** (`TouchRegime.h`) take the view's size; why there are two action canvases: `Components/CLAUDE.md`. A node file's `minScale` is window units per canvas unit (`CanvasFloor`).
- `SeatPosition(viewer, seat)`: 0 bottom (the viewer), 1 right, 2 top, 3 left. `claimEdge` marks the claimed tile of an open meld and the side facing the seat it came from.
- **The side seats are turned** (`rotation` 270 right / 90 left), so each reads upright for its player; the top seat and the wall stay upright (the owner's decision). `rect` is always the screen rectangle (marks, hit tests and `claimEdge` use it); `UprightRect` is what a draw takes. The side columns are the squeeze of the table: the right discard block, the `Hint` label, the side plates, the score table and the move line all depend on them, so the side hands are smaller than the top one. A side strip runs top to bottom for both seats; a side discard block is the block turned (rows run the way the seat reads, row 0 at the outer side). The top hand is not centred: it starts right of the hints' `WaitPanel`, its bonus tiles right of its melds, left of the `Rules` button.
- Discards: a block per seat, `kDiscardsPerRow` a row, extra rows squeezed. The wall: a ring of `ceil(Remaining() / 2)` stacks filled clockwise (a simplification; the physical break is not tracked).
- **The phone profile** (Landscape and Wide only; default desktop, byte-identical to the table without it): `TableProfileFor` gives it to a window where the desktop hand tile is under the touch minimum, with a hand tile just wide enough, at most `kPhoneHandTileMaxW` (the input is clamped to `kViewerHandTileW..kPhoneHandTileMaxW`). A window too small for the minimum gets the maximum. Only the viewer's side changes (its zones are the `Phone` element of the file): the hand one row resting on the rim, bonus tiles and melds one row above it, the bottom discard block lower with rows that squeeze sooner, the bottom plate up to where the tallest hand tile starts; its label in `MahjongSeatPlates.xml` stays on it. A canvas on the table in a phone window must be checked against that layout, not the desktop one.
- `centerPanel` is the inside of the wall ring, the same for every viewer, and holds no slot. `HitHandTile` is forgiving: the viewer's hand strip down to the bottom of the fitted table, not raised with a selected tile; the tile nearest in x wins, the later on a tie. The bonus row and the melds are outside it.
