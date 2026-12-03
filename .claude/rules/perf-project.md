---
paths:
  - "engine/tools/perf/**/*"
  - "src/Mahjong/Arena/**/*"
  - "src/Mahjong/ToolsCommon/**/*"
  - "src/Mahjong/Game/ComputerSearch*"
---

# The benchmarks of this repository

Read by the skills `perf`, `perf-investigate` and `perf-render` and by the sentinel step of `todo-merge` (`.claude/skills/perf/SKILL.md`; the runner and the format of the set: `engine/tools/perf/CLAUDE.md`). The engine has a file of the same name with its own set; the skills are the same text in both.

## Benchmark set

```json
{
  "area": "mahjong",
  "preset": {"macos": "macos-release", "windows": "windows-clang-release"},
  "profilePreset": {"macos": "macos-profile", "windows": "windows-clang-profile-editor"},
  "targets": ["BagiMahjong", "BagiMahjongArena", "MahjongTests", "MahjongToolsTests"],
  "repetitions": 5,
  "thresholdPercent": 3,
  "benchmarks": [
    {
      "name": "arena-decision",
      "about": "the Normal bot and its three Normal opponents, 60 seeds, one thread: microseconds per decision",
      "fast": true,
      "command": ["{bin}/BagiMahjongArena", "--focus=normal", "--others=normal", "--seeds=60", "--time"],
      "traceCommand": ["{bin}/BagiMahjongArena", "--focus=normal", "--others=normal", "--seeds=60", "--time", "--trace={trace}"],
      "metrics": {
        "normal_us": {"source": "regex", "pattern": "^normal\\s+\\d+\\s+([0-9.]+)\\s+[0-9.]+\\s*$", "unit": "us/decision", "better": "lower"},
        "others_us": {"source": "regex", "pattern": "^\\s+others \\(3 seats\\)\\s+\\d+\\s+([0-9.]+)\\s+[0-9.]+\\s*$", "unit": "us/decision", "better": "lower"},
        "wall_s": {"source": "wall", "unit": "s", "better": "lower", "gate": false}
      }
    },
    {
      "name": "arena-easy",
      "about": "the Easy bot and its three Easy opponents, 60 seeds, one thread: microseconds per decision",
      "fast": false,
      "command": ["{bin}/BagiMahjongArena", "--focus=easy", "--others=easy", "--seeds=60", "--time"],
      "traceCommand": ["{bin}/BagiMahjongArena", "--focus=easy", "--others=easy", "--seeds=60", "--time", "--trace={trace}"],
      "metrics": {
        "easy_us": {"source": "regex", "pattern": "^easy\\s+\\d+\\s+([0-9.]+)\\s+[0-9.]+\\s*$", "unit": "us/decision", "better": "lower"},
        "others_us": {"source": "regex", "pattern": "^\\s+others \\(3 seats\\)\\s+\\d+\\s+([0-9.]+)\\s+[0-9.]+\\s*$", "unit": "us/decision", "better": "lower"},
        "wall_s": {"source": "wall", "unit": "s", "better": "lower", "gate": false}
      }
    },
    {
      "name": "arena-search",
      "about": "the search player (2 worlds, 3 candidates) against Normal, 6 seeds: microseconds per decision, i.e. per batch of rollouts",
      "fast": true,
      "command": ["{bin}/BagiMahjongArena", "--focus=normal:searchWorlds=2,searchCandidates=3", "--others=normal", "--seeds=6", "--time"],
      "traceCommand": ["{bin}/BagiMahjongArena", "--focus=normal:searchWorlds=2,searchCandidates=3", "--others=normal", "--seeds=6", "--time", "--trace={trace}"],
      "metrics": {
        "search_us": {"source": "regex", "pattern": "^normal:\\S+\\s+\\d+\\s+([0-9.]+)\\s+[0-9.]+\\s*$", "unit": "us/decision", "better": "lower"}
      }
    },
    {
      "name": "table-frames",
      "about": "the table under the open Setup without a window: 600 frames after 120 of warm-up",
      "fast": true,
      "command": ["{python}", "{engine}/tools/perf/headless_frames.py", "--exe", "{bin}/BagiMahjong", "--frames", "600"],
      "traceCommand": ["{python}", "{engine}/tools/perf/headless_frames.py", "--exe", "{bin}/BagiMahjong", "--frames", "600", "--trace", "{trace}"],
      "metrics": {
        "fps": {"source": "json", "key": "framesPerSecond", "unit": "frames/s", "better": "higher"},
        "cpu_ms": {"source": "json", "key": "cpuMs", "unit": "ms/frame", "better": "lower"},
        "work_ms": {"source": "json", "key": "workMs", "unit": "ms/frame", "better": "lower"},
        "draw_calls": {"source": "json", "key": "drawCalls", "unit": "per frame", "better": "lower", "gate": false}
      }
    },
    {
      "name": "table-sdl-gpu",
      "about": "the table of a fixed deal at the person's turn on SDL GPU, in a hidden window: draw calls, batch breaks, uploads; info only",
      "fast": true,
      "command": ["{python}", "{engine}/tools/perf/headless_frames.py", "--exe", "{bin}/BagiMahjong", "--backend", "sdl-gpu", "--call", "reset", "{\"seed\": 1, \"seats\": \"PCCC\"}", "--frames", "600"],
      "traceCommand": ["{python}", "{engine}/tools/perf/headless_frames.py", "--exe", "{bin}/BagiMahjong", "--backend", "sdl-gpu", "--call", "reset", "{\"seed\": 1, \"seats\": \"PCCC\"}", "--frames", "600", "--trace", "{trace}"],
      "metrics": {
        "draw_calls": {"source": "json", "key": "drawCalls", "unit": "per frame", "better": "lower", "gate": false},
        "primitives": {"source": "json", "key": "primitives", "unit": "per frame", "better": "lower", "gate": false},
        "break_texture": {"source": "json", "key": "batchBreakTexture", "unit": "per frame", "better": "lower", "gate": false},
        "break_blend": {"source": "json", "key": "batchBreakBlend", "unit": "per frame", "better": "lower", "gate": false},
        "break_clip": {"source": "json", "key": "batchBreakClip", "unit": "per frame", "better": "lower", "gate": false},
        "break_unbatched": {"source": "json", "key": "batchBreakUnbatched", "unit": "per frame", "better": "lower", "gate": false},
        "break_boundary": {"source": "json", "key": "batchBreakBoundary", "unit": "per frame", "better": "lower", "gate": false},
        "geometry_bytes": {"source": "json", "key": "geometryUploadBytes", "unit": "bytes/frame", "better": "lower", "gate": false},
        "texture_bytes": {"source": "json", "key": "textureUploadBytes", "unit": "bytes/frame", "better": "lower", "gate": false},
        "cpu_ms": {"source": "json", "key": "cpuMs", "unit": "ms/frame", "better": "lower", "gate": false},
        "work_ms": {"source": "json", "key": "workMs", "unit": "ms/frame", "better": "lower", "gate": false}
      }
    },
    {
      "name": "table-vulkan",
      "about": "the same on Vulkan, with the GPU time; skipped on a machine without it; info only",
      "fast": true,
      "command": ["{python}", "{engine}/tools/perf/headless_frames.py", "--exe", "{bin}/BagiMahjong", "--backend", "vulkan", "--call", "reset", "{\"seed\": 1, \"seats\": \"PCCC\"}", "--frames", "600"],
      "traceCommand": ["{python}", "{engine}/tools/perf/headless_frames.py", "--exe", "{bin}/BagiMahjong", "--backend", "vulkan", "--call", "reset", "{\"seed\": 1, \"seats\": \"PCCC\"}", "--frames", "600", "--trace", "{trace}"],
      "metrics": {
        "draw_calls": {"source": "json", "key": "drawCalls", "unit": "per frame", "better": "lower", "gate": false},
        "primitives": {"source": "json", "key": "primitives", "unit": "per frame", "better": "lower", "gate": false},
        "break_texture": {"source": "json", "key": "batchBreakTexture", "unit": "per frame", "better": "lower", "gate": false},
        "break_blend": {"source": "json", "key": "batchBreakBlend", "unit": "per frame", "better": "lower", "gate": false},
        "break_clip": {"source": "json", "key": "batchBreakClip", "unit": "per frame", "better": "lower", "gate": false},
        "break_unbatched": {"source": "json", "key": "batchBreakUnbatched", "unit": "per frame", "better": "lower", "gate": false},
        "break_boundary": {"source": "json", "key": "batchBreakBoundary", "unit": "per frame", "better": "lower", "gate": false},
        "geometry_bytes": {"source": "json", "key": "geometryUploadBytes", "unit": "bytes/frame", "better": "lower", "gate": false},
        "texture_bytes": {"source": "json", "key": "textureUploadBytes", "unit": "bytes/frame", "better": "lower", "gate": false},
        "cpu_ms": {"source": "json", "key": "cpuMs", "unit": "ms/frame", "better": "lower", "gate": false},
        "work_ms": {"source": "json", "key": "workMs", "unit": "ms/frame", "better": "lower", "gate": false},
        "gpu_ms": {"source": "json", "key": "gpuMs", "unit": "ms/frame", "better": "lower", "gate": false}
      }
    },
    {
      "name": "editor-frame",
      "about": "the frame of a headless editor with the game's scene (tools/perf/editor_frames.py): a fixed deal at the person's turn, the Viewport, the Scene Editor (node Table, MahjongTableComponent open) and the Game panel, 300 frames after 120 of warm-up. It needs the editor build; info only",
      "fast": false,
      "preset": {"macos": "macos-release-editor", "windows": "windows-msvc-release-editor"},
      "profilePreset": {"macos": "macos-profile-editor", "windows": "windows-clang-profile-editor"},
      "targets": ["BagiMahjong"],
      "timeoutSeconds": 300,
      "command": ["{python}", "{engine}/tools/perf/editor_frames.py", "--exe", "{bin}/BagiMahjong", "--reset", "{\"seed\": 1, \"seats\": \"PCCC\"}", "--select", "Table", "--component", "MahjongTableComponent", "--frames", "300", "--warmup", "120"],
      "traceCommand": ["{python}", "{engine}/tools/perf/editor_frames.py", "--exe", "{bin}/BagiMahjong", "--reset", "{\"seed\": 1, \"seats\": \"PCCC\"}", "--select", "Table", "--component", "MahjongTableComponent", "--frames", "300", "--warmup", "120", "--trace", "{trace}"],
      "metrics": {
        "work_ms_p50": {"source": "json", "key": "workMsP50", "unit": "ms/frame", "better": "lower", "gate": false},
        "work_ms_p99": {"source": "json", "key": "workMsP99", "unit": "ms/frame", "better": "lower", "gate": false},
        "cpu_ms_p50": {"source": "json", "key": "cpuMsP50", "unit": "ms/frame", "better": "lower", "gate": false},
        "draw_calls": {"source": "json", "key": "drawCalls", "unit": "per frame", "better": "lower", "gate": false}
      }
    },
    {
      "name": "tests",
      "about": "the product tests (MahjongTests) in one process, one thread",
      "repetitions": 3,
      "warmup": 0,
      "command": ["{bin}/MahjongTests", "--gtest_brief=1"],
      "metrics": {
        "wall_s": {"source": "wall", "unit": "s", "better": "lower"}
      }
    },
    {
      "name": "tools-tests",
      "about": "the tool tests (MahjongToolsTests) in one process, one thread",
      "repetitions": 3,
      "warmup": 0,
      "command": ["{bin}/MahjongToolsTests", "--gtest_brief=1"],
      "metrics": {
        "wall_s": {"source": "wall", "unit": "s", "better": "lower"}
      }
    }
  ]
}
```

