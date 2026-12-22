# Third-party notices

What **this repository** carries into a game that was not made by its own code or scripts. What the engine carries is in
`engine/THIRD_PARTY_NOTICES.md`; a build writes both tables into `THIRD_PARTY_NOTICES.txt`. A new asset or library of others adds its row
in the same commit.

## Android builds

An Android build adds one more section to `THIRD_PARTY_NOTICES.txt`, after both tables: the licence texts of the NDK that linked the APK's libraries (the LLVM runtime, bionic's start and end objects, with a debug build cpufeatures). They lie outside any checkout, so they are no table row; the engine's Android build appends them after the tables (`engine/tools/mobile/android_notices.py`), and `engine/tools/mobile/apk_target.py` refuses an APK without them, at the build and at the publish. What the NDK puts into an APK: `engine/THIRD_PARTY_NOTICES.md`, "Android builds".

## Generated sounds

Made with Stable Audio Open 1.0 (Stability AI) through the engine's art pipeline and picked by the owner by ear. The model itself is not
shipped. Its licence, the Stability AI Community License, covers the use of what it makes: commercial use is free while the business makes
under USD 1M a year (`engine/THIRD_PARTY_NOTICES.md`, "Generated content"). The file `<name>.artgen.json` beside each clip names the
model files, the prompt, the seed and the processing; it stays out of the web package.

| Path | Component | Version | Licence | Licence file | In a game |
|------|-----------|---------|---------|--------------|-----------|
| `assets/sounds/draw.wav` | the sound of a tile drawn, generated with Stable Audio Open 1.0 (Stability AI), played at half speed | seed 1795725274 | Stability AI Community License (the model's output) | none: the model is not shipped | ships |
| `assets/sounds/discard.wav` | the sound of a tile discarded, generated with Stable Audio Open 1.0 (Stability AI) | seed 2376858412 | Stability AI Community License (the model's output) | none: the model is not shipped | ships |
| `assets/sounds/chow.wav` | the sound of a chow, generated with Stable Audio Open 1.0 (Stability AI), played at half speed | seed 1795725273 | Stability AI Community License (the model's output) | none: the model is not shipped | ships |
| `assets/sounds/pung.wav` | the sound of a pung, generated with Stable Audio Open 1.0 (Stability AI) | seed 1395992643 | Stability AI Community License (the model's output) | none: the model is not shipped | ships |
| `assets/sounds/kong.wav` | the sound of a kong, generated with Stable Audio Open 1.0 (Stability AI), played at half speed | seed 1795725271 | Stability AI Community License (the model's output) | none: the model is not shipped | ships |
| `assets/sounds/win.wav` | the sound of a win, generated with Stable Audio Open 1.0 (Stability AI) | seed 2702511614 | Stability AI Community License (the model's output) | none: the model is not shipped | ships |
| `assets/sounds/drawn_hand.wav` | the sound of a drawn hand, generated with Stable Audio Open 1.0 (Stability AI) | seed 1116180713 | Stability AI Community License (the model's output) | none: the model is not shipped | ships |
| `assets/sounds/click.wav` | the sound of a button, generated with Stable Audio Open 1.0 (Stability AI) | seed 1395992641 | Stability AI Community License (the model's output) | none: the model is not shipped | ships |
