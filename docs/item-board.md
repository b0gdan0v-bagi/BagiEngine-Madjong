# The table on the engine's item board

The table of `MahjongTableComponent`, drawn call by call, moves onto the engine's item board (`ItemBoardComponent`, `engine/src/Modules/BECore/Board/CLAUDE.md`): the owner's decision, below. **Every resting tile is on the board, behind a switch that is off by default**; flights, input, felt and panels are still the table's.

## Switching it on

`BAGI_MAHJONG_BOARD_HAND=1 build/macos-debug/bin/BagiMahjong`: the variable is read when the table is attached; unset or `0` is the game as it was. The board and its zones are the node `TileBoard` of `config/nodes/MahjongTable.xml`.

| On the board | Zone | Prefab (`config/nodes/`) |
|---|---|---|
| the viewer's hand, with its marks and the raised tile | a row | `MahjongHandTile` |
| the other three hands, as backs while hidden | a one-row grid each, turned at the side seats | `MahjongTile` |
| discard piles | a grid each, 6 columns | `MahjongTile` |
| melds and bonus tiles | a one-row grid per meld and per bonus row | `MahjongTile` |
| the wall's stacks | two rows and two one-column grids | `MahjongStack` |

A drawn tile from the wall and a winning discard from the pile fly into the viewer's hand by the board's moves. Every other tile in the air is drawn by the table and comes to the board once it has landed. The rack, the input, the hints and the hover name are the table's as before.

## Measured

A position late in a hand: seed 34 with flowers, seat 0 (the person) takes every pung and chow, else passes, and discards a fixed row of tiles until it is asked with 2 tiles left in the wall. On the table: 64 discards, 11 sets, the 8 bonus tiles, hands of 2, 7, 7 and 4 tiles and 9 stacks. Run from the repository root (`<0|1>` is the switch; macOS 26.2, Apple M4 Pro):

```bash
cmake --preset macos-release && python3 engine/tools/runlog/runlog.py build --preset macos-release --target BagiMahjong
position=(--call reset '{"seed": 34, "seats": "PCCC", "flowers": true}')
act() { position+=(--call perform_action "$1"); }
discard() { for tile in "$@"; do act "{\"type\": \"discard\", \"tile\": \"$tile\"}"; done; }
chow() { act "{\"type\": \"claim\", \"claim\": \"chow\", \"first\": \"$1\"}"; }
discard Nw; chow 6p; discard Ew; chow 2s; discard 3m 9s 8s 7s 6s Wd Gd 5s 8m; chow 4p; discard 4s 3s 9p 8s
act '{"type": "claim", "claim": "pung"}'; act '{"type": "discard", "tile": "7p", "declareCalling": true}'; discard 9m Sw Nw
BAGI_MAHJONG_SAVE_DIR= BAGI_MAHJONG_LOG_DIR= BAGI_MAHJONG_BOARD_HAND=<0|1> python3 engine/tools/perf/headless_frames.py \
  --exe build/macos-release/bin/BagiMahjong --backend <sdl-gpu|vulkan> "${position[@]}" --frames 600
# the software renderer: no --backend, and --warmup 4 --frames 8 --chunk 2
```

Per frame:

| Backend | Tiles | Draw calls | Primitives | Triangles | Texture switches | Batch breaks (texture / boundary / unbatched) | Geometry upload, bytes |
|---|---|---|---|---|---|---|---|
| `sdl-gpu` | table | 55 | 545 | 23798 | 12 | 54 / 1 / 0 | 778376 |
| `sdl-gpu` | board | 51 | 545 | 23798 | 12 | 50 / 1 / 0 | 778376 |
| `vulkan` | table | 55 | 545 | 23798 | 12 | 54 / 1 / 0 | 593576 |
| `vulkan` | board | 51 | 545 | 23798 | 12 | 50 / 1 / 0 | 593576 |
| software | table | 543 | 551 | 12502 | 19 | 0 / 0 / 9 | 353288 |
| software | board | 433 | 551 | 12502 | 19 | 0 / 0 / 20 | 371680 |

CPU time of a frame in milliseconds, 21 runs of 600 frames for each row, the switch off and on in turn, while other builds loaded the machine (load average 16 to 82 on 14 cores): one run says nothing, and the spread is wide. `cpuMs` is the whole CPU time, `workMs` the same without the present.

| Backend | Tiles | `cpuMs` median (min .. max) | `workMs` median (min .. max) |
|---|---|---|---|
| `sdl-gpu` | table | 1.27 (0.82 .. 4.21) | 0.41 (0.39 .. 1.22) |
| `sdl-gpu` | board | 1.08 (0.86 .. 7.02) | 0.42 (0.39 .. 1.11) |
| `vulkan` | table | 1.47 (0.41 .. 3.05) | 1.44 (0.37 .. 3.01) |
| `vulkan` | board | 1.42 (0.42 .. 11.58) | 1.38 (0.39 .. 11.49) |

