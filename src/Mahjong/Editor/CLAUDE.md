# Editor/ — the cheats of the editor

Editor builds only: every file is whole under `#if BE_WITH_EDITOR`, so an editor web page has the tools and the shipped web build does not. The hook, the names and what the engine does with a command: `engine/.claude/rules/games-editor-tools.md`.

## Cheat commands

`MahjongEditorTools.cpp` registers them (`MahjongGame::RegisterEditorTools`) and reads the arguments. `MahjongEditorCheats` holds one function per command with typed arguments: the one path of a cheat, whoever asks for it. Each is a palette row `Mahjong: <title>` and a control method:

| Method | Parameters (`?`: optional) | Does |
|--------|----------------------------|------|
| `mahjong.deal` | `hand` (13 tiles in notation), `seat?`, `draws?`, `seed?` | the current hand dealt again: the seat (absent: the first person, else 0) is East and holds `hand`, then `draws` come in order; the rest of the wall is shuffled by `seed` |
| `mahjong.hand` | `number` (1 to the hands of the match), `seed?` | that hand, East unchanged, from a wall of `seed` |
| `mahjong.finish_hand` | none | plays the hand to its end |
| `mahjong.next_hand` | none | settles a finished hand and deals the next |
| `mahjong.finish_match` | none | plays and settles hands until the match is over |
| `mahjong.seat` | `seat` (0 to 3), `kind` (`person` or `computer`) | switches who plays a seat |

A success answers `{"phase", "seed", "version"}` of the local session. Errors: `no_active_model` in an online room or with no match; `invalid_params` for a bad value, which it names; `illegal_action` for a state that does not take the command. A refusal changes nothing.

- All act on the local match (`GetLocalSession()`). A success closes `Setup` (with it `Options` and the practice), the rules and the review, so that the table shows it.
- A cheated match is saved and logged as after `set_state` and never uploaded: **it replaces the match `Continue` offers** on this machine.
- `deal` and `hand` go through `StartSetState` (the `deal` form): settings, scores, seats and levels are kept and the computers run to the first person, so a computer East has moved already. Of a finished match `deal` deals the last hand. `seed` (absent: `TableSession::Seed()`) also seeds the computers and the next hands. The `hand` parameter of `deal` takes no bonus tile (the deal would replace it); one among the `draws` is laid open.
- `finish_hand` plays a person's seat by a computer of the default level through `PerformPerson`: the log says a person did it, and the coach counts those moves.
- `seat` replays the recorded events with the new `seats` (`set_state`, the `log` form), so the log file, the save and the next match's seats follow. The computers' random state starts anew and they run to the next person. An unrecorded match (the one dealt behind `Setup`) is refused; the kind a seat has already is a success that changes nothing, the screens included.
