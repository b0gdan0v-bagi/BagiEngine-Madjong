# The table on the engine's item board

Every tile of the table, at rest or in the air, is an item of the engine's item board (`ItemBoardComponent`, `engine/src/Modules/BECore/Board/CLAUDE.md`), and the tap on the hand and the hover name are the board's gestures: the owner's decision, below. What lies under the tiles is elements of a canvas, and no component draws the table by hand ("What the table is made of"). The board and its zones are the node `TileBoard` of `config/nodes/MahjongTable.xml`; a table node without them shows no tile and logs one `LOG_ERROR`.

## What is on the board

| On the board | Zone | Prefab (`config/nodes/`) |
|---|---|---|
| the viewer's hand, with its marks and the raised tile | a row | `MahjongHandTile` |
| the other three hands, as backs while hidden | a one-row grid each, turned at the side seats | `MahjongTile` |
| discard piles | a grid each, 6 columns | `MahjongTile` |
| melds and bonus tiles | a one-row grid per meld and per bonus row | `MahjongTile` |
| the wall's stacks | two rows and two one-column grids | `MahjongStack` |
| the dora indicators (rules with a dora wall), the ura under them | one grid of 5 columns | `MahjongTile` |
| the riichi sticks (rules with a stake), over the wall ring | a one-item grid per screen position, turned at the side seats | `MahjongRiichiStick` |

## What the table is made of

| Part | What does it |
|---|---|
| felt, rim, lip, centre panel, seat plates with their marks and emblems, rack, the marks under the tiles (the turn, the acting seat, the blink of a new set, the calling frame) | elements of the canvas of the node `TableGround`, which `MahjongTableGroundComponent` publishes places to, shows, hides and blinks |
| the layout, the flights and the publication to the board | `MahjongTableModel`, a plain class of the table component |
| the person's input and the screen words | `MahjongTableComponent`, which draws nothing |
| the computers' steps and the score table's hold | `MahjongPaceComponent` |
| the words on the panels, buttons, hints, bursts | canvases and components of their own |

## Input

`TileBoard` carries an `ItemGesturesComponent` with two rules. The game keeps the choice of the tile and what a tap does with it:

- **Tap** from the zone `HandStrip` (no items; its rect is the forgiving strip under and around the hand, `HandStripOf`). The action `MahjongTapHand` makes the table pick the tile by the point of the press (`HitHandTile`) and apply the tap regime.
- **Hover** marks the item under the pointer with the state `hover`, which every item prefab declares with no look. The table names the marked tile when its face is up and it is at rest.
- `MahjongPointerWatchComponent`, on a node below the board's, is asked before the gestures: it sees the presses and motions that reach the board, takes none, and gives the table the point and whether it was a touch or a pen. A press off the hand clears the selection by the table's own target, which does nothing else with a press.

## Speed and size

The board was compared with a draw of the same tiles call by call on a table full late in a hand (macOS, Apple M4 Pro): the same quads, four draw calls fewer on both GPU backends (the likely reason, inferred from the draw order: a board draws by layer, so an untextured mark does not break the atlas batch between two tiles), no difference in the CPU time of a frame that the machine could show, and about 0.01 ms more in the scene's update. **Speed is no argument for or against.**

