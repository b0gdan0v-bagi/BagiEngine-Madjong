# The table on the engine's item board

The table of `MahjongTableComponent`, drawn call by call, moves onto the engine's item board (`ItemBoardComponent`, `engine/src/Modules/BECore/Board/CLAUDE.md`): the owner's decision, below. A prototype moved **the viewer's hand only**; this page records what it measured and how far the board's zones and moves reach for the rest.

## Switching the prototype on

`BAGI_MAHJONG_BOARD_HAND=1 build/macos-debug/bin/BagiMahjong`: the variable is read when the table is attached; unset or `0` is the game as it was. The item prefab is `config/nodes/MahjongHandTile.xml`, the board and its zones are the node `TileBoard` of `config/nodes/MahjongTable.xml`.

With it on, the board draws every resting tile but the other seats' hands: the viewer's concealed tiles with their marks, the discard piles, the melds, the bonus tiles and the wall (prefabs `config/nodes/MahjongTile.xml` and `MahjongStack.xml`; a grid per pile, meld and bonus row, rows and columns for the sides of the wall), and flies a drawn tile from the wall and a winning discard from the pile into the hand. Everything else is the table's as before: the other hands, the rack, the input, the hints, the hover name, and every other flight, a discard's too: a pile tile comes to the board once the table has landed it.

## Measured

One position: the deal of seed 1 with one person, who is asked about a chow (13 tiles, two of them framed). `<0|1>` is the switch; the commands are run from the repository root on a `macos-debug` build of this branch (macOS, Apple silicon). Times are not listed: a Debug build's times are no measurement.

```bash
BAGI_MAHJONG_SAVE_DIR= BAGI_MAHJONG_LOG_DIR= BAGI_MAHJONG_BOARD_HAND=<0|1> python3 engine/tools/perf/headless_frames.py \
  --exe build/macos-debug/bin/BagiMahjong --backend <sdl-gpu|vulkan> --call reset '{"seed": 1, "seats": "PCCC"}' --frames 600
# the software renderer (no --backend): a Debug frame of it takes about half a second, so few frames and small steps
#   ... --call reset '{"seed": 1, "seats": "PCCC"}' --warmup 4 --frames 8 --chunk 2
```

Per frame:

| Backend | Hand | Draw calls | Primitives | Triangles | Texture switches | Batch breaks (texture / boundary / unbatched) | Geometry upload, bytes |
|---|---|---|---|---|---|---|---|
| `sdl-gpu` | table | 40 | 346 | 27704 | 15 | 39 / 1 / 0 | 879136 |
| `sdl-gpu` | board | 38 | 346 | 27704 | 15 | 37 / 1 / 0 | 879136 |
| `vulkan` | table | 40 | 346 | 27704 | 15 | 39 / 1 / 0 | 674128 |
| `vulkan` | board | 38 | 346 | 27704 | 15 | 37 / 1 / 0 | 674128 |
| software | table | 346 | 354 | 12086 | 24 | 0 / 0 / 3 | 350552 |
| software | board | 346 | 354 | 12086 | 24 | 0 / 0 / 3 | 350552 |

The board draws the same quads as the table did, and on a GPU two draw calls fewer. The likely reason (inferred from the draw order, not traced call by call): the table draws tile by tile, so the untextured frame on a marked tile breaks the atlas batch before the next tile; the board draws by layer (all shadows, all faces, all marks). The software renderer does not batch, so it shows no difference. **By these counts, rendering is no argument.**

