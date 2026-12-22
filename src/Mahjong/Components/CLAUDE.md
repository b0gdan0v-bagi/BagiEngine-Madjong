# Components/ — the scene

The glue between the model and the engine's scene and UI. Pure logic lives in `../Table/` (read its `CLAUDE.md`); the node files, the string table and the UI style are in `config/` (`config/CLAUDE.md`).

- `MahjongTableComponent` (node `Table`) draws the felt, gives the tiles and their flights to the item board, plays the person seats, shows the hot-seat cover, swaps `Actions` / `ActionsCompact`. Before any canvas draws it writes `CanvasFloor(file's, TouchDensity)` to every `Screen` canvas (`minScale` is in output pixels). It publishes `MakeTableRegions` to the canvases of `kRegionNodes` (only what changed).
- `MahjongTableGroundComponent` (node `TableGround`, a child of `Table`): the panels and the marks under the tiles ("The ground canvas").
- `MahjongPaceComponent` (node `Table`, draws nothing): the computers' steps and the score table's hold ("The pace and the hold").
- `MahjongHudComponent` (node `Hud`): the HUD words and the modal screens.
- `MahjongBurstsComponent` (node `Bursts`): fires the particle bursts of the table ("The bursts").
- `MahjongHomeStageComponent` (node `HomeStage`): Home's 3D table (`../Table/HomeStage.h`). In the update, never in a draw (a node's visibility cannot change there): on a change of `HomeStageOn()` it shows the 3D root and swaps Home's `Backdrop` and `StageMotif` for `Shield`; while on it fits the table into the laid-out `Stage`, the backdrop (tinted with the theme's `stageBackdrop`) to the output and the sun's shadow box to the table (a moved fit asks one more frame) and paints the canvases of layers 1 to 28 at `_opacity` 0 (`Setup` and the pages over Home are never touched); the table draws nothing and no burst fires then. The turning and the entrance ask for frames only while something moves.
- `MahjongHomeTurnComponent` (node `HomeTurn`; why it sits right above `Home`: `config/CLAUDE.md`): the drag that turns the stage's table. Its shape is only Home's laid-out `Stage` rect (empty while the stage is off or a variant hides `Stage`). The left button (a touch is one) begins the drag, release or a closed Home ends it; a second finger goes on to Home.
- `MahjongHintsComponent` (node `Hints`): a pointer target above the table that **only watches**: it sees a press first (a shown note is cleared before the discard that makes the next one) and takes none.
- `MahjongUploadComponent` (node `Consent`): the glue of the tester upload (`../CLAUDE.md`, "Upload sink"). **Runs only where the page can post**, else does nothing (no screen, no file). Its first frame loads `upload.txt`, sets the sink, the consent and the origin in that order, then `Apply` and `game.ResumeUpload()`; the modal question is up exactly while the consent is `Unasked`; the destructor flushes the sink.
- `MahjongOnlineComponent` (node `Online`): the online panel and the client, once per frame (`Online/CLAUDE.md`, "The screens"). Escape is its own while `IsOnlineOpen()`. `SetupOnline` and `HomeOnline` are hidden together with no server address.
- `MahjongStatsComponent` (node `Stats`): the screen `Statistics` (`../Table/StatsText.h`) behind a button of `Options` or of Home (`HomeStats`; not under the form). `StatsSource` switches this device's numbers and the online ones. Erasing takes both and asks first.
- `MahjongSoundComponent` (node `Sound`): the cues of the table on screen, the click of every action and the player's level ("The sound" below).
- `MahjongTutorialComponent` (node `TutorialScreen`): the host of the engine's tutorial runner ("The tutorial" below).
- The node `BindingsHost` (the engine's `BindingsComponent`) runs `config/MahjongBindings.xml`: the close buttons are answered there, not by the HUD.

## Rules for every component

- Subscribe with `SubscribeInScene`, so nothing reacts while another scene is active; the exceptions are the application-wide events with plain `Subscribe`, so none is lost while another scene is active: `ConfigChangedEvent` (the table), `ApplicationCleanUpEvent` (the table and the ground), `DeviceResetEvent` (the table). The mouse is not subscribed to: the table and the hints are `PointerTargetComponent`s. Check `MahjongGame::GetActive()` and that a match is started.
- Change the game only through `TableSession`; a new match goes through `MahjongGame`; in a room an action goes by `OnlineClient::Act`. **The table draws only from the model; hints never act** (no `PerformPerson`, no `Reveal`, no version change).
- A button handler asks again what is on offer *now* and ignores an event that is not offered.
- Publish `UIVars` only when something changed: the key is `TableSession::Version()` plus the `UIStrings` version (a language switch rewords everything at the next draw). An unchanged frame must not move the `UIVars` version.
- `IsTablePaused()` stops everything on the table: clicks, action events, computer steps, the blink and flight clocks, the hints. A held tutorial table is not a pause: it draws and runs its clocks.
- **Back is Escape:** both run `TakeEscape()` of the HUD or of the online component (a new screen goes there), which acts as the topmost screen's button. Each holds its Back handler only while such a screen is up. The lobby and the hot-seat cover take the press and stay. Exception (the owner's): on `Setup` or Home with `NothingToLose()` Back is left to the system (it quits). Escape on the form goes to Home, on Home it closes the menu.
- Every component stays in the draw list (no `HasOnDraw()` false) and does its frame work in `OnDraw` / `OnTargetDraw` (bar `MahjongHomeStageComponent`, above, and `MahjongPaceComponent`, which draws nothing and works when the table calls it); the table and the hints would also go deaf, since `PointerTargetComponent::OnDraw` stamps the draw pass the pointer test asks for.
- **Colours are theme tokens.** The table rereads its `TablePalette` when the themes' version moved; the backs and wall stacks follow the theme (`BackSetOf`), the faces never do. A colour set in code is a token (`SetColorToken`); a mark colour is plain (`SetPlainColor`).

