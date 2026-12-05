"""The kind `sieve` of the mahjong arena: many weight sets around a level, ranked in stages, the better part on more seeds, until a few
are ordered by a narrow interval; the best one is then judged on seeds the ranking never saw (`docs/bot-weights.md`, "The sieve").

The task says the stages, their seeds and the rule of the verdict; how new sets are drawn is code. A run is a deterministic function
of the task and the arena's answers: one rng, seeded by the task, is consumed by the stages in file order.

A set is the ten weights of the level, times `SCALE`: the ratings are linear in the weights, so the play is the same and a small
weight moves in finer steps. A set's number is its paired difference to the level over the stage's own seeds only.
"""

import math
import random

import arena_api

# In the order of a spec: `WEIGHTS` of tools/mahjong_tune.py, which a run's copy of this folder cannot import.
WEIGHT_NAMES = ("wShanten", "wAcceptance", "wKeep", "wSafe", "wClaimRank", "wClaimValue", "wClaimMargin", "wClaimWall", "wValueDiscard", "wValueClaim")
WEIGHT_MAX = 65535  # `kWeightMax` of ComputerLevel.h

BASE = "8"
# The player that plays as `BASE` in every call: the level without the network of the classic rules, which reads no weight.
BASE_PLAYER = f"{BASE}:classicNet=0"
# `kLevel7Profile` of ComputerLevel.h, which that player plays by; the twin call of a run checks it against the arena's own level.
LEVEL_WEIGHTS = (7698, 8, 1, 1, 0, 6229, 1358, 0, 4, 2)
SCALE = 4
CENTRE = tuple(weight * SCALE for weight in LEVEL_WEIGHTS)

DEFAULT_OTHERS = "normal"
RANKED_BY = "points"  # the metric of the adapter that orders the sets of a stage
TWIN_SEEDS = 2000
TABLE_ROWS = 16

# ----- the sampling -----

# Per weight, the spread of the logarithm: wide for the small ones, whose effect is small.
SPREADS = {"wShanten": 0.3, "wAcceptance": 0.5, "wKeep": 1.0, "wSafe": 1.0, "wClaimRank": 0.0, "wClaimValue": 0.4, "wClaimMargin": 0.6, "wClaimWall": 0.0,
           "wValueDiscard": 0.6, "wValueClaim": 0.6}
# The weights that are 0 in the level: how often a set has one, and the largest it starts with (the logarithm is uniform).
ZERO_SHARE = 0.4
ZERO_MAXIMUM = 4000
MOVED_SHARE = 0.5  # how many of the weights a set moves, on average: a change of one is easier to see than of ten
CHILD_SPREAD = 0.35  # the spread of a child, of the first one's


def clamp_weight(value: float) -> int:
    return max(0, min(WEIGHT_MAX, round(value)))


def mutate(weights, rng: random.Random, spread: float) -> tuple:
    """`weights` with about `MOVED_SHARE` of them moved."""
    moved = []
    for name, value in zip(WEIGHT_NAMES, weights):
        if rng.random() >= MOVED_SHARE:
            moved.append(value)
        elif value == 0:
            started = rng.random() < ZERO_SHARE
            moved.append(clamp_weight(math.exp(rng.uniform(0.0, math.log(ZERO_MAXIMUM)))) if started else 0)
        else:
            sigma = SPREADS[name] or 1.0
            moved.append(clamp_weight(value * math.exp(rng.gauss(0.0, sigma * spread))))
    return tuple(moved)


def fill(count: int, known, make) -> list:
    """`count` sets of `make`, none of them twice or in `known`."""
    seen = {CENTRE, *known}
    sets = []
    while len(sets) < count:
        weights = make()
        if weights not in seen:
            seen.add(weights)
            sets.append(weights)
    return sets


def first_sets(count: int, rng: random.Random) -> list:
    return fill(count, (), lambda: mutate(CENTRE, rng, rng.choice((0.5, 1.0))))