**Allocations: not measured.** The counters exist only in the profile build, which the agents do not make. `tests/MahjongTableAllocTest.cpp` has two cases for the switch (a person's turn in both languages, the frames of a running board move); they were only syntax-checked:

```bash
cmake --preset macos-profile && python3 engine/tools/runlog/runlog.py build --preset macos-profile --target MahjongTests
build/macos-profile/bin/MahjongTests --gtest_filter='*Alloc*'
```

(`export PATH="$PWD/engine/.venv/bin:$PATH"` first if the generator misses `jinja2`.)

### CPU time of a frame

The same position in `macos-release`, the hand prototype as merged (Apple M4 Pro, macOS 26.2). 21 runs of 600 frames for each row, the switch off and on in turn, while other builds loaded the machine (load average 49 to 89 on 14 cores): one run says nothing, and the spread is wide. `cpuMs` is the whole CPU time of a frame, `workMs` the same without the present, both in milliseconds.

| Backend | Hand | `cpuMs` median (min .. max) | `workMs` median (min .. max) |
|---|---|---|---|
| `sdl-gpu` | table | 1.20 (0.68 .. 1.63) | 0.64 (0.43 .. 0.86) |
| `sdl-gpu` | board | 1.26 (0.67 .. 1.59) | 0.68 (0.43 .. 0.87) |
| `vulkan` | table | 0.58 (0.31 .. 0.98) | 0.50 (0.28 .. 0.80) |
| `vulkan` | board | 0.65 (0.32 .. 1.04) | 0.54 (0.29 .. 0.80) |

Run by run (board less table), `sdl-gpu` shows no difference (median -0.02 ms of `cpuMs`, the board slower in 8 of 21) and `vulkan` a small one (median +0.04 ms, slower in 15 of 21). The scene's update takes about 0.005 ms more with the board. This is one hand of 13 items at rest: it says little about a full table, some 1100 nodes.

```bash
cmake --preset macos-release && python3 engine/tools/runlog/runlog.py build --preset macos-release --target BagiMahjong
BAGI_MAHJONG_SAVE_DIR= BAGI_MAHJONG_LOG_DIR= BAGI_MAHJONG_BOARD_HAND=<0|1> python3 engine/tools/perf/headless_frames.py \
  --exe build/macos-release/bin/BagiMahjong --backend <sdl-gpu|vulkan> --call reset '{"seed": 1, "seats": "PCCC"}' --frames 600
```

### What `board_state` answers

The control API reads the hand off the board with no code of the game. From the running game on the position above (one of the 13 items, shortened: its fields `grabbed` and `marks` are left out; the zones `HandBottom` and `Source` hold 13 and 0):

```json
{"centre": {"x": 336.0, "y": 680.0}, "face": "2m", "index": 5, "key": 77, "moving": false,
 "size": {"height": 64.0, "width": 48.0}, "states": ["chow"], "visible": true, "zone": "Hand"}
```

The zones carry no `bounds` there, because the prototype gives them no width.

## Size

| | |
|---|---|
| Nodes per tile of the hand | 23 (two shadows, the face, the marks); about 300 for a hand |
| Nodes for a full table on the board | **estimated**, not built: about 1100 at most (the hand as above; some 130 other tiles of 4 to 6 nodes each: two shadows, face, a mark or two) |
| Added by the prototype (without tests and docs) | about 610 net lines of C++ (`Components/MahjongTableBoard`, `Table/TableBoardView`, the table component, `TileFlights`) and 275 of XML |
| Table code a move of the hand would remove | about 50 lines: the viewer's marks in the draw, the wind bar, the raised tile. The other seats' hands stay until they move too, and the marks are still worked out in C++ for the view |

## The hand: what was tried

Matched (`tests/MahjongTableBoardTest.cpp`): every hand slot of the layout in the four table shapes and the phone profile; the marks, the backs under the hot-seat cover and the selected tile; in the landscape table the draw flight from the wall and the winning flight from a turned pile, with the table's duration, ease and animation speed. A screenshot of the measured position (software renderer) looks the same with the switch off and on; the flights and the other shapes were not looked at on screen.

Did not match, or needed a way round:

- **The raised tile** is the view state `raised`, which writes the `y` of `Body`, the child of the prefab that holds the whole tile. A state's own offset is in board units, which do not scale with the slot; a child's place is in the prefab's units, so the rise grows with the tile.
- **A discard** takes two publications: one without the tile, then the moves of the rest. A key that leaves a view whose items move stays until the moves land, so with one publication the tile would lie in the hand while the table flies it to the pile.
- **The row re-centred** by a change of the layout does not slide: a zone that moves places its resting items at once.
- **Draw order:** the board is one block after the table. A tile in the table's flight passes under the board's hand tiles, and nothing of the table can lie between two layers of the hand.
- **Marks and shadows scale with the tile**; the table's scale with the view. On a phone, where the tile is larger, the board's frames and shadows are thicker.
- **A frame late:** a view cannot be shown during a draw, while what a button under the pointer frames is known only there, so such a change needs one more frame.
- The mark and shadow colours are written again in the prefab; a test holds them to `UiPalette.h`.

## The rest of the table (from the layout code, not tried)

The layout's solver finds the tile sizes, so it stays; game code would write each zone from it, as the prototype does.

| Part | Board | Note |
|---|---|---|
| Discards | a `GridZoneComponent` per seat (6 columns, `rows` of the layout, 5 by default) | its row squeeze is the table's. A side seat: the zone node turned, with a flip. The frame behind a pending discard is a node under the item's own face. Shadows lie under all items, so squeezed rows lose the shadow of one row on the next |
| Wall | no stock zone fits: `RingZoneComponent` is an ellipse, the wall a rectangle of cells | two rows and two one-column grids, the game mapping a stack to a side; a stack is one item. `StackZoneComponent` is not needed |
| Melds | no stock zone: groups with a gap, squeezed as a whole | a zone per meld, or a layout of the game derived from `ItemZoneComponent`. The claimed tile is marked by a bar on one edge (not turned): a state per edge |
| Bonus tiles | a `RowZoneComponent` with a width | |
| Side and top hands | rows of backs, the side ones on a turned node | a strip runs top to bottom on both sides, so one side counts its indices backwards |
| Four shapes, phone profile | zones written from the layout | tried for the hand only |

## Flights

`PlanFlights` against the board's moves. Both ends of a move must be zones of **one** board, so flights between parts need the whole table on it (the prototype's `Source` zone stands in for the wall and the pile).