## The table (`MahjongTableComponent`)

**Draw order:** the felt (the table's draw), the ground canvas, the tile board. `GetLayout()` is the layout of the last draw, built for the **active view** (`Table/CLAUDE.md`) with the profile `TableProfileFor` gives the window.

**The tiles on the item board** (`docs/item-board.md`): `MahjongTableModel` (plain class) lays the table out, plans the flights and publishes the `BoardView` through `MahjongTableBoard` to `TileBoard`, one block of draw order after the table (flying tiles on a layer above); the table component hands it the person's choices (`TableChoices`) and draws no tile. Published at the end of `OnUpdate` (no view can be shown in a draw), so a draw that sees the board stale asks one more frame. Flights: the model's class comment; the blink and the hold start at the landing (`FliesTo`). A table pause holds the moves; another hand, viewer, shape or view size lands them. A node `Table` without the board or one of its zones logs one `LOG_ERROR`, shows no tile and waits for no landing.

**The board's input:** a tap on the hand is `TileBoard`'s gestures (a rule on the zone `HandStrip`, `kTapHandAction`, no click sound), at the release. A gesture has neither its point nor the pointer's kind, so `MahjongPointerWatchComponent`, a child of `TileBoard` and so asked first, notes them; the table picks the tile and applies the tap regime, only at the session version of the press. Its own press path then only clears.

**Table layout spec:** the component owns it, from the config `TableLayout`, offered at attach and on its `ConfigChangedEvent` (a bad file: `Table/CLAUDE.md`). With none the table has no tiles and logs one `LOG_ERROR`.

**No peeking:** while playing only the viewer's concealed tiles are face up; none under the hot-seat cover; all four once the hand is over **and while no seat is a person**. The marks follow the viewer (`Faces::seat`), so a spectator has none. Bottom seat = `BottomSeat(session)`.

**The ground canvas** (`TableGround`): the component draws nothing itself. At each draw, after the table's, it publishes the zones `table.*` of the panels and the regions `ground.*` of the rack, the panel's turn light and dealer mark, the turn backdrop of `CurrentSeat()` (in a claim window the discarder, never `Actor()`), the blink of the set just laid and the calling frames, empty for a mark that is not there (an unpublished region fills the parent). A plate's marks are shown by `style.visible`; code sets the emblem cells and ring tints (a sprite holds a reference of its own, dropped at cleanup). The group `Match` hides with no started match, the canvas under Home's 3D table. It follows `Moves()` and the settled claim windows and runs the two blink clocks.

**Marks** are public data, gold unless said otherwise; the rack is public too, never gold. Not gold: the wind bars (`WindMarkOf` of the viewer's `WindDoubles`), the dealer mark (red), `kClaimLostFrame` on a beaten claimer's plate. The keeps-waiting bars of a declared hand are **not tied to the Hints switch**. The chow frame shows the tiles of the hovered chow button, else of the only chow.

**Playing:** a person acts when `Playing`, the actor is a person, no cover, not paused.
- *Pointer:* the table's own `PointerTargetComponent`, shaped as the whole output window, only clears a selection on a press off the hand (also in the bar beside the view), sees a touch or a pen (the tap regime) and counts motions. It is at the draw order of node `Table`, the first: a canvas above takes a press and a motion first. A tile is taken by the board's tap and named by its hover.
- *Hover name:* only on a **face-up** tile at rest (`TileOfSlot`: never a back, a wall stack or a tile in flight), the item a hover rule marked (`kHoverState`), so a row closing up takes the name along until the pointer moves. None while paused, under the cover or after a touch or pen motion; the mark is dropped in the update.
- *Tap regime* (`Table/TapSelect.h`): once a touch or pen click was seen (sticky), or while a hand tile is under `minTouchSize`, the first click selects and the same tile again discards. The selection is dropped when its index, tile, turn, session version or hand differs, in a claim window, under the cover, paused or with the regime off.
- *In a room* (`IsOnlineTable()`): every action goes through `Perform(game, action)`: online the server's listed action that equals it, sent by `OnlineClient::Act`; none listed (the view moved on) ignores the click. No computer is stepped; the buttons, the declare veil and the chow frame read the server's list.
- *In the practice:* a person acts until the position is answered. The local, room, practice and tutorial sessions count apart, so **whatever is kept by `Version()` / `StartCount()` also keys the session** (and a click on a layout of another table is dropped).
- *In the tutorial:* the legal actions are narrowed to the script's one (`TutorialTable::Offered`) and performed through the table, so another tile and a pass change nothing. While it is held (`Held()`) neither a person nor a computer acts and no button shows.
- *Buttons:* made only when `TableAnswerKey` moves, set **by name**, so both canvases follow.
- *Declare:* while on, non-declaring tiles are veiled and ignored; a discard, a frame where it is no longer offered, or a turn change clears it.
- *Frames:* the game runs on demand (`config/ApplicationConfig.xml`, `framePacing`), and the clocks of the table, the ground and the pace add up frame times: each asks for the next frame while one of its own runs or a computer is to act; a new clock joins one of the two.

## The pace and the hold (`MahjongPaceComponent`)

It subscribes to nothing: the table's update calls it **before** the board is given the table and **after**, so a computer's action is on the board in the update that makes it. A hold is let go only after: a person's action sets one between updates, and it would end with the tile not yet on the board. The player's speed scales the step and the hold too. A search seat thinks in the background (`ComputerThinking`, `../CLAUDE.md`).

**Action buttons:** two canvases hold the same buttons by name, and one is shown (`NeedsCompactActions`, which counts the bottom inset). `Actions` is a `SceneView` canvas in regions of the table; `ActionsCompact` is a `Screen` canvas with `minScale` on the bar under the table, plus a `HintButton` (`Actions` and `HintsButton` hide then). Why two: `config/CLAUDE.md`, "Touch size".

## The bursts (`MahjongBurstsComponent`)

The emitters are the child nodes of its node (`config/nodes/MahjongBursts.xml`); the component fires them for the table component's batch of events, as `Table/TableBursts` maps it. It only reads the game.

- **Layers:** a burst of the table lies over the tiles and under every canvas with words (the hints, the buttons, the HUD, the screens); the salute of a won hand lies over the score table and the confetti over the standings, both under `Setup`.
- **A burst waits** while the table is paused (a held tutorial table is no pause) and while a tile flies to its set or winning tile; its place is read from the layout of the frame it fires in.
- **A win bursts twice:** on the winning tile once it landed, then the salute over the score table when that opens (`HandOverHeld()`), so an ordinary win is seen too. No salute in the tutorial.
- **Another table** (`newTable`) removes what is alive and what waits. **Another viewer, shape, view size or profile** removes the live particles and repeats nothing.
- **Every effect is one-shot:** a table at rest has no live particle: no draw, no frame asked.

## The HUD (`MahjongHudComponent`)

- **Words:** no turn word: the turn is the gold of a seat plate and the light of the centre panel, which the ground canvas paints; the HUD's labels carry words only. Plates are public: shown under the cover too.
- **Data fields:** `MoveLine` and `MatchOver` are shown by the machines of `config/MahjongBindings.xml` over the source `hudFacts` (`HudFacts`, public), which the HUD registers; it emits `HudFactsChangedEvent` from its draw. With no document both stay hidden. No computed visibility in C++.
- **In a room** (`IsOnlineTable()`): plates and sentences name the players (`SeatWho`); `newGameWord` reads `Leave room` and calls `OnlineClient::Leave()` once; the table's end opens Home. `HandOverAction` sends the server's listed `next_hand`, disabled while none is listed; the score table is the server's settlement. **The own turn time** (`Online/CLAUDE.md`, "The turn limit") has no region: its countdown and the word that a computer moved are on `MoveLine` and in the ready check's row.
- **In the tutorial:** `HudMenu` and `HandOverAction` hide (the score table is only read) and their actions are ignored, so nothing leads around the script; Escape and Back skip it, and the offer over Home, by `MahjongTutorialComponent::RequestSkip`.
- **`HudMenu`** names no table region, so `table.moveLine` ends left of it also where a phone's insets move it (`MahjongHudMenuTest`).
- **Save:** the HUD calls `FlushSave()` each frame (`../Save/CLAUDE.md`).
- **`Home`** (when it shows and which button leads: `config/CLAUDE.md`): `Play` is a quick start on the kept seats, levels, hands and chosen rules, never the form's pending choices; `Set up match` opens the form; `New game` opens it too, with no `Continue`.
- **`Setup`:** the component keeps the pending choices (taken from the game when the form opens; a person's seat keeps its level) and applies them only on `Start`; `SetupClose` applies nothing. The rules are a preset put into the settings whole (`ApplyPreset`, so `flowers` follows) and kept as the choice (`ChooseRules`) once the match began. While `Continue` is offered the panel shows the saved match's rules; `Continue` changes no choice. The button beside the dropdown previews the pending preset.
- **`Options`:** its actions apply at once and only while it is open; an unknown theme id changes nothing. `Practice` hides in a room.
- **Review screen:** shown exactly while `ReviewOffered()`; while open `HandOver`, `HandOverAction` and `HudMenu` hide, and `MahjongNextHand` closes it first.
- **End screens:** `HandOver` has **no dim**: all hands stay face up and the plate covers no hand tile. Scores move only on `NextHand`. Both screens name the match's rules (`FormatRulesInForce`; in a room the room's preset), the classic too. **One hold:** `HandOver` waits while the pace's `HandOverHeld()`, one counter for two reasons, the longer one. A hand the table saw won (not in the tutorial), or a person's claim that lost to a mahjong in a window the table settled itself. In a room `HandCoachRow` is the ready check and the own turn time; `MatchCoachRow` also holds the own rating.

## The tutorial (`MahjongTutorialComponent`)

The node carries it **before** the engine's `TutorialOverlayComponent` (which drives the runner, dims, frames, gates the pointer and shows the plate), so within a frame its update comes after the overlay's. The game never calls the runner's `Update`; tools reach the runner by `tutorial_*`.

- **Host:** the situations `deal` (`OpenTutorial`, the table held; refused in a room) and `at` (`FastForward`); the facts are made again only when the session, its version, the language, the declare switch or the tap regime moved; a rect is empty while what it names is not on screen, so the overlay then blocks nothing. `move` is the hand tile of the scripted discard (the selected one, raised) or the button of the scripted action in the canvas shown.
- **The table** runs only under an active step without `confirm` of the guided hand and is held otherwise. A run that ended with the table it dealt ends the table (Home opens); a table closed under a run (a control action, a room, the menu) stops the run, which stays unfinished. A table opened without a run is left alone.
- **The offer** is made over the Home that `IsTutorialOfferDue()` names (not over the form, which stops it), once the upload's question is settled, with no online panel. It is always a replay, so an offer left unanswered is shown again. `Next` or `?` completes it and the guided hand begins; `Skip`, Escape and Back decline it for good; Home closed under it stops it.
- **`?`** (`SetupTutorial`) and `HomeLearn` (both the action `MahjongTutorial`) play the guided hand from its start, whatever the progress.
- **Requests** (its action, `RequestSkip`) are only noted: a run changes event subscriptions, which no delivery may do.
- **Lifetime:** the runner borrows the game's progress, so another game or none drops it; without both configs there is no runner and no offer.

## The sound (`MahjongSoundComponent`)

It never acts: each update plays `CuesOf` what changed in the hand on screen (`../Table/SoundCue.h`), whoever moved. **Another hand, match, table or game is taken silently** (a deal, `Continue`, a room joined mid-hand); several moves in one frame are one cue. Every `ActionEvent` but the board's tap clicks, a claim's button too; the click waits for the next update, so a button of the `Sound` row is heard at the level it chose.

- **The level** (`MahjongGame::GetSoundLevel()`) goes to the **master** of the audio manager only when the choice moved.
- **The clips** are `assets/sounds/<cue>.wav` (the table in `SoundCue.cpp`); how they were made: `artgen/CLAUDE.md`.

## The hints (`MahjongHintsComponent`)

The class comment holds what each hint shows and when, the mode, the room's rule, the coach's card and the pointer. Everything comes from `ViewerTableView`, never another hand. **The coach of a room** has a ledger of its own, fed in `Perform` with the view from before the action once `OnlineClient::Act` took it; never for a spectator or once the hand is over. The card fills the wall ring; the note goes on the next accepted action, a shown press, `Hint`, hand end, new match, pause, cover or a mode change.
