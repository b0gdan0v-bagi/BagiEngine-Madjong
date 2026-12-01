# Components/ — the scene

The glue between the model and the engine's scene and UI. Pure logic lives in `../Table/` (read its `CLAUDE.md`); the node files, the string table and the UI style are in `config/` (`config/CLAUDE.md`).

- `MahjongTableComponent` (node `Table`) draws the table, plays the person seats, paces the computers, flies tiles, shows the hot-seat cover, swaps `Actions` / `ActionsCompact`. The engine's `minScale` is in output pixels, so before any canvas draws it writes `CanvasFloor(file's, TouchDensity)` to every `Screen` canvas (nothing else writes `_minScale`). It publishes `MakeTableRegions` to the canvases of `kRegionNodes` (only what changed); those nodes anchor to the regions and do not move with insets.
- `MahjongHudComponent` (node `Hud`): the HUD words and the modal screens.
- `MahjongHintsComponent` (node `Hints`): a pointer target above the table that **only watches**: it sees a press first (a shown note is cleared before the discard that makes the next one) and takes none.
- `MahjongUploadComponent` (node `Consent`): the glue of the tester upload (`../CLAUDE.md`, "Upload sink"). **Runs only where the page can post**, else does nothing (no screen, no file). Its first frame loads `upload.txt`, then sets the sink, the consent and the origin, in that order; the modal question is up exactly while the consent is `Unasked`; the destructor flushes the sink.
- `MahjongOnlineComponent` (node `Online`): the online panel and the client, once per frame (`Online/CLAUDE.md`, "The screens"). Its pad also types the tester's nickname. Escape is its own while `IsOnlineOpen()` or the pad is up.

## Rules for every component

- Subscribe with `SubscribeInScene`, so nothing reacts while another scene is active; the exceptions are the application-wide events with plain `Subscribe`, so none is lost while another scene is active: `ConfigChangedEvent` (the HUD and the table) and the table's `ApplicationCleanUpEvent` and `DeviceResetEvent`. The mouse is not subscribed to: the table and the hints are `PointerTargetComponent`s. Check `MahjongGame::GetActive()` and that a match is started.
- Change the game only through `TableSession`; a new match goes through `MahjongGame`; in a room an action goes by `OnlineClient::Act`. **The table draws only from the model; hints never act** (no `PerformPerson`, no `Reveal`, no version change).
- A button handler asks again what is on offer *now* and ignores an event that is not offered.
- Publish `UIVars` only when something changed: the key is `TableSession::Version()` plus the `UIStrings` version (a language switch rewords everything at the next draw). An unchanged frame must not move the `UIVars` version.
- `IsTablePaused()` stops everything on the table: clicks, action events, computer steps, the blink and flight clocks, the hints.
- Every word is a key (`text="{#key}"` in the scene, `Tr` in code).
- **Back is Escape:** both run `TakeEscape()` of the HUD or of the online component (a new screen goes there), which acts as the topmost screen's button. Each holds its Back handler only while such a screen is up. The lobby and the hot-seat cover take the press and stay (a stray one gives up no seat, shows no hand); with nothing open the app quits (the owner's choice). Exception, also the owner's: on `Setup` with `NothingToLose()` Back, not Escape, is left to the system, so it quits.
- Every component stays in the draw list (no `HasOnDraw()` false) and does its frame work in `OnDraw` / `OnTargetDraw`; the table and the hints would also go deaf, since `PointerTargetComponent::OnDraw` stamps the draw pass the pointer test asks for.
- **Colours are theme tokens.** The table rereads its `TablePalette` when the themes' version moved; the felt texture is made again for a new renderer, a new felt colour or a lost GPU device; the backs and wall stacks follow the theme (`BackSetOf`), the faces never do. A colour set in code is a token (`SetColorToken`); a mark colour is plain (`SetPlainColor`).

## The table (`MahjongTableComponent`)

**Draw order:** the rack under the viewer's hand is public, never gold; the turn backdrop of `CurrentSeat()` (in a claim window the discarder, never `Actor()`); flying tiles go in a second pass after every slot. A turned slot is drawn from `UprightRect(slot.rect)`; shadows and marks are on its **screen** rectangle. Shadows are the atlas's white square tinted (`WhiteRect()`; without an atlas plain rects), so that a tile does not end the batch: an untextured draw between two tiles ends it. `GetLayout()` is the layout of the last draw, built for the **active view** (`Table/CLAUDE.md`) with the profile `TableProfileFor` gives the window.

**Table layout spec:** the component owns it, from the config `TableLayout`, offered at attach and on its `ConfigChangedEvent`; a spec that fails `CheckTableLayoutSpec`, or a file that does not parse, keeps the last good one. With none the table has no tiles and logs one `LOG_ERROR`; a test hands it one (`UseLayoutSpec`). When an edit shows: `engine/src/Modules/BECore/Config/CLAUDE.md`, "Hot reload".

**No peeking:** while playing only the viewer's concealed tiles are face up; none under the hot-seat cover; all four once the hand is over **and while no seat is a person**. The marks follow the viewer (`Faces::seat`), not the hands face up, so a spectator has none. Bottom seat = `BottomSeat(session)`.

**Marks** are public data, gold unless said otherwise. Not gold: the wind bars (blue own wind, violet round wind, `WindMarkOf` of the viewer's `WindDoubles`, asked of the rules only when the session or the viewer moves), the dealer mark (red), `kClaimLostFrame` on a beaten claimer's plate. The keeps-waiting bars of the viewer's declared hand are **not tied to the Hints switch**. The chow frame shows the tiles of the hovered chow button, else of the only chow.

**Flights:** each draw keeps a `TableSnapshot`; all moves since the previous draw are one batch (`PlanFlights`). A flight carries no face: the same `drawSlot` draws it at `FlightRect`, so a back flies as a back and the marks travel with it. A win is no move, so the snapshot carries it: a mahjong on a discard flies into the winner's hand. A new batch lands the running flights; a new hand, match, viewer, shape or view size starts with none.

**Playing:** a person acts when `Playing`, the actor is a person, no cover, not paused.
- *Pointer:* **one** `PointerTargetComponent` for all tiles (slots, not nodes), shaped as the whole output window, so a press in the bar beside the view clears a selection. It is at the draw order of node `Table`, the first: a canvas above takes a press and a motion first. A touch or a pen turns the tap regime on.
- *Hover name:* only on a **face-up** tile (`TileOfSlot`, the draw's own rule: never a back, a wall stack or a tile in flight). The table **forgets** the pointer when paused, under the cover and on a touch or a pen; a canvas that takes the motion ends it through `OnPointerExit`.
- *Tap regime* (`Table/TapSelect.h`): once a touch or pen click was seen (sticky), or while a hand tile is under `minTouchSize`, the first click selects and the same tile again discards. The selection is dropped when its index, tile, turn, session version or hand differs, in a claim window, under the cover, paused or with the regime off; the `Declare` toggle and a refused discard keep it.
- *In a room* (`IsOnlineTable()`): every action goes through `Perform(game, action)`: online the server's listed action that equals it, sent by `OnlineClient::Act`; none listed (the view moved on) ignores the click. No computer is stepped; the buttons, the declare veil and the chow frame read the server's list (the viewer must be the actor), as a display hand lists nothing.
- *In the practice:* a person acts until the position is answered. The local, room and practice sessions count apart, so **whatever is kept by `Version()` / `StartCount()` also keys the session** (and a click on a layout of another table is dropped).
- *Buttons:* made only when `ButtonsKey` moves, set **by name**, so both canvases follow.
- *Declare:* while on, non-declaring tiles are veiled and ignored; a discard, a frame where it is no longer offered, or a turn change clears it.
- *Pace:* the player's speed scales the step, the flight time and the claim marks together; a claim window and the discard after it are one step. **A search seat thinks in the background** (`ComputerThinking`, `../CLAUDE.md`): the step begins at the start of the pause and is applied at its end, or when the answer arrives if later, never earlier; dropped when no computer acts any more, when `Version()` or `StartCount()` moved, and with the component. After a refused action (a defect, logged) no step begins until one of the two moves, so it is not logged every frame. With the manual clock the search runs to its end inside the frame.

**Action buttons:** two canvases hold the same buttons by name, and one is shown (`NeedsCompactActions`, which counts the bottom inset). `Actions` is a `SceneView` canvas in regions of the table; `ActionsCompact` is a `Screen` canvas with `minScale` on the bar under the table, plus a `HintButton` (`Actions` and `HintsButton` hide then). Why two: a `SceneView` canvas has the table's fit as its scale and no floor, so it alone cannot meet the touch minimum (`config/CLAUDE.md`, "Touch size").

## The HUD (`MahjongHudComponent`)

- **Words:** no turn word: the turn is the gold of a seat plate and the light of the centre panel. Seat plates and the centre panel are painted by the table, their marks from `MakeSeatPlateFacts`; the HUD's labels carry words only, in the regions of the table. Plates are public: shown under the cover too.
- **Data fields:** `MoveLine` and `MatchOver` are shown by `config/MahjongHudValues.xml` over `HudFacts` (public), read at attach and on its `ConfigChangedEvent`. A faulty file keeps the values in use; a missing one at the start leaves both hidden. No computed visibility in C++.
- **In a room** (`IsOnlineTable()`): plates and sentences name the players (`SeatWho`); `newGameWord` reads `Leave room` and calls `OnlineClient::Leave()` once; the end of the table, not the click, opens `Setup`. `HandOverAction` sends the server's listed `next_hand`, disabled while none is listed; the score table is the server's settlement (a display hand cannot be scored). `MoveLine` says the lost connection while `Reconnecting`.
- **`HudMenu`** names no table region, so in the landscape and wide tables `table.moveLine` ends left of the row also where a phone's insets move it (`MahjongHudMenuTest`).
- **Save:** the HUD calls `FlushSave()` each frame (`../Save/CLAUDE.md`).
- **`Setup`:** the component keeps the pending choices (taken from the game when the panel opens; a person's seat keeps its level) and applies them only on `Start`; `SetupClose` applies nothing. `flowers`, `limit` and `startingScore` are never changed here.
- **`Options`:** its actions apply at once and only while it is open; an unknown theme id changes nothing. `Practice` hides in a room.
- **Review screen:** shown exactly while `ReviewOffered()`; while open `HandOver`, `HandOverAction` and `HudMenu` hide, and `MahjongNextHand` closes it first. Its actions are ignored while it is closed.
- **End screens:** `HandOver` has **no dim**: all hands stay face up and the plate covers no hand tile (except the viewer's melds and bonus tiles in the landscape phone profile). Scores move only on `NextHand`. **One hold:** when a person's claim lost to a mahjong in a window the table settled itself, `HandOver` waits while `HandOverHeld()` (the plate must not cover the flying tile). Coach tally rows fit inside the fixed plate heights; in a room `HandCoachRow` is the ready check.

## The hints (`MahjongHintsComponent`)

Apply when `HintsApply(HintsActive(), IsTablePaused(), session)`. **In a room** the host decides (`hintsAllowed`); `HintsOn()` / `GetHintsMode()` stay the player's own choice. Everything comes from `ViewerTableView`, never another hand. **The coach of a room** has a ledger of its own, fed in `Perform` with the view from before the action once `OnlineClient::Act` took it. Never for a spectator or once the hand is over.

- **Advice** is a **switch** (kept across turns and matches, not saved): while on, every table the viewer acts on gets `AdviceFor(view)` once. A version or viewer change, hints off, a pause or the cover drops it.
- **The coach's card** (Coach) fills the wall ring; no input (a press inside, read by the component, takes the advice down). It shows the ledger's **note** while one is up, else the **advice** while the switch is on; in Coach `AdviceText` stays hidden. Published only when `CardKey` moved. The note goes on the next accepted action, a shown press, `Hint`, hand end, new match, pause, cover or a mode change.
- **Danger bars** sit between the wind bar and the keeps-waiting bar.
