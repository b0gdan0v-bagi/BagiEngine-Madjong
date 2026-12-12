# The game in a browser

The game also builds as a web page (Emscripten, WebGL). The SDK is installed once per machine into `~/.cache/bagi-emsdk/<version>` (Windows: `%LOCALAPPDATA%\bagi-emsdk\<version>`; about 2 GB), where the web presets of every checkout and worker find it:

```bash
python3.14 engine/CI/scripts/setup_emsdk.py
cmake --preset macos-release && cmake --build --preset macos-release --target BagiMahjongCook   # the shaders; windows-clang-release on Windows
cmake --preset web-release -DENGINE_WEB_SHADER_DIR=build/macos-release/cooked/BagiMahjong   # threaded; output in build/web-release/bin
cmake --build --preset web-release --target BagiMahjong
python3 engine/tools/web/package.py build/web-release/bin dist --game BagiMahjong --app web/app.json   # dist/ is git-ignored
python3 engine/tools/web/serve.py --root dist                                  # http://localhost:8080
```

A page has no shader compiler: a desktop build of the game cooks the shaders (`BagiMahjongCook`), and a web configure by hand names the cooked folder in `ENGINE_WEB_SHADER_DIR`, else it stops. The value stays in the cache of that web build folder; after a change of a shader, cook and build again. `web_target.py`, `build_and_deploy.py` and `dev.py run web` cook by themselves.

Open `localhost` or an https address: the threaded page needs cross-origin isolation, which a plain `http://` host never has. The single-thread page needs no headers: the preset `web-release-single-thread` (configured with the same `ENGINE_WEB_SHADER_DIR`), `package.py build/web-release-single-thread/bin dist-single --game BagiMahjong --app web/app.json --single-thread`, `serve.py --root dist-single`.

The wasm carries the network of level 8, `data/level8-classic.bin` (`docs/bot-net.md`): about 3.2 MB of it, which gzip shrinks by little.

## Which browsers

The page needs Chrome 91 (or Edge of the same version), Firefox 89 or Safari 16.4; on iPhone and iPad every browser runs Safari's engine, so there the iOS version counts, 16.4. These are the first versions with WebAssembly SIMD, not versions the page was tested on. The `.wasm` uses SIMD because the engine puts Box2D, whose solver is SIMD, into every page, this game's too although it uses no physics: the threaded page, the single-thread one and the editor page alike. It is SIMD that sets the floor: WebGL 2 and the threaded page's cross-origin isolation exist in older versions.

A browser that has WebGL 2 and, on the threaded page, cross-origin isolation, but no SIMD cannot compile the `.wasm`: the page shows its panel "The game stopped" with the compile error under it, and a reload does not help. A still older browser stops earlier, at the page's own panel "WebGL 2 is not available" or "This page needs cross-origin isolation", before the module loads (`engine/web/shell.html`). This is read from the page's code, not tried in an old browser.

## Browser smoke

