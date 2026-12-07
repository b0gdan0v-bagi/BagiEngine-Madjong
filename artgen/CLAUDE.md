# artgen/ - the presets of the game's art pipeline

The sounds of the table (`assets/sounds/<cue>.wav`; which cue plays when: `src/Mahjong/Components/CLAUDE.md`, "The sound") are made by `/artgen` with the presets `mahjong_tile`, `mahjong_knock` and `mahjong_chime` of `presets/`. Each clip was picked by the owner by ear; the settings of its Accept are in `<cue>.artgen.json` beside it. A clip with `slowed` there plays at half speed: after the Accept the rate in its WAV header was halved, so a new Accept over it needs that again.

The CI page orders a batch with the pipeline `artgen` of `pipelines.toml`, which is the output of `python3 engine/tools/artgen/artgen.py pipeline --game-root . --title Mahjong` (do not edit it by hand): after a preset is added, removed or renamed here, print it again over the old block, or `MahjongArtgenPipeline` fails. The picks come back with `artgen.py accept --ci-run N` (`engine/tools/artgen/ci/CLAUDE.md`).
