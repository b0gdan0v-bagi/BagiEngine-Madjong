# Components/ — the scene

The glue between the model and the engine's scene and UI. Pure logic lives in `../Table/` (read its `CLAUDE.md`); the node files, the string table and the UI style are in `config/` (`config/CLAUDE.md`).

- `MahjongTableComponent` (node `Table`) draws the table, plays the person seats, paces the computers, flies tiles, shows the hot-seat cover, swaps `Actions` / `ActionsCompact`. The engine's `minScale` is in output pixels, so before any canvas draws it writes `CanvasFloor(file's, TouchDensity)` to every `Screen` canvas (nothing else writes `_minScale`). It publishes `MakeTableRegions` to the canvases of `kRegionNodes` (only what changed); those nodes anchor to the regions and do not move with insets.
- `MahjongHudComponent` (node `Hud`): the HUD words and the modal screens.
- `MahjongBurstsComponent` (node `Bursts`): fires the particle bursts of the table ("The bursts").
- `MahjongHintsComponent` (node `Hints`): a pointer target above the table that **only watches**: it sees a press first (a shown note is cleared before the discard that makes the next one) and takes none.
- `MahjongUploadComponent` (node `Consent`): the glue of the tester upload (`../CLAUDE.md`, "Upload sink"). **Runs only where the page can post**, else does nothing (no screen, no file). Its first frame loads `upload.txt`, then sets the sink, the consent and the origin, in that order, then `Apply` and the take-over `game.ResumeUpload()` (`../CLAUDE.md`, "Upload buffer"); the modal question is up exactly while the consent is `Unasked`; the destructor flushes the sink.
- `MahjongOnlineComponent` (node `Online`): the online panel and the client, once per frame (`Online/CLAUDE.md`, "The screens"). A lobby seat shows its rating, and the own seat that it plays unrated. Its pad also types the tester's nickname. Escape is its own while `IsOnlineOpen()` or the pad is up. `SetupOnline` and `HomeOnline` are hidden together with no server address.
- `MahjongStatsComponent` (node `Stats`): the screen `Statistics` (`../Table/StatsText.h`) behind a button of `Options` or of Home (`HomeStats`; not under the form). `StatsSource` switches between this device's numbers and the online ones, whose first page, the rating, it asks a server for. Erasing takes both and asks first; its `Back` and the HUD's Escape take the question down before they close the screen.
- `MahjongSoundComponent` (node `Sound`): the cues of the table on screen, the click of every action and the player's level ("The sound" below).
- `MahjongTutorialComponent` (node `TutorialScreen`): the host of the engine's tutorial runner ("The tutorial" below).
- The node `BindingsHost` (the engine's `BindingsComponent`) runs `config/MahjongBindings.xml`: the close buttons are answered there, not by the HUD.

## Rules for every component

- Subscribe with `SubscribeInScene`, so nothing reacts while another scene is active; the exceptions are the application-wide events with plain `Subscribe`, so none is lost while another scene is active: `ConfigChangedEvent` (the table) and the table's `ApplicationCleanUpEvent` and `DeviceResetEvent`. The mouse is not subscribed to: the table and the hints are `PointerTargetComponent`s. Check `MahjongGame::GetActive()` and that a match is started.
- Change the game only through `TableSession`; a new match goes through `MahjongGame`; in a room an action goes by `OnlineClient::Act`. **The table draws only from the model; hints never act** (no `PerformPerson`, no `Reveal`, no version change).
- A button handler asks again what is on offer *now* and ignores an event that is not offered.
- Publish `UIVars` only when something changed: the key is `TableSession::Version()` plus the `UIStrings` version (a language switch rewords everything at the next draw). An unchanged frame must not move the `UIVars` version.
- `IsTablePaused()` stops everything on the table: clicks, action events, computer steps, the blink and flight clocks, the hints. A held tutorial table is not a pause: nobody plays on it, but it draws and runs its clocks.
- **Back is Escape:** both run `TakeEscape()` of the HUD or of the online component (a new screen goes there), which acts as the topmost screen's button. Each holds its Back handler only while such a screen is up. The lobby and the hot-seat cover take the press and stay; with nothing open the app quits (the owner's choice). Exception, also the owner's: on `Setup` or Home with `NothingToLose()` Back, not Escape, is left to the system, so it quits. Escape on the form goes to Home, on Home it closes the menu.
- Every component stays in the draw list (no `HasOnDraw()` false) and does its frame work in `OnDraw` / `OnTargetDraw`; the table and the hints would also go deaf, since `PointerTargetComponent::OnDraw` stamps the draw pass the pointer test asks for.
- **Colours are theme tokens.** The table rereads its `TablePalette` when the themes' version moved; the backs and wall stacks follow the theme (`BackSetOf`), the faces never do. A colour set in code is a token (`SetColorToken`); a mark colour is plain (`SetPlainColor`).

## The table (`MahjongTableComponent`)

**Draw order:** the rack under the viewer's hand is public, never gold; the turn backdrop of `CurrentSeat()` (in a claim window the discarder, never `Actor()`); flying tiles go in a second pass after every slot. A turned slot is drawn from `UprightRect(slot.rect)`; shadows and marks are on its **screen** rectangle. Shadows are the atlas's white square tinted (`WhiteRect()`; without an atlas plain rects), so that a tile does not end the batch. `GetLayout()` is the layout of the last draw, built for the **active view** (`Table/CLAUDE.md`) with the profile `TableProfileFor` gives the window.

**Table layout spec:** the component owns it, from the config `TableLayout`, offered at attach and on its `ConfigChangedEvent`; a spec that fails `CheckTableLayoutSpec`, or a file that does not parse, keeps the last good one. With none the table has no tiles and logs one `LOG_ERROR`. When an edit shows: `engine/src/Modules/BECore/Config/CLAUDE.md`, "Hot reload".

**No peeking:** while playing only the viewer's concealed tiles are face up; none under the hot-seat cover; all four once the hand is over **and while no seat is a person**. The marks follow the viewer (`Faces::seat`), not the hands face up, so a spectator has none. Bottom seat = `BottomSeat(session)`.

**Marks** are public data, gold unless said otherwise. Not gold: the wind bars (blue own wind, violet round wind, `WindMarkOf` of the viewer's `WindDoubles`, asked of the rules only when the session or the viewer moves), the dealer mark (red), `kClaimLostFrame` on a beaten claimer's plate. The keeps-waiting bars of the viewer's declared hand are **not tied to the Hints switch**. The chow frame shows the tiles of the hovered chow button, else of the only chow.

**Flights:** each draw keeps a `TableSnapshot`; all moves since the previous draw are one batch (`PlanFlights`). A flight carries no face: the same `drawSlot` draws it at `FlightRect`, so a back flies as a back and the marks travel with it. A win is no move, so the snapshot carries it: a mahjong on a discard flies into the winner's hand. A new batch lands the running flights; a new hand, match, viewer, shape or view size starts with none.

**Playing:** a person acts when `Playing`, the actor is a person, no cover, not paused.
- *Pointer:* **one** `PointerTargetComponent` for all tiles (slots, not nodes), shaped as the whole output window, so a press in the bar beside the view clears a selection. It is at the draw order of node `Table`, the first: a canvas above takes a press and a motion first. A touch or a pen turns the tap regime on.
- *Hover name:* only on a **face-up** tile (`TileOfSlot`, the draw's own rule: never a back, a wall stack or a tile in flight). The table **forgets** the pointer when paused, under the cover and on a touch or a pen; a canvas that takes the motion ends it through `OnPointerExit`.
- *Tap regime* (`Table/TapSelect.h`): once a touch or pen click was seen (sticky), or while a hand tile is under `minTouchSize`, the first click selects and the same tile again discards. The selection is dropped when its index, tile, turn, session version or hand differs, in a claim window, under the cover, paused or with the regime off; the `Declare` toggle and a refused discard keep it.
- *In a room* (`IsOnlineTable()`): every action goes through `Perform(game, action)`: online the server's listed action that equals it, sent by `OnlineClient::Act`; none listed (the view moved on) ignores the click. No computer is stepped; the buttons, the declare veil and the chow frame read the server's list (the viewer must be the actor), as a display hand lists nothing.
- *In the practice:* a person acts until the position is answered. The local, room, practice and tutorial sessions count apart, so **whatever is kept by `Version()` / `StartCount()` also keys the session** (and a click on a layout of another table is dropped).
- *In the tutorial:* the legal actions are narrowed to the script's one (`TutorialTable::Offered`) and performed through the table, so another tile and a pass change nothing. While it is held (`Held()`) neither a person nor a computer acts and no button shows; computers otherwise play at the usual pace, from the script.
- *Buttons:* made only when `ButtonsKey` moves, set **by name**, so both canvases follow.
- *Declare:* while on, non-declaring tiles are veiled and ignored; a discard, a frame where it is no longer offered, or a turn change clears it. A held tutorial table does not: the step that asks for the discard comes after the one that asked for the switch.
- *Frames:* the game runs on demand (`config/ApplicationConfig.xml`, `framePacing`). The table's clocks add up frame times, so `OnUpdate` asks for the next frame while one of them runs or a computer is to act (`ClockRuns`); a new clock joins it, or it stops when the pointer does.
- *Pace:* the player's speed scales the step, the flight time and the claim marks together; a claim window and the discard after it are one step. **A search seat thinks in the background** (`ComputerThinking`, `../CLAUDE.md`): the step begins at the start of the pause and is applied at its end, or when the answer arrives if later, never earlier; dropped when no computer acts any more, when the session, `Version()` or `StartCount()` moved, and with the component. After a refused action (a defect, logged once) no step begins until one of the two moves. On the manual clock the search ends in the frame.

**Action buttons:** two canvases hold the same buttons by name, and one is shown (`NeedsCompactActions`, which counts the bottom inset). `Actions` is a `SceneView` canvas in regions of the table; `ActionsCompact` is a `Screen` canvas with `minScale` on the bar under the table, plus a `HintButton` (`Actions` and `HintsButton` hide then). Why two: `config/CLAUDE.md`, "Touch size".

## The bursts (`MahjongBurstsComponent`)

The emitters are the child nodes of its node (`config/nodes/MahjongBursts.xml`); the component fires them for the table component's batch of events, as `Table/TableBursts` maps it. It only reads the game.

- **Layers:** a burst of the table lies over the tiles and under every canvas with words (the hints, the buttons, the HUD, the screens); the salute of a won hand lies over the score table and the confetti over the standings, both under `Setup`.
- **A burst waits** while the table is paused (a held tutorial table is no pause) and while a tile flies to its set or winning tile; its place is read from the layout of the frame it fires in.
- **A win bursts twice:** on the winning tile once it landed, then the salute over the score table when that opens (`HandOverHeld()`), so an ordinary win is seen too. No salute in the tutorial.
- **Another table** (`newTable`) removes what is alive and what waits. **Another viewer, shape, view size or profile** removes the live particles, whose places moved, and repeats nothing.
- **A win's strength** comes from the settled score, worked out only in the frame that fires; a room's from the server's settlement.
- **Every effect is one-shot:** a table at rest has no live particle, so no emitter draws or asks for frames.

## The HUD (`MahjongHudComponent`)

- **Words:** no turn word: the turn is the gold of a seat plate and the light of the centre panel. Seat plates and the centre panel are painted by the table; the HUD's labels carry words only, in the regions of the table. Plates are public: shown under the cover too.
- **Data fields:** `MoveLine` and `MatchOver` are shown by the machines of `config/MahjongBindings.xml` over the source `hudFacts` (`HudFacts`, public), which the HUD registers; it emits `HudFactsChangedEvent` from its draw. With no document both stay hidden. No computed visibility in C++.
- **In a room** (`IsOnlineTable()`): plates and sentences name the players (`SeatWho`); `newGameWord` reads `Leave room` and calls `OnlineClient::Leave()` once; the end of the table, not the click, opens `Setup`. `HandOverAction` sends the server's listed `next_hand`, disabled while none is listed; the score table is the server's settlement (a display hand cannot be scored). `MoveLine` says the lost connection while `Reconnecting`. **The own turn time** (`Online/CLAUDE.md`, "The turn limit") takes no region of its own: its countdown and the word that a computer moved are on `MoveLine` while a hand is played and in the ready check's row of the score table (a publish key of its own).
- **In the tutorial:** `HudMenu` and `HandOverAction` hide (the score table is only read) and their actions are ignored, so nothing leads around the script; Escape and Back skip it, and the offer over `Setup`, by `MahjongTutorialComponent::RequestSkip`.
- **`HudMenu`** names no table region, so `table.moveLine` ends left of it also where a phone's insets move it (`MahjongHudMenuTest`).
- **Save:** the HUD calls `FlushSave()` each frame (`../Save/CLAUDE.md`).
- **`Home`:** the root menu's first page, shown while `IsSetupOpen() && IsHomeOpen()` (the form while `!IsHomeOpen()`). `Play` is a quick start on the kept seats, levels, hands and chosen rules, never the form's pending choices; `Set up match` opens the form. Its `Rules` shows the chosen preset (a preview like the form's); the other pages open over it and give it back.
- **`Setup`:** the component keeps the pending choices (taken from the game when the form opens; a person's seat keeps its level) and applies them only on `Start`; `SetupClose` applies nothing. The rules are a preset, put into the settings whole (`ApplyPreset`, so `flowers` follows it) and kept as the choice (`ChooseRules`) once the match began. While `Continue` is offered the panel shows the saved match's rules; `Continue` changes no choice. The button beside the dropdown opens the rules screen over the panel on the pending preset: a preview the component drops when the screen closes, so the screen opened from `Options` shows the table's match.
- **`Options`:** its actions apply at once and only while it is open; an unknown theme id changes nothing. `Practice` hides in a room.
- **Review screen:** shown exactly while `ReviewOffered()`; while open `HandOver`, `HandOverAction` and `HudMenu` hide, and `MahjongNextHand` closes it first.
- **End screens:** `HandOver` has **no dim**: all hands stay face up and the plate covers no hand tile (bar the viewer's melds and bonus tiles in the landscape phone profile). Scores move only on `NextHand`. Both screens name the rules of the match on the table, the classic too (`FormatRulesInForce`; in a room the room's preset), in a band they share. **One hold:** `HandOver` waits while `HandOverHeld()`, one counter for two reasons, the longer one. A hand the table saw won, for the burst on the winning tile (not in the tutorial). A person's claim that lost to a mahjong in a window the table settled itself (never a control client's), for the flying tile. In a room `HandCoachRow` is the ready check and the own turn time; `MatchCoachRow` also holds the own rating (the tally then in its short words).

## The tutorial (`MahjongTutorialComponent`)

The node carries it **before** the engine's `TutorialOverlayComponent` (which drives the runner, dims, frames, gates the pointer and shows the plate), so within a frame its update comes after the overlay's. The game never calls the runner's `Update`; tools reach the runner by `tutorial_*`.

- **Host:** the situations `deal` (`OpenTutorial`, the table held; refused in a room) and `at` (`FastForward`); the facts are made again only when the session, its version, the language, the declare switch or the tap regime moved; a rect is empty while what it names is not on screen, so the overlay then blocks nothing. `move` is the hand tile of the scripted discard (the selected one, raised) or the button of the scripted action in the canvas shown.
- **The table** runs only under an active step without `confirm` of the guided hand and is held otherwise. A run that ended with the table it dealt ends the table (`Setup` opens); a table closed under a run (a control action, a room, `Setup`) stops the run, which stays unfinished. A table opened without a run is left alone.
- **The offer** is made over the Home that `IsTutorialOfferDue()` names (not over the form, which stops it), once the upload's question is settled, with no online panel. It is always a replay, so an offer left unanswered is shown again. `Next` or `?` completes it and the guided hand begins; `Skip`, Escape and Back decline it for good; Home closed under it stops it.
- **`?`** (`SetupTutorial`) and `HomeLearn` (both the action `MahjongTutorial`) play the guided hand from its start, whatever the progress.
- **Requests** (its action, `RequestSkip`) are only noted: a run connects and disconnects event subscriptions, which no delivery may do.
- **Lifetime:** the runner borrows the game's progress, so another game or none drops it. Without both configs (a test hands them in by `Use`) there is no runner and no offer.

## The sound (`MahjongSoundComponent`)

It never acts: each update plays `CuesOf` what changed in the hand on screen (`../Table/SoundCue.h`), whoever moved. **Another hand, match, table or game is taken silently** (a deal, `Continue`, a room joined mid-hand); several moves in one frame are one cue. Every `ActionEvent` clicks, a claim's button too; the click waits for the next update, so a button of the `Sound` row is heard at the level it chose.

- **The level** (`MahjongGame::GetSoundLevel()`) is written to the **master** of the audio manager only when the choice moved, so `audio_set` of a tool holds until then.
- **The clips** are `assets/sounds/<cue>.wav` (the table in `SoundCue.cpp`); how they were made: `artgen/CLAUDE.md`.

## The hints (`MahjongHintsComponent`)

Apply when `HintsApply(HintsActive(), IsTablePaused(), session)`. **In a room** the host decides (`hintsAllowed`); `HintsOn()` / `GetHintsMode()` stay the player's own choice. Everything comes from `ViewerTableView`, never another hand. **The coach of a room** has a ledger of its own, fed in `Perform` with the view from before the action once `OnlineClient::Act` took it. Never for a spectator or once the hand is over.

- **Advice** is a **switch** (kept across turns and matches, not saved): while on, every table the viewer acts on gets `AdviceFor(view)` once. A version or viewer change, hints off, a pause or the cover drops it.
- **The coach's card** (Coach) fills the wall ring; no input (a press inside, read by the component, takes the advice down). It shows the ledger's **note** while one is up, else the **advice** while the switch is on; in Coach `AdviceText` stays hidden. Published only when `CardKey` moved. The note goes on the next accepted action, a shown press, `Hint`, hand end, new match, pause, cover or a mode change.
- **Danger bars** sit between the wind bar and the keeps-waiting bar.