**Allocations: not measured.** The counters exist only in the profile build, which the agents do not make. `tests/MahjongTableAllocTest.cpp` has the cases (a person's turn, a table full late in a hand, a running move, a claimed set in flight, a tile selected by a tap, a pointer at rest on a tile), only syntax-checked:

```bash
cmake --preset macos-profile && python3 engine/tools/runlog/runlog.py build --preset macos-profile --target MahjongTests
build/macos-profile/bin/MahjongTests --gtest_filter='*Alloc*'
```

(`export PATH="$PWD/engine/.venv/bin:$PATH"` first if the generator misses `jinja2`.)

That full table (64 discards, 11 sets, 8 bonus tiles, hands of 2, 7, 7 and 4 tiles, 9 stacks) is **135 items, some 920 nodes**: 124 plain tiles of 7 nodes each (two shadows, face, three marks and the root), 9 stacks of one, and 2 tiles of the viewer's hand of 23. A full hand of 14 adds 12 such tiles.

## On screen

`tests/MahjongTableBoardTest.cpp` holds the rects of the four table shapes and the phone profile.

- **Shadows** are thinner on small tiles, as an item is scaled whole, and lie under all faces: a tile drops no shadow on its neighbour (squeezed piles) or on the hand below the bonus row.
- **Marks scale with the tile.** The bar of a claimed tile and the frame of a pending discard are written twice `kClaimedEdgeWidth` and `kPendingMargin` in `MahjongTile.xml`, so on the landscape table's small tiles they come out near those widths; on larger tiles they are wider. The marks of the viewer's hand are thicker where the hand's tile is larger (a phone).
- **Draw order:** the board is one block after the ground canvas, so nothing of the ground lies between two layers of an item. A tile in the air lies over every mark of a resting one (`flightLayer`).
- **A tap acts at the release**; sliding off the hand strip before it cancels, and so does a release after the game has moved on.
- **A second batch of flights** leaves the first running.
- **The hover name follows the tile,** not the point: a row that closes up under a resting pointer takes the name along, and a tile that lands under one is named only after the pointer moves.
- **A frame late:** a view cannot be shown during a draw, while what a button under the pointer frames is known only there.
- **The row of the viewer's hand re-centred** by a change of the layout does not slide: a zone that moves places its resting items at once.

## `board_state`

The control API reads the table off the board with no code of the game. One item of the full table above (its fields `grabbed` and `marks` left out):

```json
{"centre": {"x": 96.0, "y": 680.0}, "face": "4p", "index": 0, "key": 13, "moving": false,
 "size": {"height": 64.0, "width": 48.0}, "states": ["keeps"], "visible": true, "zone": "HandBottom"}
```

A hidden tile is named by its place, so neither its key nor its face says what it is. A grid zone that holds a tile carries `bounds`; the rows (the viewer's hand, two sides of the wall) have no width, so none.

## Flights

`PlanFlights` says what flies and from where; the tile itself is a move of the board. Both ends of a move must be zones of **one** board, which the whole table is.

| What moves | How |
|---|---|
| draws, discards, claims, kongs, a win on a discard | an item new to the board starts at the zone and index of the slot the flight leaves (`from` / `fromIndex`); a hand of backs is left from its middle slot. One move rule serves every pair of zones |
| turn and size on the way | the board does both |
| the batch | planned against the table the board was last given, not the last draw, so it is given once |
| another hand, viewer, shape or view size; flights off | the running moves land and nothing flies |
| pause of the table | held: the board is given a very large duration scale (`kHeldDurationScale`), so its moves stand where they are and go on at the next normal one; it keeps asking for frames meanwhile |
| landing | `FliesTo` asks the board whether the items still move; the bursts, the hover name, the score table's hold and the blink of a new set follow it |

## What it gives, what it costs

Gives:

- The look of an item and the places of zones are data in node files. What must be computed (sizes and positions from the layout's solver, which marks a tile has) stays in code, which here is nearly all of it.
- `board_state` for the control API and QA: faces, zones, marks and positions without game code.
- Gestures (`ItemGesturesComponent`): tap and hover, and drag and drop should the game want it. They do not replace the table's rules: `HitHandTile` is forgiving (the strip under the hand counts, the nearest tile wins) and the tap regime selects before it discards, so both stay in the game.
- Moves, arrivals and view states made by the engine.

Costs: about 1,100 lines of C++ (`Components/MahjongTableBoard`, `Components/MahjongPointerWatchComponent`, `Table/TableBoardView`); nodes by the hundred for what are a few draw calls; mark colours and sizes written in the prefabs and in the ground's node beside `UiPalette.h` (tests hold the colours to it); the publication outside the draw and its frame of delay; a zero-allocation comparison of views kept by the game. A discard takes two publications (one without the tile, then the moves of the rest), as a key that leaves a view whose items move stays until the moves land.

No engine change was needed for what looked like gaps:

| Gap | What does it |
|---|---|
| a view state offset that scales with the slot | a state that writes the place of a child node of the prefab |
| dropping one key at once in a view that moves others | two publications: a view that moves nothing releases a gone key at once |
| a hold for a board's moves (a pause that does not land them) | `SetDurationScale()` with a very large finite scale; an engine call would only save the frames a held move asks for |
| the point and the pointer kind of a gesture (`ItemGesture` carries neither) | a pointer target below the board's node that takes nothing; an engine field would replace it |
| a tap on the space between and around the items | a zone with no items over that space, the source of the only tap rule |
| a hover without a motion | nothing: the mark moves only with the pointer (above) |

The wall needs no ring zone either: it is rows and grids (above).

## The decision

The owner's, 2026-12-22: **move the whole table onto the engine's bricks**, so that the table is assembled from the engine's components and data, not kept as big components of its own beside them. The order, each slice with its tests:

1. what the board seemed to lack (an offset that scales, dropping a key at once, a hold for moves);
2. the CPU time of a frame, then the discards and the wall;
3. melds and bonus tiles;
4. the other hands;
5. flights and input;
6. felt and panels, and the computers' steps and the score table's hold out of the table component.

All six steps are done: the board is the only way the table shows and takes its tiles, and the table component draws nothing of the table.

Flights come late because a move needs both ends on one board. Allocations (`macos-profile`) are measured on the owner's word only.
