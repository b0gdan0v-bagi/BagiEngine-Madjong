#!/usr/bin/env python3
"""A stand-in for BagiMahjongArena in tests/arena_adapter_test.py: a `bagi-arena-report` that is a function of the flags.

A player is worth the level its spec starts with; the half-width of an interval is `HALF_AT_ONE_SEED / sqrt(seeds)`. A file a
flag names is opened from the working folder, so a run that did not copy it fails.
"""

import json
import math
import sys
from pathlib import Path

HALF_AT_ONE_SEED = 10.0
SHIPPED_RULES_HASH = "0000000000000000"


def named_file(spec: str):
    if spec.startswith("net:"):
        return spec[len("net:"):]
    return spec.partition("@")[2] or None


def worth(spec: str) -> float:
    level = spec.partition("@")[0]
    return float(level) if level.isdigit() else 0.0


def interval(mean: float, seeds: int) -> dict:
    return {"mean": mean, "half": HALF_AT_ONE_SEED / math.sqrt(seeds), "hasInterval": True}


def main(arguments: list) -> int:
    flags = dict(argument[2:].partition("=")[::2] for argument in arguments)
    focus, seeds, rules = flags["focus"].split(","), int(flags["seeds"]), flags["rules"]
    for path in filter(None, map(named_file, [*focus, flags["others"]])):
        Path(path).read_bytes()
    entries = []
    for index, spec in enumerate(focus):
        gain = worth(spec) - worth(focus[0])
        paired = None if index == 0 else {"against": focus[0], "pointsPerHand": interval(gain, seeds), "winPercent": interval(gain, seeds)}
        entries.append({"name": spec, "hands": 4 * seeds, "pointsPerHand": interval(worth(spec), seeds),
                        "winPercent": interval(20 + worth(spec), seeds), "paired": paired})
    document = {"format": "bagi-arena-report", "version": 1, "first": int(flags["first"]), "seeds": seeds, "others": flags["others"],
                "handsPerFocus": 4 * seeds, "focus": entries}
    if rules.endswith(".xml"):
        Path(rules).read_bytes()
        document["rules"] = {"name": Path(rules).stem, "hash": SHIPPED_RULES_HASH}
    elif rules != "classic":
        document["rules"] = {"name": rules, "hash": SHIPPED_RULES_HASH}
    print(json.dumps(document))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