`tools/web_smoke.py` (the engine's smoke, then `Start` and a tile click on a 1280x720 page, then a reload that must bring `Continue`) needs Playwright: the engine's venv of the machine (`engine/CI/scripts/setup_web_venv.py`, outside every checkout, its Playwright version and Chromium pinned by the engine):

```bash
python3 engine/CI/scripts/setup_web_venv.py                                     # once per machine; the CI's web job runs it when it is missing
PY=$(python3 engine/CI/scripts/setup_web_venv.py --python)
$PY tools/web_smoke.py --dist dist --expect-console "Initialized with \d+ worker threads"
$PY tools/web_smoke.py --dist dist-single --expect-console "single-thread mode"
```

Scenario 3 starts a match in a fresh browser context (an empty site storage), waits until the table stands still, reloads the page and requires the `Home` menu to show `Continue` (a picture of the menu differs from the first load's), then clicks `Continue` and requires the picture to change. The click points are for 1280x720 and are tied to `Home` (`--start-click`, `--continue-click`); `python3 tools/web_smoke.py --check` runs the judging without a browser.

**The CI's smoke** is the engine's checks alone (`engine/tools/web/tests/web_smoke.py`), run by `web_target.py --smoke` with the `smoke` options of `mahjong-web` in `web/targets.json`; `tools/web_smoke.py` is not part of it. It makes no click: the middle of a fresh page is the text of the upload question, so the click check would call the page deaf. It proves that the page starts, draws, logs no error, has its icons, posts a match log and keeps saves, not that it takes input.

## The web-like desktop build

Without a browser it tests the same code paths: `cmake -S . -B build/webcheck -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Debug -DENGINE_WITH_VULKAN=OFF -DENGINE_WITH_REMOTE_CONTROL=OFF -DENGINE_STATIC_SDL=ON -DENGINE_SINGLE_THREAD=ON` (and `OFF`), then build `BagiMahjong MahjongTests MahjongToolsTests` and `ctest --test-dir build/webcheck`. The output lands in `build/webcheck/bin/`, apart from the presets.

## Profiling in the browser

`web-release-stats` (one thread: `web-release-single-thread-stats`) is the Release page with the engine's light profiler, which counts no allocations on the web. It is built and packaged like `web-release`; `package.py` takes the preset's own folder, `build/<preset>/bin`:

```bash
cmake --preset web-release-stats -DENGINE_WEB_SHADER_DIR=build/macos-release/cooked/BagiMahjong && cmake --build --preset web-release-stats --target BagiMahjong
python3 engine/tools/web/package.py build/web-release-stats/bin dist-stats --game BagiMahjong --app web/app.json
$PY tools/web_smoke.py --dist dist-stats --stats --expect-console "Initialized with \d+ worker threads"
```

`--stats` adds the engine's check 9 to the smoke, once and not in the two game scenarios: the profiler overlay is drawn and the trace download gives a valid file. A worker folder builds the same preset and packages `build/web-release-stats/bin`.

The chords of the overlay and of the trace download, and the tool that summarises a saved trace: `engine/src/Modules/BECore/Profiler/HowToProfile.md`, "The stats build: Release and the browser" (its commands are run from `engine/`).

## The web app

`web/app.json` names the page's home-screen app (name, any orientation, the felt colour, the icons of `web/icons/`, made by `python3 tools/make_app_icons.py`); `build_and_deploy.py` and `web_target.py` pick it up by themselves. On a phone the first tap asks for fullscreen and locks no orientation: a phone held upright gets the portrait table (`engine/tools/web/CLAUDE.md`).

## What differs in the browser

Saves are the desktop's, kept in the site's IndexedDB (the folder `/bagi/saves`): the `Setup` choices, `Continue` after a reload or a closed tab (the last complete save of the match) and the room session of `Online` (`Return to room`) survive. Clearing the site data clears them. The tabs of one origin share the folder, the last flush wins, and a tab does not see another's writes until it is reloaded. A private window (or a browser that refuses IndexedDB) plays as before, with no saving and no `Continue`. No match log file, no bot arena, and no control API in a Release page (a Debug page, `web-editor` or `web-debug`, dials a bridge on this machine when its address carries a token: `engine/.claude/rules/control-web-link.md`); finished matches are posted to the service when the tester says yes (`docs/tester-match-logs.md`). Online play is on when `config/MahjongOnlineConfig.xml` names a `wss://` server in `webServer`: the `Online` buttons of `Setup` and of Home are there only then (below).

**Home in the browser and on a phone:** where the page has a WebGL device Home shows the 3D table in its `Stage` (a still motif where it has none, as in the headless pictures): it comes in with a short entrance, turns by itself after a pause, and a mouse or a finger dragging over the `Stage` turns and tilts it (`Home` takes every other press as before, a page over `Home` and the tutorial's offer take the drag first). The turn is a decorative loop, so the engine's own hold stops it when the page is idle, hidden or on low power; the entrance and a drag run at the full rate for their time only. A warm light casts the table's shadow on its felt, and the background takes the colour of the theme (`stageBackdrop`). **What the owner checks on a device** (the tests do not show it): that the turning and the drag feel right with a finger, the frame cost and the warmth of a phone with the turning and the shadow (too much: `castShadow="false"` in `config/nodes/MahjongHomeStage.xml`, and `decorativeFps` in `framePacing` of `web/config/` and `mobile/config/`, which set none and take the engine's default where the desktop's `config/` sets 24), the shadow and the entrance at several window sizes.

The page reads `web/config/ApplicationConfig.xml`, not `config/ApplicationConfig.xml`: the renderer differs, the clear colour and the rendering on demand are the same and are changed in both, and in `mobile/config/`.

## Cooked content

Written down, not run; the owner's step. With the commands as written here the page ships the XML `config/` and the cooked shaders. For binary content, cook with the desktop Release build (`README.md`, "Build and test", "Release content"): it has no editor and so the page's type set (`engine/src/Modules/BECore/Cook/CLAUDE.md`, "Web package"). Then configure the web preset with the cooked folder:

```bash
cmake --preset web-release -DENGINE_WEB_COOKED_DIR="$PWD/build/macos-release/cooked/BagiMahjong"
```

The value stays in the cache of that build folder until it is set empty (`-DENGINE_WEB_COOKED_DIR=`): later configures, those of a hand run of `build_and_deploy.py` too, keep it, and an edited XML does not reach the page until it is cooked again. A Builds worktree, like the checkout of a hand target deploy ("Deploy targets"), does not see a value set in this checkout: both ship the XML. A hand run of `web_target.py` here keeps it.

## Deploy targets

`web/targets.json` names three pages: `mahjong-web`, the public game ("Deploy to Railway"), `mahjong-preview`, the owner-only copy of it that the CI's gate opens (below), and `mahjong-editor`, the editor page ("The editor page on engine.bagiz.dev"). A real deploy is the owner's. How targets work: `engine/tools/web/DEPLOY.md` ("Targets"). There are two ways to put a page up.

**From the owner's CI**, the usual one: `pipelines.toml` in the root. A run is of the last commit of a local branch, so nothing has to be pushed first.

- `release` builds the public page (`mahjong-web`) and the signed APK, with every test of the commit beside them. The page's job leaves its tar only after the browser smoke ("Browser smoke"): a failed or skipped smoke leaves none, so nothing is tried or published. The job `preview` sends that tar to the owner-only page `mahjong-preview` of `engine.bagiz.dev` (target `mahjong-preview`, access `owner`: the site refuses it for any other rule, and it waits for no test), and the gate `Check the page and the APK` needs it and the APK: it opens the preview and offers `apk.apk`. After the gate and green tests the same two files go to `mahjong.bagiz.dev` and to the page `mahjong-android` of the engine's site. **Online play is not tried in the preview:** the page on `engine.bagiz.dev` has no `/matches/` store and the room server lets in only the origins of `BAGI_ROOMS_ORIGINS` (`mahjong.bagiz.dev`); the gate's question says so.
- `editor` builds `mahjong-editor` and puts it on `engine.bagiz.dev/mahjong` once the tests are green. It has no gate: the start is the yes.
- `desktop` packs the game for macOS and Windows, `windows-tests` runs every test on the Windows PC.
- `arena` starts a long run of the bot arena on the Windows PC; a run from the page is a real one (`docs/arena-lab.md`, "From build.bagiz.dev").
- `artgen` orders art or sounds from the machine labelled `comfyui` and gates on the person's picks; the block is printed by `artgen.py pipeline --game-root . --title Mahjong` (`artgen/CLAUDE.md`).
- On a `todo/` branch only the builds run. A red test run publishes nothing; a commit that was tested before is not tested again.
- **The machine needs** `python3.14`; the SDK of the machine (the top of this file; the first build installs it when it is missing); for `mahjong-web` the engine's Playwright venv of the machine, which the job installs itself when it is missing (`engine/CI/scripts/setup_web_venv.py`, "Browser smoke"; the job names no browser channel, so an installed Chrome does not count) and access to Railway ("Deploy to Railway").
- The room server (`bagi-mahjong-rooms`) is in no pipeline: it is deployed by hand ("The room server on Railway"). When the rules or the protocol changed, it goes up together with the page.

**By hand**, `python3.14 engine/tools/web/build_and_deploy.py --target <name> --deploy` (or the skill `/deploy-editor`, which runs it for either target and first offers a check of the page by a Google model) builds and deploys in one run (`engine/tools/web/DEPLOY.md`, "The checkout", "The gate in checkout mode"). It runs no browser smoke. The rest of this section is about this way only.

- The target is read from the `web/targets.json` of the working copy, but the build is not of the working copy: it is of `origin/main` (the game and the engine commit it records, both pushed), in the checkout `~/.cache/bagi-web-deploy/BagiEngine-Madjong/checkout`.
- The gate is the full test run of that commit (area `mahjong`): a commit with no green one gets the run started by the deploy itself, and `--skip-alltests` is refused.
- Both targets share the checkout, so one runs at a time: a second run is refused.
- With `--dry-run` added nothing runs, so it works in a worker folder too; for `mahjong-web` it still wants `railway` on `PATH`.
- **The first deploy of a machine** is run from the main checkout in a terminal, with Python 3.14. It installs the SDK when the machine has none, links the main checkout's `engine/.venv` into the deploy checkout, and with the tests it may take over an hour.
- **A trap, until the engine fixes it:** the linked `engine/.venv` is untracked in the submodule of that checkout, so the gate refuses with `has uncommitted changes (... engine)`. Once per machine, add the line `/.venv` to the file that `git -C ~/.cache/bagi-web-deploy/BagiEngine-Madjong/checkout/engine rev-parse --git-path info/exclude` names, then run again.

## The editor page on this machine

`build_and_deploy.py` builds and packages the page in one command (not run; the rest of the block was, in a worker folder). The plain preset does it in any folder, a worker's too, after the cook of the shaders (the top of this file):

```bash
python3.14 engine/tools/web/build_and_deploy.py --game BagiMahjong --preset web-editor          # cooks by itself; into build/web-editor-dist
cmake --preset web-editor -DENGINE_WEB_SHADER_DIR=build/macos-release/cooked/BagiMahjong && cmake --build --preset web-editor --target BagiMahjong
python3 engine/tools/web/package.py build/web-editor/bin build/web-editor-dist --game BagiMahjong --app web/app.json
python3 engine/tools/web/serve.py --root build/web-editor-dist --host 127.0.0.1                 # this machine only, http://localhost:8080
$PY engine/tools/web/tests/web_smoke.py --dist build/web-editor-dist --expect-console "Run mode: Editor" --allow-console "Blocking on the main thread is very dangerous"
```

In that smoke check 3 says `cannot judge` (the editor's picture moves), so it exits 1; the other checks pass (since engine 0.31.21 the saves check waits for the module to run). A script drives the page with `GameSession.launch` on `engine/tools/web/web_game.py`, `BAGI_WEB_DIST` absolute; without Playwright of its own it starts again under the engine's venv of the machine (`engine/CI/scripts/setup_web_venv.py`).

**Works** (the worker's build, headless Chromium, a 1600x900 window; no real browser window yet):
- The page starts in the editor with the reload notice. The hierarchy lists every node of `MahjongScene` in order. The inspector draws the canvas fields and the element tree; the game's components have no fields, only their checkbox, and a canvas's `variants` are not shown (the engine's limit). An edit in the inspector or by `scene_set` shows in the viewport at once.
- In the viewport's `Play` input mode: the tester question over `Home` (the page asks it as any web page does), `Play`, a discard (the tiles are small in a panel, so a click selects and a second one discards), an action button; the computers play on. The size presets 16:9, 4:3, 21:9 and 9:16 pick the four table views. `ui_tree` calls `HintButton` too small in a small landscape picture (a `SceneView` canvas has no floor). `Online` opens its menu; hosting, joining and the room list were not tried (they call the hosted server). `Continue` shows after a reload.
- Config Editor: `MahjongBindings` and `MahjongOnlineConfig` are typed, `TableLayout`, `UIStrings` and `UIThemes` are XML trees. A saved `TableLayout` zone moves the table at once. `UIThemes` is read at the start, so its save changes no picture, and in a page a reload discards it; `UIStrings` is read the same way (its save was not tried).
- Sprite Library lists the tiles. The engine's log has no warning or error; the browser console has the Debug note about blocking the main thread, a deprecation note of the audio node and, under screenshots, GPU readback notes.
- Save (the button and `scene_save`, which answers `persistent: false`) clears the unsaved mark. A reload brings back the shipped scene, configs and dock layout; the game's own save is kept ("What differs in the browser"): the `Setup` choices, `Continue` and the answer to the tester question.

**Does not work** (what a Save writes was checked on the desktop editor with `--content-overlay`, since a page's files cannot be read):
- A Save writes the running game's state into `SceneConfig.xml`, also with nothing edited: what the components changed (a canvas's or an element's visibility, tile pictures) becomes an override on the `<node ref>`, and a changed element brings the canvas's whole element list with it (entries `editor-play-in-editor` and `prefab-overrides-reflection`; `config/CLAUDE.md`, "Files").

**The desktop editor attached to a browser game.** The page dials a bridge on this machine and the editor attaches to the bridge's control port (`engine/src/Widgets/RemoteEditor/CLAUDE.md`, "Trying it by hand", has the steps with a browser of your own). `web_game.py` is the bridge, the server and a headless browser in one.

```bash
cmake --preset macos-debug && cmake --build --preset macos-debug --target BagiMahjongCook      # the editor and the cooked shaders
cmake --preset web-debug -DENGINE_WEB_SHADER_DIR=build/macos-debug/cooked/BagiMahjong && cmake --build --preset web-debug --target BagiMahjong
python3 engine/tools/web/package.py build/web-debug/bin build/web-control-dist/mahjong --game BagiMahjong --app web/app.json
BAGI_WEB_DIST="$PWD/build/web-control-dist/mahjong" engine/tools/web/web_game.py --control --headless --control-port=8765   # stays running
# in another terminal; the editor runs a game of its own, so keep it off saves/ and logs/
BAGI_MAHJONG_SAVE_DIR= BAGI_MAHJONG_LOG_DIR= build/macos-debug/bin/BagiMahjong --editor --attach=ws://127.0.0.1:8765
```

Seen with a headless editor (a windowed one was not tried):

| Attached to | Works | Does not |
|-------------|-------|----------|
| a `web-debug` page (the game) | the tree, the components, a click on the picture that selects a node, a field and a layer edit that show in the page, Save (`kept only in the page's memory`); after the page quits the editor stays, read-only. No warning in either log | nothing found |
| a `web-editor` page | the tree, the components, a field edit, Save (the page's own unsaved mark clears) | a click on the picture, refused: that page's picture is its whole editor window |

`engine/tools/control/tests/attach_smoke.py --exe build/macos-debug/bin/BagiMahjong --game-exe engine/tools/web/web_game.py` (with `PATH` and `BAGI_WEB_DIST` as above and the two empty variables) prints `attach: FAILED` for this game: it passes the pick, the edit and the Save, then looks for the hierarchy's search field, which the reveal of the picked node has scrolled out of view in a tree as long as this one. A copy that scrolls back first passed to the end.

## The editor page on engine.bagiz.dev

Written down, not run; a real deploy is the owner's. The target `mahjong-editor` of `web/targets.json` puts the editor build of the game (a debug build) at `https://engine.bagiz.dev/mahjong/`, for approved accounts only; the page `mahjong` and its access rule belong to the site's repository. How a target, the upload and the token work: `engine/tools/web/DEPLOY.md` ("Targets", "A site page", "The editor page"). A local look is the section above.

The dry runs of both ways to deploy:

```bash
python3.14 engine/tools/web/web_target.py --target mahjong-editor --dry-run                     # the Build of Builds: runs nothing
python3.14 engine/tools/web/web_target.py --target mahjong-editor --publish-file --dry-run      # its Publish: sends nothing, reads no token
python3.14 engine/tools/web/build_and_deploy.py --target mahjong-editor --deploy --dry-run      # by hand: runs nothing; without --deploy no upload lines
```

**The deploy** of the target `mahjong-editor` ("Deploy targets") is the pipeline `editor` of the owner's CI, or by hand through the steps of the engine's skill `deploy-editor` (`/deploy-editor`), which builds `origin/main`. Either needs `ENGINE_SITE_UPLOAD_TOKEN` in the `.env` of the main checkout and the page `mahjong` on the site.

**What differs from the `bagi-mahjong` page** (below): the site keeps no matches (a post gets 404 and the game stops sending for that session), and the room server refuses `Online` unless `https://engine.bagiz.dev` is among its `BAGI_ROOMS_ORIGINS` (the owner's setting).

## Deploy to Railway

Written down, not run; the owner runs it. The project is `games and servers`; after `railway login` and `railway link` to it in the game root, the public page's service is made once (`railway add --service bagi-mahjong`). The page at `https://mahjong.bagiz.dev` is built and published by the pipeline `release` ("Deploy targets").

The Railway CLI keeps its project link per folder, so the link of the game root covers neither of the folders a deploy of this page runs in. A Publish takes `RAILWAY_TOKEN` from the `.env` of the main checkout (`.env.example`; a project token, which carries its project and environment). Without a token it needs `railway login` and a linked project: the target in `web/targets.json` names no `project` / `environment`, so the CLI's link for the publish worktree decides. The CLI also finds the link of a parent folder, so one link covers every job of the CI. Once per machine, after the first run:

```bash
cd ~/.bagi-ci/BagiEngine-Madjong-*/ && railway link      # games and servers
```

The other way is by hand ("Deploy targets"):

```bash
python3.14 engine/tools/web/build_and_deploy.py --target mahjong-web --deploy --dry-run
python3.14 engine/tools/web/build_and_deploy.py --target mahjong-web --deploy
```

Its `railway up` runs in the folder `build/web-deploy` of the deploy checkout, which needs a link of its own. Once per machine:

```bash
mkdir -p ~/.cache/bagi-web-deploy/BagiEngine-Madjong
cd ~/.cache/bagi-web-deploy/BagiEngine-Madjong && railway link      # games and servers
```

Either way, the end of the run means Railway accepted the upload, not that the page is live: check that `https://mahjong.bagiz.dev/healthz` answers.

The service `bagi-mahjong` takes its Railway settings (builder Dockerfile, health check `/healthz`, restart on failure, limits) from `web/.railway/railway.ts`, an IaC partial that owns only it, the volume `bagi-mahjong-volume` (`/data`, the match store) included (a resize made in the dashboard must be copied into `sizeMB` before the next apply; never apply a plan that changes the existing volume: a volume cannot shrink): after a change, `cd web && npm install && railway config plan`, then `railway config apply`.

**Who comes in** (`engine/tools/web/ACCESS.md`; the variables are the service's, never in git or the partial). The first visit lands on `/signin`: "Sign in with Google" or "Play without signing in", both lead to the same game. Sign-in gives identity, not a closed door: any Google account is let in (the OAuth app is published, so not only test users), and the shared Basic password is not used for `bagi-mahjong` any more (it stays in `serve.py` for other services). **What is kept:** a match a signed-in tester sends is stored with their Google email (from Google's checked token, never from the page); a guest's match has no email; the page's service stores nothing else about a person (the room server's: "Ratings of online players"), matches go after 90 days, and a request to delete is answered by email or match id (`DELETE /matches/<id>` with `MATCH_COLLECT_TOKEN`). The owner's step-by-step guide (Google Cloud, `railway variables`, checks, troubleshooting): `docs/deploy-google-signin.md`. More providers later are a row of `PROVIDERS` in `serve.py` and two variables each.

Two IaC partials share the project and neither touches the other: `web/.railway` is `mahjong-web` (the service `bagi-mahjong`), `tools/server/.railway` is `mahjong-rooms` (the service `bagi-mahjong-rooms`, below). Each owns only its service; variables are never in them.

## The room server on Railway

Written down, not run; the owner runs it. `BagiMahjongServer` (`tools/server/main.cpp`) keeps the online rooms; the hosted page reaches it over `wss://` at the address `webServer` in `config/MahjongOnlineConfig.xml`. The server has no named target: its script `engine/tools/rooms/build_and_deploy.py` takes no `--target` and builds the working tree, so it is run by hand as step 4 says. The order matters, because the page carries the address:

1. `railway add --service bagi-mahjong-rooms`, then its custom domain `rooms-mahjong.bagiz.dev` (the dashboard: Settings -> Networking -> Custom Domain; at the DNS host the CNAME and the `_railway-verify` TXT that Railway shows, "DNS only"; no domain generated by Railway). The domain is the custom one so that the shipped `webServer` of `config/MahjongOnlineConfig.xml`, `wss://rooms-mahjong.bagiz.dev`, survives a re-created service; if you use another one, edit the file (the page needs the web build again, step 6).
2. The settings: `cd tools/server && npm install && railway config plan`, then `railway config apply` (commit `package-lock.json` if npm changed it). `plan` is the first check of `tools/server/.railway/railway.ts`, the Amsterdam region id above all.
3. The variables, from the root: `railway variables --service bagi-mahjong-rooms --set BAGI_ROOMS_ORIGINS=https://mahjong.bagiz.dev`. Without it browsers are refused (programs without an `Origin` are let in). Optional: `--set BAGI_ROOMS_SHUTDOWN_GRACE_MS=<ms>` together with `RAILWAY_DEPLOYMENT_DRAINING_SECONDS` for a longer drain on a redeploy; the other `BAGI_ROOMS_*` variables are in `engine/tools/rooms/README.md`, "Hosting the room server", and those of the ratings in "Ratings of online players" below.
4. The deploy of the server (needs Docker and the Railway CLI, logged in, the project linked):

```bash
python3 engine/tools/rooms/build_and_deploy.py --source-dir . --server-target BagiMahjongServer --deploy --service bagi-mahjong-rooms
```

   The preset is the engine's `linux-server-release`, which the game's presets include. It builds for `linux/amd64` in Docker (slow in emulation on an arm Mac), stages the executable with a runtime-only `Dockerfile` and uploads a few MB; Railway compiles nothing. `--deploy` refuses a commit with no green full test run or a changed tree, and `--skip-alltests` deploys anyway (`engine/tools/alltests/CLAUDE.md`). `--dry-run` prints the commands. This Linux build of `BagiMahjongServer` has not been run yet: the first deploy is its first compile.
5. Check `https://rooms-mahjong.bagiz.dev/healthz` answers `ok`.
6. The web page again, so it carries the config: by the row `mahjong-web` from a commit on `main`, or by the hand deploy of "Deploy to Railway", which wants that commit pushed because it builds `origin/main`. Either way an edited config is committed first.

**The server and the page go together.** A client reads exactly its own view format (`kOnlineViewFormat`; the view names the match's rule preset) and refuses another in words, so after a change of it deploy the server and the web page from one commit. The same holds for the host's turn time: an older server ignores the choice, and the lobby then names no time.

**The turn time needs no setting.** The host picks it in the game and the server's `BAGI_ROOMS_TURN_LIMIT_MS`, `BAGI_ROOMS_MIN_HOST_TURN_LIMIT_MS` and `BAGI_ROOMS_MAX_HOST_TURN_LIMIT_MS` can stay unset for every choice the game offers. Bounds that forbid a choice make **Create** fail with words.

**One replica.** The rooms live in the memory of the process: a second replica would split them in two servers that do not know each other's codes, so the partial pins one. A redeploy or a restart loses every room; a client that reconnects is told `room_gone`.

**The live check** (the owner, in two browsers or a browser and a phone):
- the `Online` button is on `Home` (and on `Setup`); create a room, a second device joins by the code, or (the room made `Open`) taps it in **Open rooms**; the server must be the build that knows `list_rooms` and the `public` flag (an older one keeps every room private and answers the list with an error);
- take seats, the host starts, a hand is played to its end and the ready check passes;
- redeploy the server while connected: the clients get `room_gone`;
- an `Origin` that is not in `BAGI_ROOMS_ORIGINS` is refused.

**The desktop** reads `BAGI_MAHJONG_SERVER` (else `ws://localhost:8080`) and ignores `MahjongOnlineConfig`. It speaks `wss://` through the system TLS on macOS and Windows, so `BAGI_MAHJONG_SERVER=wss://<domain>` joins the hosted server; Linux has no TLS backend yet and refuses `wss://`.

## Ratings of online players

Written down, not run; the owner's steps. `BagiMahjongServer` keeps ratings only with accounts and a database (`docs/online-rating.md` has what counts). Without them rooms work as before and everybody plays as a guest.

**What a player reads in the page:** in a room's lobby the rating after the name of every seat that has one, and `unrated` on the own seat of a visitor who is not signed in; on the standings of a rated match the own new rating and its change; in `Statistics`, turned to `Online`, a first page `Rating`, asked of the server when it shows, which says in a sentence what is missing (a sign-in, a rated match, a server that keeps ratings, a connection).

**What is kept per account** is one record under an opaque account id, with no name, email or address: `rating` (also the one number the others in a room see; read from the points of a match, level 8 is 2000 and one level 100: `docs/online-rating.md`), `matches` (how many were rated), `matchHalves` (the same in halves of a full match), `last` (the change of the last rated match and its final points by seat) and `format` (2; a `format` 1 record of the Elo by places counts as never played, `docs/online-rating.md`, "The record"). No history of matches or of ratings. What else the database holds, and what the privacy page of the web page tells a player: `engine/tools/web/ACCESS.md`, "What a room server keeps".

**The variables** are set with `railway variables`, never in git or a partial:

| Variable | Service | Value |
|----------|---------|-------|
| `BAGI_ROOMS_TICKET_SECRET` | `bagi-mahjong` and `bagi-mahjong-rooms` | the same on both, 32 characters or more; the page signs its tickets with it and the room server checks them |
| `ACCOUNT_ID_SECRET` | `bagi-mahjong` | makes the account id from the sign-in. **Never change or lose it:** every player would become a new account with no rating |
| `BAGI_ROOMS_DATABASE` | `bagi-mahjong-rooms` | a reference to a Postgres service of the project; the server image the deploy script builds has the backend |

The page's service takes its two secrets only together and with sign-in on (`engine/tools/web/ACCESS.md`, "Tickets for online rooms"). Postgres on Railway, its backup and what a restart loses: `engine/tools/rooms/README.md`, "Records of players". The room server's start line then says `accounts on` and `records postgres`. A run on this machine takes `BAGI_ROOMS_DATABASE=sqlite:<a file>` and any secret of that length.

**Deletion** is a request by mail: how a player finds their account id is in `engine/tools/web/ACCESS.md`, "What a room server keeps"; then run the server's executable with the database's variable set, `--delete-account <32 hex>` (in the running container, `/app/room-server --delete-account <32 hex>`). A match running at that moment may write a record again: repeat it after the match.

**Deploy the server and the web page together**, from one commit ("The room server on Railway"): the page's tickets, the level number of a room option, the record's format and what the client shows of it belong to one version. A redeploy ends the running matches and rates nobody for them.
