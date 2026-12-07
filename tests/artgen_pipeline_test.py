#!/usr/bin/env python3
"""Test of the pipeline `artgen` of pipelines.toml against the ComfyUI presets of artgen/presets/.

    python3 tests/artgen_pipeline_test.py

The block is what `artgen.py pipeline` prints (engine/tools/artgen/ci/CLAUDE.md); a preset added or removed makes the check fail until
the block is printed again. The engine is taken from BAGI_ENGINE_DIR, else engine/. Nothing is generated. Registered as the ctest
entry MahjongArtgenPipeline.
"""

import os
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

if sys.version_info < (3, 11):
    print("skipped: reading pipelines.toml needs Python 3.11")
    sys.exit(77)

REPOSITORY = Path(__file__).resolve().parents[1]
ENGINE = Path(os.environ.get("BAGI_ENGINE_DIR") or REPOSITORY / "engine")
ARTGEN = ENGINE / "tools" / "artgen" / "artgen.py"


def check(game_root: Path) -> subprocess.CompletedProcess:
    return subprocess.run([sys.executable, "-B", str(ARTGEN), "pipeline", "--check", str(REPOSITORY / "pipelines.toml"),
                           "--game-root", str(game_root)], stdin=subprocess.DEVNULL, capture_output=True, encoding="utf-8",
                          timeout=30, check=False)


class ArtgenPipelineTest(unittest.TestCase):
    def test_the_block_fits_the_presets(self):
        answer = check(REPOSITORY)
        self.assertEqual(answer.returncode, 0, answer.stdout + answer.stderr)

    def test_a_new_preset_fails_the_check(self):
        with tempfile.TemporaryDirectory() as folder:
            game = Path(folder)
            shutil.copytree(REPOSITORY / "artgen" / "presets", game / "artgen" / "presets")
            shutil.copy(game / "artgen" / "presets" / "mahjong_tile.json", game / "artgen" / "presets" / "mahjong_extra.json")
            answer = check(game)
        self.assertEqual(answer.returncode, 1, answer.stdout + answer.stderr)
        self.assertIn("mahjong_extra", answer.stdout + answer.stderr)


if __name__ == "__main__":
    unittest.main()
