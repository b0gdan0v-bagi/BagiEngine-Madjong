---
paths:
  - "tools/arena_project/**"
  - "docs/arena-lab.md"
  - "tests/arena_*"
---

# The arena of this repository

Read by the engine's arena runner (`engine/tools/arena/CLAUDE.md`, "The rules block"). The program is `BagiMahjongArena` (`docs/bot-arena.md`), and a run takes its release build: `cmake --preset windows-clang-release` (macOS: `macos-release`), then `cmake --build --preset <p> --target BagiMahjongArena`. The adapter, the task files and the file of the seed ranges already played are in `tools/arena_project/` (`tools/CLAUDE.md`). Writing a task and running it: `docs/arena-lab.md`.

## Arena

```json
{"game": "mahjong", "adapter": "tools/arena_project/adapter.py", "tasks": "tools/arena_project/tasks",
 "runTool": ["{python}", "{engine}/tools/arena/arena.py", "--root", "{root}"],
 "seedRanges": "tools/arena_project/seed_ranges.json"}
```