## Rendering (`/perf-render`)

- **Target** when none is named: `table-frames`, the benchmark that measures the game's own frame (`editor-frame` draws too, but measures the editor with the table in it). The game's name in a scenario header is `Mahjong`.
- **Every command that starts the game**, `perf.py` included, runs with `BAGI_MAHJONG_SAVE_DIR=` set empty: saving is then off, so no saved match takes the table.
- **Headless counts:** the command of `table-frames`. It makes no call, so it draws what the game starts with, the table under the open `Setup`. A comparison made by hand adds `--call reset '{"seed": 1, "seats": "PCCC"}'`: a fixed deal, the table played up to the person's turn (`CCCC` instead plays the whole hand inside the call and leaves the score table up). The set's command stays as it is.
- **Counts on a GPU backend** (draw calls, batch breaks, uploads, GPU time): `table-sdl-gpu`, `table-vulkan`.
- **Windowed run with a trace:** `BagiMahjong` of the `profilePreset` and a scenario in the scratchpad.

  ```bash
  cmake --preset macos-profile && cmake --build --preset macos-profile --target BagiMahjong
  BAGI_MAHJONG_SAVE_DIR= python3 engine/tools/control/bagi_play.py build/macos-profile/bin/BagiMahjong <scratchpad>/render.jsonl
  python3 engine/tools/perf/trace_summary.py <scratchpad>/game.json --top 30
  ```

  ```jsonl
  {"scenario": 1, "game": "Mahjong", "flags": ["--hidden-window", "--backend=vulkan", "--manual-clock", "--trace=<scratchpad>/game.json"], "title": "render"}
  {"method": "reset", "params": {"seed": 1, "seats": "PCCC"}}
  {"method": "step", "params": {"frames": 300}}
  {"method": "quit"}
  ```