| Flight of the table | On the board |
|---|---|
| draw, wall to hand | done (`from`); with the wall on the board, `fromIndex` names the stack. An opponent's draw the same, as a back |
| win on a discard, pile to hand | done |
| discard, hand to pile | a move between two zones; for a hand of backs the game must give the key of the slot it leaves from (the table takes the middle one) |
| claimed tile, pile to meld; the other tiles, hand to meld; kongs | moves between zones; the same choice of backs |
| turn and size on the way | the board does both |
| a second batch while one flies | the board sends each item on from where it is; the table ends the first flights. Not compared by eye |
| pause of the table | held: the board is given a very large duration scale (`kHeldDurationScale`), so its moves stand where they are and go on at the next normal one; it keeps asking for frames meanwhile |
| landing | `IsMoving()` and `itemArrived`; the bursts, the score table's hold and the blink of a new set would ask the board |

## What it gives, what it costs

Gives:

- The look of an item and the places of zones are data in node files. What must be computed (sizes and positions from the solver, which marks a tile has) stays in code, which here is nearly all of it.
- `board_state` for the control API and QA: faces, zones, marks and positions without game code.
- Gestures (`ItemGesturesComponent`): drag and drop, and hit tests from the items themselves. They would not replace the table's rules: `HitHandTile` is forgiving (the strip under the hand counts, the nearest tile wins) and the tap regime selects before it discards, so both stay in the game.
- Editor preview of zones; of no use while the game writes the zones.
- Moves, arrivals and view states made by the engine.

Costs: more code than it removes; some 20 nodes a tile against a few draw calls; a second source of truth for marks and colours; the publication outside the draw and its frame of delay; a zero-allocation comparison of views kept by the game.

No engine change is needed for what looked like gaps:

| Gap | What does it |
|---|---|
| a view state offset that scales with the slot | a state that writes the place of a child node of the prefab |
| dropping one key at once in a view that moves others | two publications: a view that moves nothing releases a gone key at once |
| a hold for a board's moves (a pause that does not land them) | `SetDurationScale()` with a very large finite scale; an engine call would only save the frames a held move asks for |

The wall needs no ring zone either: it is rows and grids (above).

## The decision

The owner's, 2026-12-22: **move the whole table onto the engine's bricks**, so that the table is assembled from the engine's components and data, not kept as big components of its own beside them. The order, each slice with its tests:

1. what the board seemed to lack (an offset that scales, dropping a key at once, a hold for moves);
2. the CPU time of a frame, then the discards and the wall;
3. melds and bonus tiles;
4. the other hands;
5. flights and input;
6. felt and panels, the computers' steps and the score table's hold, and last the removal of the table's draw and of the switch.

Flights come late because a move needs both ends on one board. Allocations (`macos-profile`) are measured on the owner's word only.
