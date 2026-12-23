# Editor/ — the cheats and the debug panel of the editor

Editor builds only: every file is whole under `#if BE_WITH_EDITOR`, so an editor web page has the tools and the shipped web build does not. The hook, the names and what the engine does with a command: `engine/.claude/rules/apps-editor-tools.md`.

## Cheat commands

`MahjongEditorTools.cpp` registers them (`MahjongGame::RegisterEditorTools`) and reads the arguments. `MahjongEditorCheats` holds one function per command with typed arguments: the one path of a cheat, whoever asks for it. Each is a palette row `Mahjong: <title>` and a control method:

| Method | Parameters (`?`: optional) | Does |
|--------|----------------------------|------|
| `mahjong.deal` | `hand` (13 tiles in notation), `seat?`, `draws?`, `seed?` | the current hand dealt again: the seat (absent: the first person, else 0) is East and holds `hand`, then `draws` come in order; the rest of the wall is shuffled by `seed` |
| `mahjong.hand` | `number` (1 to the hands of the match, an extra wind's included), `seed?` | that hand, East unchanged, from a wall of `seed` |
| `mahjong.finish_hand` | none | plays the hand to its end |
| `mahjong.next_hand` | none | settles a finished hand and deals the next |
| `mahjong.finish_match` | none | plays and settles hands until the match is over |
| `mahjong.seat` | `seat` (0 to 3), `kind` (`person` or `computer`) | switches who plays a seat |

A success answers `{"phase", "seed", "version"}` of the local session. Errors: `no_active_model` in an online room or with no match; `invalid_params` for a bad value, which it names; `illegal_action` for a state that does not take the command. A refusal changes nothing.

- All act on the local match (`GetLocalSession()`). A success closes `Setup` (with it `Options` and the practice), the rules and the review, so that the table shows it.
- A cheated match is saved and logged as after `set_state` and never uploaded: **it replaces the match `Continue` offers** on this machine. From the cheat on nothing of the match is counted in the statistics (`../CLAUDE.md`, "Statistics").
- `deal` and `hand` go through `StartSetState` (the `deal` form): settings, scores, honba, stakes, seats and levels are kept, the set and the wall are the rules' (the seed shuffles the indicators too) and the computers run to the first person, so a computer East has moved already. Of a finished match `deal` deals the last hand. `seed` (absent: `TableSession::Seed()`) also seeds the computers and the next hands. The `hand` parameter of `deal` takes no bonus tile (the deal would replace it); one among the `draws` is laid open.
- `finish_hand` plays a person's seat by a computer of the default level through `PerformPerson`: the log says a person did it, and the coach counts those moves.
- `seat` replays the recorded events with the new `seats` (`set_state`, the `log` form), so the log file, the save and the next match's seats follow. The computers' random state starts anew and they run to the next person. An unrecorded match (the one dealt behind `Setup`) is refused; the kind a seat has already is a success that changes nothing, the screens included.

## The debug panel's model

`MahjongDebugPanelModel` (an `IPanelModel`, no ImGui) is the local match as a reflected view and the cheats run from the view's own fields, through `MahjongEditorCheats`. `IPanelModel` and the panel interpreter are in `RuntimeModule`, so **an editor build links `MahjongModule` against it** (`CMakeLists.txt`), and with it everything that links the game, the room server and the tools included.

- `Update()` makes the view again only when the game, `Version()`, `StartCount()` or `IsOnlineTable()` moved, so a steady frame allocates nothing.
- `available` is false with no game, in an online room and before a match; the lines of the match are then empty. No tile of any seat is shown.
- Commands (`MahjongDebugCommands`): `mahjongDebug.deal`, `.hand`, `.finishHand`, `.nextHand`, `.finishMatch` and `.toggleSeat` (the argument is the seat, anything else does nothing). The answer to the last cheat is `status`, `failed` for a refusal, whose text is the cheat's.
- Inputs: `tiles`, `draws`, `dealSeat` (-1: the first person), `handNumber`, `wallSeed` (empty: the match's seed).

## The debug panel

`MahjongDebugPanel` draws `config/panels/MahjongDebugPanel.xml` over the model, inside the window the editor begins for the game's panel `debug`. **The game hosts the asset itself**, not the engine's `AssetPanelWidget`: that needs a line in a `WidgetsConfig.xml` of the game (which replaces the engine's whole list), and its loader refuses command ids outside the engine's table. The host checks the commands and the model's name with predicates of its own.

- The window is `Mahjong debug` (`###AppPanel/mahjong/debug`), in the Editor run mode only; the palette row `Mahjong: Panel Mahjong debug` shows and hides it.
- The first draw reads the asset. `ConfigChangedEvent` and `ConfigReloadFailedEvent` of it are applied at the next draw (hot reload); a bad file keeps the last good asset under its problems.
- Of the asset's window attributes only `width` and `height` count: the size of a window the ImGui settings do not know. The editor begins a game's panel too small for the controls and spends ImGui's first-use condition doing so, hence the host asks the settings.
- A click runs `RunCommand` of the model after the walk and is never an `EditorCommandEvent`.
- A headless client (`imgui_find`, `imgui_click`) finds a control by its label: `Deal`, `Go to hand`, `Finish hand`, `Next hand`, `Finish match`, the radios `First person` and `0` to `3`, the fields `##tiles`, `##draws`, `##wallSeed` and `##handNumber`; the four seat buttons share `##toggle` (`labelContains`), in seat order.