- **Other screens** are reached with the calls `tools/ui_shots.py` makes for them (before the `step`; a screen that opens needs its motion frames before the next click).

## Notes

- **The seed of a match is random** (`MahjongGame`, `std::random_device`), so `table-frames` plays another deal each run: its draw calls move a little, which is why they are not gated. The arena runs are the same bytes every run; only their time moves.
- Headless, the present of the SDL software renderer is about 97 % of a frame (5.9 of 6 ms on the owner's M4 Pro), whatever the scene draws; `work_ms` (the frame without the present) is the number that moves with the table's code.
- The set names presets for macOS and Windows only: on a desktop Linux or WSL `perf.py` stops with "names no preset for linux" until the engine has desktop Linux presets (entry `test-gaps-platforms`) and the set's preset objects get a `linux` key.
- `table-sdl-gpu` and `table-vulkan` play one fixed deal, so their counts are the same every run. They measure the table itself; `table-frames` measures `Setup` over it, so it moves when that screen does. Both run on the manual clock and step every frame: what the on-demand mode saves at rest is not in the set.
- `editor-frame` builds its own editor preset (so it is not `fast`) and gates nothing. Release counts no allocations: read them with `perf.py --trace editor-frame`. On Windows it is reported `SKIPPED`, because `editor_frames.py` looks for the executable without `.exe`.
- `perf.py --trace arena-*` records the arena's zones in the profile build (`docs/bot-arena.md`, "A trace of a run"); without `--trace` the timed commands have no recorder and their zones compile out. The functions inside a zone are the sampling profiler's (`perf-investigate`).
- The web has no benchmark in the set; its profiler is the `web-release-stats` build (`docs/web.md`, "Profiling in the browser").
- The sentinel (`todo-merge`): `ask` (it is offered after a merge, not run by itself). Its commands: the fast run `BAGI_MAHJONG_SAVE_DIR= python3 engine/tools/perf/perf.py --fast --json <scratchpad>/sentinel-<branch-id>.json` after the preflight of `.claude/skills/perf/SKILL.md` step 1; the repeat of the regressed ones `BAGI_MAHJONG_SAVE_DIR= python3 engine/tools/perf/perf.py --only <names> --repetitions 10 --no-build`; the investigate command an entry ends with: `/perf-investigate <benchmark>`. A report whose baseline is unavailable (`baselineError`) compared nothing: say that, never "no regression".
