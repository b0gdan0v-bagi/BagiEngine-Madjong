# Rules/ — the rule presets

`RulePresets.h`: a `RuleSet` (`../Game/RuleSet.h`) under a name, with the hash of its values. Reading is here because `Game/` knows no XML. Nothing here needs a `CoreManager`: the tools have none.

The scoring, the payments and the conditions of a win are still C++ in `../Game/`; before moving any of it into the rules data read `docs/rules-in-data.md` (what becomes data, the proposed file, the hash, the proof).

## The files

`config/rules/MahjongRules<Name>.xml`, one preset each (the stem has to be unique under `config/`, which the engine scans as a whole): `classic`, the house variants `no-one-suit`, `no-east-factor`, `no-calling`, and `classic-flowers` (the classic with the flower and season tiles).

- **Compiled in:** the root `CMakeLists.txt` writes their text into `Generated/MahjongRulePresetFiles.h`, because the tools have no content roots and the room server's image holds the executable only. The game reads none through `ConfigManager`; an edit needs a build (which configures again by itself).
- **Format:** root `rules` with `name` (`a-z0-9-`) and an optional `base`, the preset the file is read over. The rest is the reflection's XML form of `RuleSet`: its numbers and the switch `flowers` as attributes of the root; `points`, `doubles`, `limitHands` and `play` as elements. A file lists only what it changes; an absent value keeps the base's, inside an element too (no base: the classic, `RuleSet{}`).
- `classic` lists every value, as the template of a new preset, so a new field of `RuleSet` goes there.
- **Strict:** an unknown key, a bad value, a name used twice in one element (the XML reader would drop the second without a word), rules no match starts with at the default settings and a rounding above the default limit are errors.
- A file of one's own, outside the build, is given to a tool as `--rules=<file>` (`ToolsCommon/RulesOption`); the game and the server know the shipped names only.

## The tile set

`flowers` of a preset says its match is played with the 144-tile set. A hand reads `MahjongSettings::flowers` alone, which `ApplyPreset` sets: on under such a preset; under any other it stays on only when something else turned it on (the `flowers` option beside rules without them), so the tiles a preset brought go with it. Settings with flowers in the rules and the switch off are not playable (`IsPlayable`), so no start, log or request makes a preset name mean another tile set.

## The hash

A match log, and so a save, carries a preset as its name and hash; the settings carry the name (`MahjongSettings::rulesName`, the classic as empty: `ApplyPreset`). `RulesHash` is over the values, not the name or the text of a file, so a comment or a changed order in a file moves nothing. `ResolvePresetIdentity(name, hashText)` is the one check of such a pair, for every reader (the log, the room's view); the words of a refusal stay the reader's. Changing a value of a shipped preset is changing its identity: add a preset under a new name instead. A field added to `RuleSet` must stay out of the hash at the value that keeps the old play (`HashFields` in `RuleSet.cpp`, as `flowers` while false).
