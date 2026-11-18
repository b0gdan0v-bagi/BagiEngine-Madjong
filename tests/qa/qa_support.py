"""What the tests of tests/qa share: the engine's `tools/qa` on `sys.path` and the invariants module loaded as the QA tools load it.

Importing this module raises `unittest.SkipTest` when the engine checkout has no `tools/qa` (a plain `unittest` run counts a skip as
success; `run_tests.py` turns "everything skipped" into the exit code 77 that ctest reads as skipped).
"""

import copy
import os
import sys
import unittest
from pathlib import Path

QA_DIR = Path(__file__).resolve().parent
REPOSITORY = QA_DIR.parents[1]
ENGINE_DIR = Path(os.environ.get("BAGI_ENGINE_DIR") or REPOSITORY / "engine")
ENGINE_QA_DIR = ENGINE_DIR / "tools" / "qa"

if not (ENGINE_QA_DIR / "bagi_qa_checks.py").is_file():
    raise unittest.SkipTest(f"the engine has no tools/qa at {ENGINE_QA_DIR} (BAGI_ENGINE_DIR, or the engine submodule is not checked out)")

sys.path.insert(0, str(ENGINE_QA_DIR))
sys.path.insert(0, str(QA_DIR))

import bagi_qa_checks  # noqa: E402

INVARIANTS = bagi_qa_checks.load_invariants(QA_DIR / "invariants.py")


def names(violations):
    """The sorted names of what a check returned (a `Violation` or a plain pair)."""
    return sorted(violation[0] for violation in violations)


def edited(value, *changes):
    """A deep copy of `value` with each `(path, new)` of `changes` set: a path is a tuple of keys and indexes."""
    copied = copy.deepcopy(value)
    for path, new in changes:
        target = copied
        for key in path[:-1]:
            target = target[key]
        target[path[-1]] = new
    return copied