Run by run (board less table, `cpuMs`) the board was slower in 12 of 21 on both GPU backends, by a median of +0.03 ms (`sdl-gpu`) and +0.10 ms (`vulkan`): no difference this machine could show. The scene's update takes about 0.01 ms more with the board.

The same quads are drawn either way, and on a GPU four draw calls fewer; the likely reason (inferred from the draw order, not traced): the table draws tile by tile, so an untextured mark breaks the atlas batch before the next tile, while the board draws by layer. **By these numbers, speed is no argument for or against.**

**Allocations: not measured.** The counters exist only in the profile build, which the agents do not make. `tests/MahjongTableAllocTest.cpp` has the cases for the switch (a person's turn, a table full late in a hand, the frames of a running board move), only syntax-checked:

```bash
cmake --preset macos-profile && python3 engine/tools/runlog/runlog.py build --preset macos-profile --target MahjongTests
build/macos-profile/bin/MahjongTests --gtest_filter='*Alloc*'
```

(`export PATH="$PWD/engine/.venv/bin:$PATH"` first if the generator misses `jinja2`.)

## Size

The position above is **135 items, some 920 nodes**: 124 plain tiles of 7 nodes each (two shadows, face, three marks and the root), 9 stacks of one, and 2 tiles of the viewer's hand of 23. A full hand of 14 adds 12 such tiles.

## How it differs on screen

Screenshots of the position above (software renderer, 1920 x 1080) look the same at a glance. The other table shapes and the flights were not looked at on screen; `tests/MahjongTableBoardTest.cpp` holds the rects of the four shapes and the phone profile.

- **Shadows** are thinner on small tiles, as an item is scaled whole (the table's are fixed in layout units), and lie under all faces: a tile drops no shadow on its neighbour (squeezed piles) or on the hand below the bonus row.
- **Marks scale with the tile.** The bar of a claimed tile and the frame of a pending discard are written twice the table's widths in `MahjongTile.xml`, so on the landscape table's small tiles they come out near the table's (the bar compared by eye, the frame not: no discard is pending in this position); on larger tiles they are wider. The marks of the viewer's hand are thicker where the hand's tile is larger (a phone).
- **Draw order:** the board is one block after the table, so a tile in the table's flight passes under the board's tiles, and nothing of the table can lie between two layers of an item.
- **A frame late:** a view cannot be shown during a draw, while what a button under the pointer frames is known only there.
- **The row of the viewer's hand re-centred** by a change of the layout does not slide: a zone that moves places its resting items at once.

## `board_state`

The control API reads the table off the board with no code of the game. One of the 135 items of the position above (its fields `grabbed` and `marks` left out):

```json
{"centre": {"x": 96.0, "y": 680.0}, "face": "4p", "index": 0, "key": 13, "moving": false,
 "size": {"height": 64.0, "width": 48.0}, "states": ["keeps"], "visible": true, "zone": "HandBottom"}
```

A hidden tile is named by its place, so neither its key nor its face says what it is. A grid zone that holds a tile carries `bounds`; the rows (the viewer's hand, two sides of the wall) have no width, so none.

## Flights

`PlanFlights` against the board's moves. Both ends of a move must be zones of **one** board, which the whole table now is.

| Flight of the table | On the board |
|---|---|
| draw, wall to the viewer's hand | done, from the zone `Source`; `from` / `fromIndex` can now name the stack |
| win on a discard, pile to the viewer's hand | done, the same way |
| an opponent's draw, every discard | not yet: a move between two zones; for a hand of backs the game must give the key of the slot it leaves from (the table takes the middle one) |
| claimed tile, pile to meld; the other tiles, hand to meld; kongs | not yet: moves between zones; the same choice of backs |
| turn and size on the way | the board does both |
| a second batch while one flies | the board sends each item on from where it is; the table ends the first flights. Not compared by eye |
| pause of the table | held: the board is given a very large duration scale (`kHeldDurationScale`), so its moves stand where they are and go on at the next normal one; it keeps asking for frames meanwhile |
| landing | `IsMoving()` and `itemArrived`; the bursts, the score table's hold and the blink of a new set would ask the board |

## What it gives, what it costs

Gives:

- The look of an item and the places of zones are data in node files. What must be computed (sizes and positions from the layout's solver, which marks a tile has) stays in code, which here is nearly all of it.
- `board_state` for the control API and QA: faces, zones, marks and positions without game code.
- Gestures (`ItemGesturesComponent`): drag and drop, and hit tests from the items themselves. They would not replace the table's rules: `HitHandTile` is forgiving (the strip under the hand counts, the nearest tile wins) and the tap regime selects before it discards, so both stay in the game.
- Moves, arrivals and view states made by the engine.

Costs: about 900 lines of C++ (`Components/MahjongTableBoard`, `Table/TableBoardView`) while the table's own draw stays beside it until the switch goes; nodes by the hundred against a few draw calls; a second place for mark colours and sizes (a test holds the colours to `UiPalette.h`); the publication outside the draw and its frame of delay; a zero-allocation comparison of views kept by the game. A discard takes two publications (one without the tile, then the moves of the rest), as a key that leaves a view whose items move stays until the moves land.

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
