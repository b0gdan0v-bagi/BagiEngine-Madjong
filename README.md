# BagiEngine-Madjong

Classic Chinese mahjong for four seats on the [BagiEngine](https://github.com/b0gdan0v-bagi/BagiEngine) (the submodule `engine/`, game branch `mahjong/<user>/<pc>`). Play alone against three computers (levels 1..8 in even steps of about 8 points a hand, a new game starts at 3; the strongest is a small neural network under the classic rules, `docs/bot-net.md`, `docs/bot-levels.md`) or hot seat at one screen, on desktop, in a browser or on an Android phone; external clients play through the control API (`engine/tools/control`; desktop, and a Debug web page through a bridge on the same machine). The tile art is drawn by a script of this repository.

## Principles

- **Zero allocations in a steady frame:** a frame in which nothing changed allocates nothing.
- **No peeking:** computer players, hints and the control API see only what their seat could see.
- **One seed, one match on every platform:** the rules draw only from their own seeded generator.

## Get it

```bash
git clone --recurse-submodules <url> BagiEngine-Madjong
cd BagiEngine-Madjong
CI/setup_venv.sh          # Windows: CI\setup_venv.bat or .ps1; creates engine/.venv (uv, else Python's venv); --no-login skips the todo sign-in offer
```

The commit identity is local: set `user.email` / `user.name` in every new clone, both here and in `engine/` (`git -C engine config ...`), which has its own config.

## Build and test

```bash
export PATH="$PWD/engine/.venv/bin:$PATH"     # the reflection generator needs jinja2
cmake --preset macos-debug                    # the engine's presets; list: cmake --list-presets
cmake --build --preset macos-debug
ctest --preset macos-debug                    # MahjongTests and MahjongToolsTests, the headless control API smoke and the cook check of config/
build/macos-debug/bin/BagiMahjong
```

On Windows, in any shell with LLVM and Ninja in `PATH` (here Git Bash; no developer prompt): `engine/cmake/CLAUDE.md`, "The Windows toolchain":

```bash
export PATH="$PWD/engine/.venv/Scripts:$PATH" # PowerShell: $env:PATH = "$PWD\engine\.venv\Scripts;$env:PATH"
cmake --preset windows-clang-debug            # windows-clang-release for the tools below
cmake --build --preset windows-clang-debug
ctest --preset windows-clang-debug
build/windows-clang-debug/bin/BagiMahjong.exe
```

There `python3` is `engine/.venv/Scripts/python.exe`.

- **One command per product:** `python3 engine/tools/dev/dev.py run game` (also `tests`, `server`, `web`, `arena`, `analyzer`; `chain online-local` starts the room server and two games; `info` lists all), described in `dev.json`; the VS Code panel **Bagi Dev** (`engine/tools/vscode/bagi-dev`) has the same buttons and switches build flags as `<preset>-dev` presets in `CMakeUserPresets.json` (`engine/tools/dev/CLAUDE.md`).
- **Bot arena** (Release, `docs/bot-arena.md`): measures the computer players over thousands of seeds.
- **EV analyzer** (Release, `docs/ev-analyzer.md`): the expected points of every legal action of one position.
- **Browser** (Emscripten; "Web page" below). Saves (choices, `Continue`, the room session) are kept in the site's IndexedDB, none in a private window; no match log file there, and no control API in a Release page (a Debug page dials a bridge, `docs/web.md`). In the page, finished matches (moves and score, an optional nickname) are sent to the service when the tester says yes; it can be switched off in Options (`docs/tester-match-logs.md`).
- **Tile art:** `python3 tools/make_tiles.py` (`--check` tells whether the committed atlas is up to date).
- **Release content** (binary configs; written down, not run, the owner's step): `cmake --preset macos-release`, then `cmake --build --preset macos-release --target BagiMahjongCook`. Ship `build/macos-release/cooked/BagiMahjong/layer0/config` in place of `engine/config` and `layer1/config` in place of `config/`. Cook with the build that ships, and again after every change of a config or of the engine (what is cooked: `config/CLAUDE.md`, "The release cook").

## Android

The machine needs the Android SDK with `platform-tools`, a `build-tools`, a platform (`platforms;android-<n>`) and an NDK, and a JDK. The SDK and the NDK are found in the usual folders (`ANDROID_HOME` and `ANDROID_NDK_ROOT` name others), Android Studio's JDK on macOS (`JAVA_HOME` names another). The APK is for 64-bit ARM phones with Android 8 or newer. From a checkout set up as above:

```bash
export PATH="$PWD/engine/.venv/bin:$PATH"
cmake --preset macos-debug && cmake --build --preset macos-debug --target BagiMahjongCook   # the shaders; windows-clang-debug on Windows
cmake --preset android-release -DENGINE_ANDROID_SHADER_DIR=build/macos-debug/cooked/BagiMahjong   # android-debug for a debug build
cmake --build --preset android-release        # build/android-release/bin/libBagiMahjong.so
python3 engine/tools/mobile/android_apk.py build --manifest build/android-release/android/BagiMahjong.json \
    --label Mahjong --orientation all         # build/android-release/apk/BagiMahjong.apk, package dev.bagi.mahjong
python3 engine/tools/mobile/android_apk.py run --apk build/android-release/apk/BagiMahjong.apk   # install, start and check
```

A phone has no shader compiler: a desktop build of the game cooks the shaders, and the Android configure takes their folder (`ENGINE_ANDROID_SHADER_DIR`, kept in the cache of that build folder); without it `android_apk.py build` stops. After a change of a shader, cook again before packing. `engine/tools/mobile/apk_target.py`, the CI's command, cooks by itself.

`run` takes the connected phone (USB debugging on) or emulator, `--device <serial>` of `adb devices` picks one; `adb install -r <apk>` only installs (`adb` is in the SDK's `platform-tools`). Without a phone: the emulator (`engine/tools/mobile/CLAUDE.md`, "Emulator").

**The key.** The APK is signed with the SDK's debug key unless a key is named. The release key is made once with the JDK's `keytool` (Android Studio's is in `/Applications/Android Studio.app/Contents/jbr/Contents/Home/bin/`) and signs every released Mahjong APK, built by hand or by the CI. It stays outside the repository; back up the file and its password. A hand build takes the password from `BAGI_KEYSTORE_PASSWORD`, never from a command line:

```bash
mkdir -p ~/.bagi-keys && keytool -genkeypair -keystore ~/.bagi-keys/mahjong.jks -alias mahjong -keyalg RSA -keysize 4096 -validity 36500
read -rs BAGI_KEYSTORE_PASSWORD && export BAGI_KEYSTORE_PASSWORD    # typed without echo
python3 engine/tools/mobile/android_apk.py build --manifest build/android-release/android/BagiMahjong.json \
    --label Mahjong --orientation all --keystore ~/.bagi-keys/mahjong.jks --key-alias mahjong \
    --version-code "$(git rev-list --count HEAD)" --version-name "$(git rev-list --count HEAD)-$(git rev-parse --short=7 HEAD)"
```

A phone refuses an update signed with another key or with a lower `--version-code` (the CI numbers by the commit count, so a hand build does too). Uninstalling the app to get around that removes its saves.

On the phone saves and match logs are in the app's own storage. There is no online play, no control API and none of the command-line tools.

**From the owner's CI.** The pipeline `release` (`pipelines.toml`; `docs/web.md`, "Deploy targets") builds the APK and, after the owner's check on a phone and green tests, puts the same file on `https://engine.bagiz.dev/mahjong-android/`. The scripts read from the `.env` of the main checkout (`.env.example`) `BAGI_APK_KEYSTORE`, `BAGI_APK_KEY_ALIAS`, `BAGI_APK_STORE_PASSWORD`, `BAGI_APK_KEY_PASSWORD` (only when it differs from the store's) and, to publish, `ENGINE_SITE_UPLOAD_TOKEN`; the hand build's `BAGI_KEYSTORE_PASSWORD` plays no part. A `todo/` branch is built and never published. The site keeps the newest APK and the two before it.

**The notices in the APK.** The APK carries its third-party notices as `assets/THIRD_PARTY_NOTICES.txt`: the engine's tables, this repository's, and the NDK's licence texts (the LLVM runtime and bionic; a debug build also cpufeatures), which the Android build of `BagiMahjong` appends with `tools/android_notices.py` (a missing text fails the build). `unzip -p build/android-release/apk/BagiMahjong.apk assets/THIRD_PARTY_NOTICES.txt` reads it. The job `apk` of the pipeline `release` fails when the NDK's texts are not in the APK. `engine/THIRD_PARTY_NOTICES.md`, "Android builds", lists what the NDK puts into an APK. No screen of the game shows the file.

## Web page

- **Built** by the pipeline `release` (`pipelines.toml`), or by hand with the commands of `docs/web.md`.
- **Checked:** the CI's job runs the engine's browser smoke with the options of `web/targets.json` before it hands the page on. By hand, the same: `python3.14 engine/tools/web/web_target.py --target mahjong-web --no-tests --smoke` (it installs the engine's Playwright venv of the machine when it is missing: `docs/web.md`, "Browser smoke"). `tools/web_smoke.py` is the longer check that plays a move and `Continue`.
- **Deployed** by the same pipeline: after the owner's gate and green tests the tar that passed goes to `mahjong.bagiz.dev`. A hand deploy with `build_and_deploy.py` (`docs/web.md`, "Deploy targets") runs no smoke. A deploy is the owner's.

## Online play

The first screen (`Home`: Play, Set up match, Online, Learn, Practice, Statistics, Rules, Options) has an `Online` button (on the desktop; in the browser when `config/MahjongOnlineConfig.xml` names a server, hosting in `docs/web.md`; none on Android): **Host a room** (name, 8 or 16 hands, the level of the computer seats, hints, the turn time (no limit, 30 or 60 seconds), and whether the room is joined `By code` or is an `Open` room that others see in the list, then the code to give to friends), **Join a room** (name and the five-character code), **Open rooms** (the rooms of others that wait for players, three to a page with their host, free seats, turn time, hands, level and hints; Refresh asks again, a tap joins), then the lobby (take a seat, the host starts) and, after a drop or a restart, **Return to room** while the game goes on. The name is typed on a pad of keys or on the keyboard. When the host starts, the panel closes and the room's table is the game's own scene: your tiles face up, the others' as backs, the plates carry the players' names, a claim window offers its buttons, and at a hand's end the score table is a ready check (**Next hand** says how many of four have read it). In a room with a turn time the last ten seconds of yours are counted down, on the line under the discards and on the score table; when they run out, a computer makes that one move for you (it may claim a tile or declare your calling hand, and reading the score table is under the same time), the game says so, and the seat stays yours. **Leave room** takes the place of **New game**; a lost connection shows on the line under the discards while the last table stays, and the game goes on when the link is back. Hints, advice and the coach are off in a room, and so are the marks of a claim that lost and the level emblems of the computer seats (`src/Mahjong/Online/CLAUDE.md`).

`BagiMahjongServer` is a headless program (no window, no renderer) that keeps rooms of the game `mahjong` in memory; it is not built for the browser. The desktop game connects to `ws://localhost:8080` unless `BAGI_MAHJONG_SERVER` names another address; the browser page connects to the `wss://` address of that config file.

```bash
cmake --build --preset macos-debug --target BagiMahjongServer
build/macos-debug/bin/BagiMahjongServer --port 8080                 # --help lists the flags; PORT and BAGI_ROOMS_* are read too
build/macos-debug/bin/BagiMahjong                                   # twice: Host in one window, Join with its code in the other
ctest --preset macos-debug -R BagiMahjongRoomSmoke                  # starts it, plays hands with four clients, a reconnect
docker build -f engine/tools/rooms/Dockerfile --build-arg SERVER_TARGET=BagiMahjongServer -t bagi-mahjong-server .
```

**The rating** of a signed-in player is read from the points of a match on one scale with the computers: level 8 is 2000, one level is 100, a new account starts at 1500 (level 3), so "1700 plays like level 5" (`docs/online-rating.md`; the measurement: `docs/rating-by-points.md`). **The room server and the web page are redeployed together:** the level number of a room option and the rating record (`format` 2) mean the new scale on both sides, and an account's old record counts as never played until its next rated match.

Hosting (Railway, the settings, the proxy): `engine/tools/rooms/README.md`, "Hosting the room server". The server runs the rules, so a change in `src/Mahjong/Game/` needs a new image together with the client. The kept room and the name are saved in `saves/` (the token is a secret in a plain file).

## How to play

Pick `Person` or `Computer` for each seat, then `Start`. Click a tile of your hand to discard it; everything else (`Mahjong!`, `Pung`, `Kong`, `Chow`, `Add to pung`, `Pass`, the `Ready hand` switch) is a button that shows only when it is legal. **Hints** show the tiles your waiting hand needs and what a computer would do in your place; they never play for you. The match and the seat choice are saved as you play (`saves/`), so the game offers `Continue`.

## Third-party content

The game adds one thing of others to a build, the generated sounds of `assets/sounds/` (Stable Audio Open 1.0, under the licence of the model: `THIRD_PARTY_NOTICES.md`). The tile, emblem, UI icon and web app icon pictures are drawn by the `tools/make_*.py` scripts (with a rasterizer and a bitmap font of this repository), it has no font file and no library beyond the engine's, and the `package.json` files only pin the SDK that deploys, of which nothing reaches the page. Notices come from that file and the engine's table, `engine/THIRD_PARTY_NOTICES.md`: a build writes `THIRD_PARTY_NOTICES.txt` next to the desktop executable, the web package publishes `third-party-notices.txt`, linked from the loading panel of the engine's page, and ctest `BagiMahjongThirdPartyNotices` checks the desktop file.

The next thing of others that ships (a library, font, picture or sound; an accepted `artgen` asset too, under its model's licence: "Generated content" of the engine's table) gets its row there in the same commit, paths from the game root.

## Layout

| Path | What |
|------|------|
| `src/Mahjong/` | the game: rules and computer players (`Game/`), pure scene logic (`Table/`), scene components (`Components/`), saves, arena, analyzer |
| `config/`, `assets/` | the scene, one file per node, the strings in two languages, the tile atlas |
| `mobile/config/` | the settings of the phone build over the engine's |
| `tests/` | gtest cases and the control API smoke |
| `tools/`, `docs/`, `web/`, `CI/` | tile art and screenshots, the docs above, the web app, setup and the VS Code workspace |
| `engine/` | the engine; changes go to its game branch `mahjong/<user>/<pc>`, pushed before the game, then the pointer moves here |

Known problems and ideas live in the todo store, not in git. The contracts of the code: `CLAUDE.md` and the nested ones.

New to the engine: its guide, one task per page, `engine/docs/guide/README.md`.