def children(count: int, parents, rng: random.Random) -> list:
    """Sets that take each weight from one of two parents, then move a little."""
    def make() -> tuple:
        first, second = rng.sample(list(parents), 2)
        return mutate(tuple(rng.choice(pair) for pair in zip(first, second)), rng, CHILD_SPREAD)
    return fill(count, parents, make)


# ----- the ranking -----

MAX_CELLS = 1_000_000  # seeds times players of one call of the arena (`kMaxSeeds`)
SETS_A_CALL = 64  # a Windows command line holds about 200 specs


def spec_of(weights) -> str:
    """The arena player of a set, as `weights_spec` of tools/mahjong_tune.py writes it."""
    knobs = ",".join(f"{name}={value}" for name, value in zip(WEIGHT_NAMES, weights))
    return f"{BASE_PLAYER},weighted=1,{knobs}"


def portions(first: int, seeds: int, players: int, portion_cells: int) -> list:
    """The calls of `players` participants a range is cut into, as first seed and count; a rest of one seed, which has no interval,
    joins the portion before it."""
    # The room below the arena's limit is for that joined seed.
    size = max(2, min(portion_cells, MAX_CELLS - players) // players)
    parts = [(first + done, min(size, seeds - done)) for done in range(0, seeds, size)]
    if len(parts) > 1 and parts[-1][1] == 1:
        parts[-2:] = [(parts[-2][0], parts[-2][1] + 1)]
    return parts


def points_of(entry: arena_api.Entry) -> arena_api.Cell:
    return entry.paired[RANKED_BY]


def above(cell: arena_api.Cell) -> bool:
    return cell.mean - cell.half > 0


def below(cell: arena_api.Cell) -> bool:
    return cell.mean + cell.half < 0


def best(sets, entries, keep: int) -> list:
    """The `keep` sets of the most points, best first; equal ones in their order."""
    return [sets[index] for index in sorted(range(len(sets)), key=lambda index: (-points_of(entries[index]).mean, index))[:keep]]


def drawn_sets(source: dict, kept: dict, rng: random.Random) -> list:
    """The sets that enter a stage whose `sets` is `source`, with what the earlier stages `kept` by name."""
    if "sample" in source:
        return first_sets(source["sample"], rng)
    if "from" in source:
        return list(dict.fromkeys(weights for name in source["from"] for weights in kept[name]))
    return children(source["count"], kept[source["childrenOf"]], rng)


# ----- the report -----


def weights_text(weights) -> str:
    return " ".join(f"{value / SCALE:g}" for value in weights)


def number(cell: arena_api.Cell) -> str:
    return f"{cell.mean:+.2f} +- {cell.half:.2f}"


def table_rows(sets, entries):
    """The rows of a table of the best sets, best first: the place, the weights, the cell of the points and the texts of points and wins."""
    by_weights = dict(zip(sets, entries))
    for place, weights in enumerate(best(sets, entries, TABLE_ROWS), 1):
        points = points_of(by_weights[weights])
        yield place, weights, points, number(points), number(by_weights[weights].paired["wins"])


def stage_section(held: arena_api.Range, sets, entries) -> list:
    heading = f"weights: {' '.join(name[1:] for name in WEIGHT_NAMES)}"
    lines = [f"## {held.name}: {len(sets)} sets, {points_of(entries[0]).seeds} seeds from {held.first}, three {held.others} seats", "",
             f"| # | points a hand against level {BASE} | wins % against level {BASE} | {heading} |", "|---|---|---|---|"]
    for place, weights, points, points_text, wins_text in table_rows(sets, entries):
        mark = ", significant" if above(points) or below(points) else ""
        lines.append(f"| {place} | {points_text}{mark} | {wins_text} | {weights_text(weights)} |")
    return lines


def ranking(held: arena_api.Range, sets, entries) -> arena_api.Table:
    """The standing of the stage being played: the sets that have seeds so far."""
    columns = ["#", f"points a hand against level {BASE}", f"wins % against level {BASE}", "seeds", "weights"]  # in the order of `WEIGHT_NAMES`
    rows = [[place, points_text, wins_text, points.seeds, weights_text(weights)]
            for place, weights, points, points_text, wins_text in table_rows(sets, entries)]
    return arena_api.Table(f"{held.name}: the best of {len(sets)} sets so far, three {held.others} seats", columns, rows)


def rule_text(rule: dict) -> str:
    def named(ranges: list) -> str:
        return " and ".join(f"`{name}`" for name in ranges)

    conditions = [f"{words} {named(rule[key])}" for key, words in (("above", "lies wholly above 0 on"), ("notBelow", "does not lie wholly below 0 on"))
                  if rule.get(key)]
    return (f"**The rule.** The winner of the ranking is better than level {BASE} when the 95 % interval of its paired difference of "
            f"`{rule['metric']}` to level {BASE} {' and '.join(conditions)}. Otherwise level {BASE} stays.")


def report_text(task: dict, scale: float, sections: list) -> str:
    lines = [f"# {' '.join(task['title'].split())}", ""]
    if task.get("description"):
        lines += [task["description"], ""]
    if scale < 1:
        lines += [f"**A rehearsal at the scale {scale:g}:** fewer seeds than the task declares, and others; its results decide nothing.", ""]
    lines += [rule_text(task["verdict"]), "", f"Random seed {task['randomSeed']}. Level {BASE} itself: {weights_text(CENTRE)}"]
    for section in sections:
        lines += ["", *section]
    return "\n".join(lines) + "\n"


# ----- the run -----


def check_twin(context, name: str, metric: str) -> None:
    """The level against its own weights times `SCALE`, on the first seeds of the range `name`: the same hands, or every set would be
    drawn around another player. A metric of the verdict the arena does not give fails here too, before any judged seed is played."""
    held = context.range(name)
    twin = context.play((BASE_PLAYER, spec_of(CENTRE)), held.first, min(TWIN_SEEDS, held.seeds), held.others, held.fields)
    paired = twin[1].paired
    if metric not in paired:
        raise arena_api.ArenaError(f"verdict.metric: the program gives no '{metric}', only {', '.join(paired) or 'nothing'}")
    differing = [found for found, cell in paired.items() if cell.mean != 0 or cell.half != 0]
    if differing:
        raise arena_api.ArenaError(f"the weights of level {BASE} times {SCALE} do not play as level {BASE} (a difference of "
                                   f"{', '.join(differing)}): LEVEL_WEIGHTS of sieve.py is not what this arena's level plays by")


def play_range(context, name: str, sets) -> tuple:
    """The seeds the run plays for the range `name`, and each set's pooled entry over them, in the order of `sets`."""
    held = context.range(name)
    entries = []
    for at in range(0, len(sets), SETS_A_CALL):
        group = sets[at:at + SETS_A_CALL]
        players = (BASE_PLAYER, *map(spec_of, group))
        answers, pooled = [], []
        for first, seeds in portions(held.first, held.seeds, len(players), context.portion_cells):
            answers.append(context.play(players, first, seeds, held.others, held.fields))
            pooled = list(arena_api.pool(answers))[1:]
            context.tables([ranking(held, sets[:at + len(group)], entries + pooled)])
        entries += pooled
    return held, entries


# ----- the kind -----

# The forms of a stage's `sets`, by their keys.
SET_FORMS = (frozenset({"sample"}), frozenset({"from"}), frozenset({"childrenOf", "count"}))
CONDITIONS = ("above", "notBelow")

_NAME = {"type": "string", "minLength": 1}
_NAMES = {"type": "array", "items": _NAME, "uniqueItems": True}
_COUNT = {"type": "integer", "minimum": 1}


def _object(properties: dict, required: list) -> dict:
    return {"type": "object", "additionalProperties": False, "properties": properties, "required": required}


def _range_properties(others: str) -> dict:
    return {"name": _NAME, "first": {"type": "integer", "minimum": 0}, "seeds": {"type": "integer", "minimum": 2},
            "others": {**_NAME, "description": others}}


def _referenced(source: dict) -> list:
    return [*source.get("from", []), *([source["childrenOf"]] if "childrenOf" in source else [])]


def set_counts(stages: list) -> dict:
    """By stage name: the sets that enter it at most, and those it keeps at least and at most. A stage that keeps none ends its run."""
    counts = {}
    for stage in stages:
        source = stage["sets"]
        if "from" in source:  # a set two of the named stages kept enters once
            fewest = max(counts[name][1] for name in source["from"])
            most = sum(counts[name][2] for name in source["from"])
        else:
            fewest = most = source["sample"] if "sample" in source else source["count"]
        keep = stage.get("keep")
        counts[stage["name"]] = (most, 1 if keep is None else min(keep, fewest), most if keep is None else min(keep, most))
    return counts


def _form_problems(stages: list) -> list:
    problems, earlier = [], set()
    for index, stage in enumerate(stages):
        where, source = f"stage '{stage['name']}'", stage["sets"]
        if frozenset(source) not in SET_FORMS:
            problems.append(f"{where}: sets must be exactly one of {{sample}}, {{from}} and {{childrenOf, count}}")
        elif not index and "sample" not in source:
            problems.append(f"{where}: the first stage must sample its sets")
        problems += [f"{where}: sets: there is no earlier stage '{name}'" for name in _referenced(source) if name not in earlier]
        if ("keep" in stage) == ("notBelow" in stage):
            problems.append(f"{where}: needs exactly one of 'keep' and 'notBelow'")
        earlier.add(stage["name"])
    return problems


class Sieve(arena_api.Kind):
    def fields(self) -> dict:
        source = _object({"sample": {**_COUNT, "description": "new sets around the base"},
                          "from": {**_NAMES, "minItems": 1, "description": "the sets those earlier stages kept"},
                          "childrenOf": {**_NAME, "description": "new sets crossed from those this earlier stage kept"},
                          "count": {**_COUNT, "description": "how many children"}}, [])
        stage = _object({**_range_properties(f"the player on the three other seats, {DEFAULT_OTHERS} when absent"), "sets": source,
                         "keep": {**_COUNT, "description": "the best this many go on"},
                         "notBelow": {"type": "boolean", "const": True, "description": f"those not significantly below level {BASE} go on"}},
                        ["name", "sets", "first", "seeds"])
        judged = _object(_range_properties("the player on the three other seats"), ["name", "first", "seeds", "others"])
        verdict = _object({"metric": _NAME,
                           "above": {**_NAMES, "description": f"judged ranges where the winner's difference to level {BASE} must be above 0"},
                           "notBelow": {**_NAMES, "description": "judged ranges where that difference must not be below 0"}}, ["metric"])
        return {"properties": {"base": {"type": "string", "enum": [BASE], "description": "the level the sets are drawn around and compared with, played without the network"},
                               "randomSeed": {"type": "integer", "minimum": 0, "description": "of the rng that draws the sets"},
                               "stages": {"type": "array", "items": stage, "minItems": 1, "description": "the ranking, in order"},
                               "judged": {"type": "array", "items": judged, "minItems": 1, "description": "the seeds the winner alone is judged on"},
                               "verdict": verdict},
                "required": ["base", "randomSeed", "stages", "judged", "verdict"]}

    def check(self, task: dict) -> list:
        stages = task["stages"]
        problems = _form_problems(stages)
        if not problems:  # the counts need every stage to say where its sets come from
            counts = set_counts(stages)
            problems = [f"stage '{stage['name']}': childrenOf needs a stage that keeps at least 2 sets, '{parent}' may keep fewer"
                        for stage in stages if (parent := stage["sets"].get("childrenOf")) is not None and counts[parent][1] < 2]
        if stages[-1].get("keep") != 1:
            problems.append(f"stage '{stages[-1]['name']}': the last stage must keep exactly 1, the winner")
        for index, stage in enumerate(stages):
            problems += [f"the stages '{other['name']}' and '{stage['name']}' share seeds: each stage ranks on seeds of its own" for other in stages[:index]
                         if other["first"] < stage["first"] + stage["seeds"] and stage["first"] < other["first"] + other["seeds"]]
        verdict, judged = task["verdict"], {held["name"] for held in task["judged"]}
        if not any(verdict.get(condition) for condition in CONDITIONS):
            problems.append("verdict: names no range in 'above' or 'notBelow', so it would always pass")
        problems += [f"verdict.{condition}: there is no judged range '{name}'" for condition in CONDITIONS for name in verdict.get(condition, [])
                     if name not in judged]
        return problems

    def ranges(self, task: dict) -> list:
        ranked = [arena_api.Range(held["name"], held["first"], held["seeds"], False, held.get("others", DEFAULT_OTHERS)) for held in task["stages"]]
        return ranked + [arena_api.Range(held["name"], held["first"], held["seeds"], True, held["others"]) for held in task["judged"]]

    def work(self, task: dict, ranges: list) -> int:
        seeds = {held.name: held.seeds for held in ranges}
        stages = task["stages"]
        counts = set_counts(stages)
        pairs = 2 * min(TWIN_SEEDS, seeds[stages[0]["name"]])
        for stage in stages:
            entering = counts[stage["name"]][0]
            pairs += (entering + math.ceil(entering / SETS_A_CALL)) * seeds[stage["name"]]  # the base plays beside every group
        return pairs + sum(2 * seeds[held["name"]] for held in task["judged"])

    def run(self, context) -> None:
        task = context.task
        stages, judged, rule = task["stages"], task["judged"], task["verdict"]
        sections = []

        def add(section: list) -> None:
            sections.append(section)
            context.report(report_text(task, context.scale, sections))

        def play(index: int, name: str, sets) -> tuple:
            context.stage(name, index, len(stages) + len(judged))
            held, entries = play_range(context, name, sets)
            add(stage_section(held, sets, entries))
            return held, entries

        check_twin(context, stages[0]["name"], rule["metric"])
        rng = random.Random(task["randomSeed"])
        kept = {}
        for index, stage in enumerate(stages, 1):
            sets = drawn_sets(stage["sets"], kept, rng)
            held, entries = play(index, stage["name"], sets)
            if "keep" in stage:
                survivors = best(sets, entries, stage["keep"])
            else:
                survivors = [weights for weights, entry in zip(sets, entries) if not below(points_of(entry))]
            if not survivors:
                add(["## Verdict", "", f"**Level {BASE} stays**: every finalist is significantly below level {BASE} against three {held.others} seats."])
                return
            kept[stage["name"]] = survivors

        winner = kept[stages[-1]["name"]][0]
        spec = spec_of(winner)
        measured = {}
        for index, declared in enumerate(judged, len(stages) + 1):
            _, entries = play(index, declared["name"], [winner])
            measured[declared["name"]] = entries[0]
        verdict = arena_api.judge({name: {spec: entry} for name, entry in measured.items()}, rule, player=spec)
        outcome = (f"**The winner is better than level {BASE}.**" if verdict.passed
                   else f"**Level {BASE} stays**: the winner of the ranking did not pass the rule.")
        add(["## Verdict", "", outcome, "",
             *(f"- {name}: {number(points_of(entry))} points a hand, {number(entry.paired['wins'])} wins %" for name, entry in measured.items()),
             "", f"The winner as an arena player: `{spec}`"])
