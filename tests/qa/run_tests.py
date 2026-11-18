#!/usr/bin/env python3
"""Runs the unit tests of tests/qa (ctest entry MahjongQaChecks; no game, no build). Standard library only.

Exit codes: 0 every test passed; 1 a test failed; 77 nothing failed but a test was skipped, which ctest reads as "skipped" (a plain
`unittest` run counts a skip as success: the tests that need the engine's `tools/qa` skip when the checkout has none, and that must not
look like a pass).
"""

import sys
import unittest
from pathlib import Path

SKIPPED_EXIT_CODE = 77
QA_DIR = Path(__file__).resolve().parent


def main():
    suite = unittest.defaultTestLoader.discover(str(QA_DIR), top_level_dir=str(QA_DIR))
    result = unittest.TextTestRunner(verbosity=1).run(suite)
    if not result.wasSuccessful():
        return 1
    return SKIPPED_EXIT_CODE if result.skipped else 0


if __name__ == "__main__":
    sys.exit(main())
