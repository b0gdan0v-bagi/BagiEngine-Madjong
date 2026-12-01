#!/usr/bin/env python3
"""Tunes the weights of the weighted computer player (`docs/bot-weights.md`) by self-play in the bot arena, with the cross-entropy method.

    python3 tools/mahjong_tune.py train --seed 1 --candidates 16 --seeds 250 [--generations 20] [--monitor-seeds 250] [--max-seconds 480]
        [--arena build/macos-release/bin/BagiMahjongArena] [--log ~/.claude/plans/mahjong-tune/train.jsonl] [--resume] [--jobs 0]
        [--rules NAME|FILE]

One generation is one arena call (`--json`): the current mean is the first focus player and the baseline of the paired rows, the N sampled
candidates follow it, and all three other seats are the mean; a candidate's score is its paired points a hand. The elite (the best quarter)
move the mean and the spread of `log1p(weight)` (`update_state`), unless every one of them is a twin of the mean (it played the very same hands:
paired points exactly 0 with half-width 0): that generation is a tie, the mean stays and the spread widens (`widen_state`). The mean is
then looked at once, against three Normal seats, on the exploration range: the curve of the run, never used to choose. Training seeds are
`>= 200000`; the judged ranges of `docs/bot-weights.md` ("The split") are never played, and a command that would is refused, not clamped
(`check_ranges`).

The log is a JSONL file, one line per record, written and flushed after each generation (a header first). It lies outside git
(`check_log_path`), is never overwritten, and `--resume` appends to it: the state is read from its last line, and a resumed run writes the
same bytes (but `wallSeconds`) as an uninterrupted one. `--generations` is the number of generations the log should hold; `--max-seconds`
stops before a generation that would end after that many seconds since the command started (exit 0, the log is resumable).

    python3 tools/mahjong_tune.py judge [--from-log PATH | --weights name=value,...] [--generations 10] [--arena PATH] [--ledger PATH] [--jobs 0]
        [--rules NAME|FILE]

`judge` plays the judged ranges of `docs/bot-weights.md` for one set of weights, six arena calls (the judgements A against Normal, B seats
turned and C against random, each on both ranges), and prints the verdict of the rule. A call is stored in a ledger outside git the moment it
returns and is never played again for the same weights and rules: the verdict is a function of the ledger, so a second command prints the same bytes.

`train --base B --start name=value,...` puts every player on the base B (a level, or a spec that holds knobs: `B:weighted=1,...` or
`B,weighted=1,...`) and starts the mean at the given weights; the monitoring call pairs the mean with the start player on B, so its first row
is exactly 0 as at Normal. The defaults (`normal`, Normal's weights) write the bytes a run wrote before; a log of another base names it in
its header, and `judge` refuses it.

`--rules` (default `classic`) plays every arena call of either command under that rule preset. Rules other than the classic are told apart
by the name and hash the arena reports for them (one probe call at the start, `probe_rules`): they go into the log's header and the
ledger's keys, a log of other rules is neither resumed nor judged from, and a call that reports other rules stops the command. A classic
run writes neither.

Exit code: 0 done (also when stopped by `--max-seconds`; for `judge`, the verdict printed), 1 the arena failed or a file cannot be read, 2 a
refused or wrong command line. Standard library only.
"""

import argparse
import json
import math
import os
import random
import subprocess
import sys
import time
from dataclasses import dataclass
from pathlib import Path
from typing import Callable, Optional, Sequence

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_ARENA = ROOT / "build" / "macos-release" / "bin" / "BagiMahjongArena"
DEFAULT_LOG = Path.home() / ".claude" / "plans" / "mahjong-tune" / "train.jsonl"

EXIT_DONE = 0
EXIT_FAILED = 1
EXIT_REFUSED = 2

# ----- the weights -----

WEIGHT_MAX = 65535  # `kWeightMax` of ComputerLevel.h


@dataclass(frozen=True)
class Weight:
    name: str  # the knob of `kProfileKnobs` (ArenaPlayer.h)
    start: int  # the Normal-equivalent default of ComputerLevel.h
    maximum: int = WEIGHT_MAX


# The one place a coordinate is added (the last two are the value weights of stage 3). The order is the order of the spec and of every list in the log.
WEIGHTS = (
    Weight("wShanten", 4400),
    Weight("wAcceptance", 16),
    Weight("wKeep", 1),
    Weight("wSafe", 0),
    Weight("wClaimRank", 1),
    Weight("wClaimValue", 4400),
    Weight("wClaimMargin", 2178),
    Weight("wClaimWall", 0),
    Weight("wValueDiscard", 0),
    Weight("wValueClaim", 0),
)

Weights = tuple  # whole numbers, in the order of WEIGHTS


def start_weights() -> Weights:
    return tuple(weight.start for weight in WEIGHTS)


DEFAULT_BASE = "normal"


def weights_spec(weights: Sequence[int], base: str = DEFAULT_BASE) -> str:
    """The arena player of `weights` on `base` (a level, or a spec that holds knobs already): `--focus` splits on a comma only when the
    part has no `=` or has a `:`, so this is one player."""
    knobs = ",".join(f"{weight.name}={value}" for weight, value in zip(WEIGHTS, weights))
    joint = "," if ":" in base else ":"
    return f"{base}{joint}weighted=1,{knobs}"


def weights_dict(weights: Sequence[int]) -> dict:
    return {weight.name: value for weight, value in zip(WEIGHTS, weights)}


def weights_from_dict(named: dict) -> Weights:
    return tuple(int(named[weight.name]) for weight in WEIGHTS)


# ----- the CEM -----

SIGMA_START = 0.5  # of a weight whose start is above 0 (a factor of about 1.6 either way)
SIGMA_START_ZERO = 2.0  # of a weight that starts at 0: log1p(6), and what samples below 0 become 0
SIGMA_FLOOR = 0.05
SMOOTHING = 0.5  # `a` of the update
ELITE_DIVISOR = 4  # the elite are the best quarter
STATE_DIGITS = 6  # the state is kept at the log's precision, so a resumed run starts from exactly what the log says
TIE_WIDENING = 1.25  # the factor of the spread in a tie generation
SEED_STRIDE = 1000003  # the stream of a generation: Random(seed * SEED_STRIDE + generation)
X_CEILING = math.log1p(WEIGHT_MAX)


@dataclass(frozen=True)
class State:
    mu: tuple  # per weight, of log1p(weight)
    sigma: tuple


def initial_state(start: Optional[Sequence[int]] = None) -> State:
    """The state of generation 0: the mean at `start` (default Normal's weights), the spread by Normal's start of each weight, so a run
    that starts elsewhere explores as far as one that starts at Normal."""
    start = start_weights() if start is None else start
    mu = tuple(round(math.log1p(value), STATE_DIGITS) for value in start)
    sigma = tuple(SIGMA_START if weight.start > 0 else SIGMA_START_ZERO for weight in WEIGHTS)
    return State(mu, sigma)


def weight_of(x: float, maximum: int = WEIGHT_MAX) -> int:
    """The whole weight an `x = log1p(weight)` stands for, clamped to `0 .. maximum`."""
    return max(0, min(maximum, round(math.expm1(min(x, X_CEILING)))))


def mean_weights(state: State) -> Weights:
    return tuple(weight_of(mu, weight.maximum) for mu, weight in zip(state.mu, WEIGHTS))


def sample_candidates(state: State, count: int, seed: int, generation: int) -> list:
    """`count` candidates for a generation: a function of the state, the seed and the generation alone."""
    rng = random.Random(seed * SEED_STRIDE + generation)
    candidates = []
    for _ in range(count):
        candidates.append(tuple(
            weight_of(mu + sigma * rng.gauss(0.0, 1.0), weight.maximum)
            for mu, sigma, weight in zip(state.mu, state.sigma, WEIGHTS)))
    return candidates


def elite_indices(scores: Sequence[float]) -> list:
    """The best quarter of the candidates (`ceil(N / 4)`), best first; equal scores by candidate index."""
    count = max(1, -(-len(scores) // ELITE_DIVISOR))
    return sorted(range(len(scores)), key=lambda index: (-scores[index], index))[:count]


def update_state(state: State, candidates: Sequence[Weights], elite: Sequence[int]) -> State:
    """`mu' = (1-a) mu + a mean(x_elite)`, `sigma' = max(floor, (1-a) sigma + a std(x_elite))`, `x = log1p(weight played)`."""
    mu, sigma = [], []
    for index, weight in enumerate(WEIGHTS):
        xs = [math.log1p(candidates[chosen][index]) for chosen in elite]
        mean = sum(xs) / len(xs)
        spread = math.sqrt(sum((x - mean) ** 2 for x in xs) / len(xs))
        mu.append(round((1 - SMOOTHING) * state.mu[index] + SMOOTHING * mean, STATE_DIGITS))
        sigma.append(round(max(SIGMA_FLOOR, (1 - SMOOTHING) * state.sigma[index] + SMOOTHING * spread), STATE_DIGITS))
    return State(tuple(mu), tuple(sigma))


def is_twin(cell: dict) -> bool:
    """A candidate whose paired points a hand are exactly 0 with no interval played the very same hands as the mean."""
    return cell["mean"] == 0 and cell["half"] == 0


def is_tie_generation(cells: Sequence[dict], elite: Sequence[int]) -> bool:
    """No candidate beat the mean or differed from it: the elite are all twins, so they carry no information."""
    return all(is_twin(cells[index]) for index in elite)


def widen_state(state: State) -> State:
    """A tie generation: `mu` stays, `sigma' = min(start sigma, 1.25 sigma)`, so a spread that collapsed on a plateau comes back to the start's."""
    sigma = tuple(round(min(SIGMA_START if weight.start > 0 else SIGMA_START_ZERO, value * TIE_WIDENING), STATE_DIGITS)
                  for weight, value in zip(WEIGHTS, state.sigma))
    return State(state.mu, sigma)


# ----- the guards -----


class TuneError(Exception):
    """A run that cannot go on (the arena failed, a file cannot be read): exit 1."""

    exit_code = EXIT_FAILED


class TuneRefused(TuneError):
    """A command that is refused, never clamped: exit 2."""

    exit_code = EXIT_REFUSED


TRAIN_FIRST_MIN = 200000  # training seeds only above this (docs/bot-weights.md, "The split")
EXPLORE_RANGE = (4000, 5000)  # the exploration range may be looked at; the monitoring call stays inside it
DEFAULT_EXPLORE_FIRST = EXPLORE_RANGE[0]
JUDGED_RANGES = ((100000, 101000), (130000, 131000))  # decision and confirmation: played once, with the final weights, by no call here
SEED_LIMIT = 2 ** 32  # the arena's seed is a uint32


def training_range(train_first: int, seeds: int, generation: int) -> tuple:
    first = train_first + generation * seeds
    return first, first + seeds


def check_ranges(train_first: int, seeds: int, generations: int, explore_first: int, explore_seeds: int) -> None:
    """Refuses (`TuneRefused`) a run whose arena calls would leave the allowed ranges; nothing is changed to fit."""
    if seeds < 1 or generations < 1 or explore_seeds < 1:
        raise TuneRefused("--seeds, --generations and --monitor-seeds are at least 1")
    if train_first < TRAIN_FIRST_MIN:
        raise TuneRefused(f"a training call may not start below {TRAIN_FIRST_MIN} (--train-first {train_first}): "
                          "the lower seeds are the exploration and the judged ranges")
    last_end = training_range(train_first, seeds, generations - 1)[1]
    if last_end > SEED_LIMIT:
        raise TuneRefused(f"the training calls end at seed {last_end}, past the uint32 seed of the arena ({SEED_LIMIT})")
    low, high = EXPLORE_RANGE
    if explore_first < low or explore_first + explore_seeds > high:
        raise TuneRefused(f"the exploration range [{explore_first}, {explore_first + explore_seeds}) is not inside [{low}, {high})")
    calls = [("training generation %d" % generation, training_range(train_first, seeds, generation)) for generation in range(generations)]
    calls.append(("the exploration range", (explore_first, explore_first + explore_seeds)))
    for label, (first, end) in calls:
        for judged_first, judged_end in JUDGED_RANGES:
            if first < judged_end and judged_first < end:
                raise TuneRefused(f"{label} [{first}, {end}) touches the judged range [{judged_first}, {judged_end})")


def _git_toplevel(folder: Path, git: str) -> Optional[Path]:
    """The work tree `folder` is in; None when it is in none. OSError when git cannot be run."""
    result = subprocess.run([git, "-C", str(folder), "rev-parse", "--show-toplevel"], capture_output=True, text=True)
    return Path(result.stdout.strip()) if result.returncode == 0 and result.stdout.strip() else None


def check_log_path(path: Path, git: str = "git") -> None:
    """Refuses (`TuneRefused`) a log inside a git work tree, even a git-ignored place: a log is never committed.

    The nearest existing parent is asked. When git cannot be run, a path under the repository root of this script is refused."""
    path = Path(path).expanduser().resolve()
    nearest = path
    while not nearest.exists() and nearest != nearest.parent:
        nearest = nearest.parent
    folder = nearest if nearest.is_dir() else nearest.parent
    try:
        toplevel = _git_toplevel(folder, git)
    except OSError:
        if path.is_relative_to(ROOT.resolve()):
            raise TuneRefused(f"{path} lies inside the repository {ROOT} (git cannot be run to ask); a tuning log is kept outside git")
        return
    if toplevel is not None:
        raise TuneRefused(f"{path} lies inside the git work tree {toplevel}; a tuning log is kept outside git (default {DEFAULT_LOG.parent})")


# ----- the arena -----

DOCUMENT_FORMAT = "bagi-arena-report"
DOCUMENT_VERSION = 1
NORMAL_SPEC = "normal"
CLASSIC_RULES = "classic"  # the arena's default, which its documents do not name
ROUND_DIGITS = 6


@dataclass(frozen=True)
class Rules:
    """A rule preset other than the classic: `value` is what `--rules` is given, `name` and `hash` are what the arena calls it."""
    value: str
    name: str
    hash: str

    @property
    def identity(self) -> dict:
        """The `rules` member of the arena's document and of a log's header."""
        return {"hash": self.hash, "name": self.name}


def identity_of(rules: Optional[Rules]) -> Optional[dict]:
    return None if rules is None else rules.identity


def rules_text(identity: Optional[dict]) -> str:
    return CLASSIC_RULES if identity is None else f"{identity['name']} (hash {identity['hash']})"


def call_arena(arena: Path, focus: Sequence[str], others: str, first: int, seeds: int, jobs: int, rules_value: Optional[str]) -> dict:
    """One arena call with `--json`; the parsed document, or `TuneError` with the arena's own message."""
    command = [str(arena), f"--focus={','.join(focus)}", f"--others={others}", f"--first={first}", f"--seeds={seeds}", f"--jobs={jobs}"]
    if rules_value is not None:
        command.append(f"--rules={rules_value}")
    command.append("--json")
    try:
        result = subprocess.run(command, capture_output=True, text=True)
    except OSError as error:
        raise TuneError(f"cannot run the arena {arena}: {error}") from error
    if result.returncode != 0:
        message = (result.stderr.strip() or result.stdout.strip() or "no message")
        raise TuneError(f"the arena failed (exit {result.returncode}): {message}")
    try:
        document = json.loads(result.stdout)
        if document["format"] != DOCUMENT_FORMAT or document["version"] != DOCUMENT_VERSION or len(document["focus"]) != len(focus):
            raise ValueError("another document than the one asked for")
        read_document_cells(document)
    except (ValueError, KeyError, TypeError) as error:
        raise TuneError(f"the arena printed a document the tuner cannot read ({error!r}): {result.stdout[:200]!r}") from error
    return document


def run_arena(arena: Path, focus: Sequence[str], others: str, first: int, seeds: int, jobs: int, rules: Optional[Rules] = None) -> dict:
    """`call_arena` under `rules` (None: the classic). A document of other rules is a `TuneError`: a preset file can change during a run."""
    document = call_arena(arena, focus, others, first, seeds, jobs, None if rules is None else rules.value)
    if document.get("rules") != identity_of(rules):
        raise TuneError(f"the arena played under the rules {rules_text(document.get('rules'))}, this command started under "
                        f"{rules_text(identity_of(rules))}: was the preset file edited?")
    return document


def probe_rules(arena: Path, value: Optional[str], jobs: int) -> Optional[Rules]:
    """What `--rules` names, asked of the arena by one hand's worth of a call on the exploration range; None for the classic, which
    is also what a preset file with the classic's name and values is."""
    if value is None or value == CLASSIC_RULES:
        return None
    found = call_arena(arena, [NORMAL_SPEC], NORMAL_SPEC, EXPLORE_RANGE[0], 1, jobs, value).get("rules")
    return None if found is None else Rules(value, found["name"], found["hash"])


def read_document_cells(document: dict) -> None:
    """Reads every cell the tuner uses later, so a missing one is a `KeyError` here (a `TuneError` of `call_arena`), not a crash mid-record."""
    document["handsPerFocus"]
    if "rules" in document:
        document["rules"]["hash"], document["rules"]["name"]
    for index, entry in enumerate(document["focus"]):
        entry["pointsPerHand"]["mean"], entry["pointsPerHand"]["half"], entry["winPercent"]["mean"], entry["winPercent"]["half"]
        if index > 0:
            for metric in ("pointsPerHand", "winPercent"):
                cell = entry["paired"][metric]
                cell["half"], cell["mean"], cell["significant"]


def interval_of(cell: dict) -> dict:
    return {"half": cell["half"], "mean": cell["mean"]}


def paired_of(cell: dict) -> dict:
    return {"half": cell["half"], "mean": cell["mean"], "significant": cell["significant"]}


def monitor_record(document: dict) -> dict:
    """The mean (the second focus player) against Normal (the first) on the exploration range."""
    entry = document["focus"][1]
    return {
        "pointsPerHand": entry["pointsPerHand"]["mean"],
        "pairedPoints": paired_of(entry["paired"]["pointsPerHand"]),
        "pairedWins": paired_of(entry["paired"]["winPercent"]),
        "winPercent": entry["winPercent"]["mean"],
    }


def hands_of(document: dict) -> int:
    return document["handsPerFocus"] * len(document["focus"])


# ----- the log -----

HEADER = "header"
GENERATION = "generation"


def log_line(record: dict) -> str:
    return json.dumps(record, sort_keys=True, separators=(",", ":")) + "\n"


def read_log(path: Path) -> tuple:
    """`(header, generation records)`; `TuneError` for a line that is not a record, or a record out of order."""
    header, generations = None, []
    for number, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
        try:
            record = json.loads(line)
            kind = record["kind"]
        except (ValueError, KeyError, TypeError) as error:
            raise TuneError(f"{path}, line {number}: not a record of the log ({error!r})") from error
        if number == 1:
            if kind != HEADER:
                raise TuneError(f"{path}, line 1: the log does not start with a header")
            header = record
        elif kind != GENERATION or record.get("generation") != number - 2:
            raise TuneError(f"{path}, line {number}: expected the record of generation {number - 2}")
        else:
            generations.append(record)
    if header is None:
        raise TuneError(f"{path} is empty")
    return header, generations


def state_of_record(record: dict) -> State:
    return State(tuple(float(record["mu"][weight.name]) for weight in WEIGHTS), tuple(float(record["sigma"][weight.name]) for weight in WEIGHTS))


def check_header(found: dict, expected: dict) -> None:
    """A resume continues the same run: every option that decides the numbers must be the log's."""
    # Asked both ways: a classic header has no `rules`, so the walk below would not see a log that has them and a command that does not.
    if found.get("rules") != expected.get("rules"):
        raise TuneRefused(f"the log was made under the rules {rules_text(found.get('rules'))}, this command says "
                          f"{rules_text(expected.get('rules'))}; --resume continues the same run")
    # The same both ways for the base: it is written only when it is not the default.
    if found.get("base", DEFAULT_BASE) != expected.get("base", DEFAULT_BASE):
        raise TuneRefused(f"the log was made with base {found.get('base', DEFAULT_BASE)!r}, this command says {expected.get('base', DEFAULT_BASE)!r}; "
                          f"--resume continues the same run")
    for key in sorted(expected):
        if found.get(key) != expected[key]:
            raise TuneRefused(f"the log was made with {key} {found.get(key)!r}, this command says {expected[key]!r}; --resume continues the same run")


# ----- train -----


@dataclass(frozen=True)
class TrainOptions:
    arena: Path
    log: Path
    seed: int
    candidates: int
    seeds: int
    generations: int
    monitor_seeds: int
    train_first: int
    explore_first: int
    jobs: int
    max_seconds: Optional[float]
    resume: bool
    rules: Optional[Rules] = None
    base: str = DEFAULT_BASE
    start: Optional[Weights] = None  # None: Normal's weights

    def start_point(self) -> Weights:
        return start_weights() if self.start is None else self.start

    def reference(self) -> str:
        """The player the monitoring call pairs the mean with: Normal by default, else the start weights on the base."""
        if self.base == DEFAULT_BASE and self.start is None:
            return NORMAL_SPEC
        return weights_spec(self.start_point(), self.base)


def header_of(options: TrainOptions) -> dict:
    header = {
        "candidates": options.candidates,
        "exploreFirst": options.explore_first,
        "kind": HEADER,
        "monitorSeeds": options.monitor_seeds,
        "seed": options.seed,
        "seeds": options.seeds,
        "startWeights": weights_dict(options.start_point()),
        "trainFirst": options.train_first,
        "weightNames": [weight.name for weight in WEIGHTS],
    }
    if options.rules is not None:
        header["rules"] = options.rules.identity
    if options.base != DEFAULT_BASE:
        header["base"] = options.base
    return header


def monitor_call(options: TrainOptions, weights: Weights) -> dict:
    return run_arena(options.arena, [options.reference(), weights_spec(weights, options.base)], NORMAL_SPEC, options.explore_first, options.monitor_seeds,
                     options.jobs, options.rules)


def start_header(options: TrainOptions) -> dict:
    """The header with the monitoring row of the start weights, which must be the reference player itself (Normal by default): exactly 0 on
    points and on wins."""
    document = monitor_call(options, options.start_point())
    row = monitor_record(document)
    if row["pairedPoints"]["mean"] != 0 or row["pairedWins"]["mean"] != 0:
        reference = "Normal's" if options.reference() == NORMAL_SPEC else f"those of the reference {options.reference()}"
        raise TuneError(f"the start weights are not {reference}: against it they score {row['pairedPoints']['mean']} points a hand and "
                        f"{row['pairedWins']['mean']} wins %, not exactly 0 (ComputerLevel.h and WEIGHTS differ?)")
    header = header_of(options)
    header["startMonitor"] = row
    return header


def play_generation(options: TrainOptions, state: State, generation: int, clock: Callable[[], float]) -> tuple:
    """One generation: the record to write and the new state."""
    began = clock()
    mean = mean_weights(state)
    candidates = sample_candidates(state, options.candidates, options.seed, generation)
    first, _ = training_range(options.train_first, options.seeds, generation)
    players = [weights_spec(mean, options.base)] + [weights_spec(weights, options.base) for weights in candidates]
    document = run_arena(options.arena, players, weights_spec(mean, options.base), first, options.seeds, options.jobs, options.rules)
    focus = document["focus"]
    cells = [entry["paired"]["pointsPerHand"] for entry in focus[1:]]
    elite = elite_indices([cell["mean"] for cell in cells])
    tie = is_tie_generation(cells, elite)
    new_state = widen_state(state) if tie else update_state(state, candidates, elite)
    monitor = monitor_call(options, mean_weights(new_state))
    record = {
        "baseline": {"pointsPerHand": focus[0]["pointsPerHand"]["mean"], "winPercent": focus[0]["winPercent"]["mean"]},
        "candidates": [
            {"pairedPoints": interval_of(entry["paired"]["pointsPerHand"]), "pairedWins": interval_of(entry["paired"]["winPercent"]),
             "weights": weights_dict(weights)}
            for entry, weights in zip(focus[1:], candidates)],
        "elite": [] if tie else elite,
        "first": first,
        "generation": generation,
        "hands": hands_of(document) + hands_of(monitor),
        "kind": GENERATION,
        "mean": weights_dict(mean),
        "monitor": monitor_record(monitor),
        "mu": {weight.name: value for weight, value in zip(WEIGHTS, new_state.mu)},
        "newMean": weights_dict(mean_weights(new_state)),
        "seeds": options.seeds,
        "sigma": {weight.name: value for weight, value in zip(WEIGHTS, new_state.sigma)},
        "tie": tie,
        "wallSeconds": round(clock() - began, 3),
    }
    return record, new_state


def append_line(path: Path, record: dict) -> None:
    with open(path, "a", encoding="utf-8") as stream:
        stream.write(log_line(record))
        stream.flush()
        os.fsync(stream.fileno())


def signed(cell: dict) -> str:
    return f"{cell['mean']:+.2f} +- {cell['half']:.2f}"


def train(options: TrainOptions, clock: Callable[[], float] = time.monotonic, out=None) -> int:
    out = out or sys.stdout
    began = clock()
    # One path for the guard and every file operation: a literal `~` (a shell that did not expand it) must not pass as a relative name.
    log = options.log.expanduser().resolve()
    check_ranges(options.train_first, options.seeds, options.generations, options.explore_first, options.monitor_seeds)
    check_log_path(log)
    expected = header_of(options)
    reference = "Normal" if options.reference() == NORMAL_SPEC else "the start"
    if log.exists() and not options.resume:
        raise TuneRefused(f"{log} exists; --resume continues it, and a log is never overwritten")
    if options.resume and not log.exists():
        raise TuneRefused(f"--resume, but {log} does not exist")
    if options.resume:
        header, generations = read_log(log)
        check_header(header, expected)
        state = state_of_record(generations[-1]) if generations else initial_state(options.start_point())
        previous_seconds = generations[-1]["wallSeconds"] if generations else 0.0
        print(f"resuming {log}: {len(generations)} generations done, target {options.generations}", file=out)
    else:
        header = start_header(options)
        log.parent.mkdir(parents=True, exist_ok=True)
        append_line(log, header)
        state, generations, previous_seconds = initial_state(options.start_point()), [], 0.0
        print(f"start weights against {reference} on [{options.explore_first}, {options.explore_first + options.monitor_seeds}): exactly 0, "
              "as it must be", file=out)
    if options.rules is not None:
        print(f"rules: {rules_text(options.rules.identity)}", file=out)
    done = len(generations)
    for generation in range(done, options.generations):
        if options.max_seconds is not None and clock() - began + previous_seconds >= options.max_seconds:
            print(f"stopped before generation {generation} (--max-seconds {options.max_seconds:g}, the last generation took {previous_seconds:.1f} s): "
                  f"{generation} of {options.generations} generations in the log, --resume goes on", file=out)
            return EXIT_DONE
        record, state = play_generation(options, state, generation, clock)
        append_line(log, record)
        previous_seconds = record["wallSeconds"]
        monitor = record["monitor"]
        notes = (" (significant)" if monitor["pairedPoints"]["significant"] else "") + (", tie generation" if record["tie"] else "")
        print(f"generation {generation}: the mean against {reference} {signed(monitor['pairedPoints'])} points a hand, {signed(monitor['pairedWins'])} wins %"
              f"{notes}, {record['wallSeconds']:.1f} s", file=out)
    print(f"{options.generations} generations in {log}", file=out)
    return EXIT_DONE


# ----- judge: the weights, the pooled numbers, the three judgements, the ledger -----

JUDGED_FIRSTS = tuple(first for first, _ in JUDGED_RANGES)
JUDGED_SEEDS = JUDGED_RANGES[0][1] - JUDGED_RANGES[0][0]  # both ranges are this long (a test holds it)
TRAINING_GENERATIONS = 10  # `G` of the training that `judge` reads (docs/bot-weights.md, "The training (stage 3)"): the header of a log does not hold it
JUDGEMENT_A, JUDGEMENT_B, JUDGEMENT_C = "A", "B", "C"
JUDGEMENTS = (JUDGEMENT_A, JUDGEMENT_B, JUDGEMENT_C)
WINS_SEAT_PERCENT = 25.0  # the share of wins of one seat of four


def weights_of_finished_log(path: Path, generations: int = TRAINING_GENERATIONS, rules: Optional[Rules] = None) -> Weights:
    """The `newMean` of the last generation of a finished `train` log: the end of the run, never the best generation by a monitored number.

    Refused (`TuneRefused`) when the log is not a `train` log, was trained under other rules than `rules` (`--weights` judges a bot under
    any rules) or holds other than `generations` generations (an unfinished or a longer one)."""
    try:
        header, records = read_log(path)
    except OSError as error:
        raise TuneError(f"cannot read the log {path}: {error}") from error
    if header.get("weightNames") != [weight.name for weight in WEIGHTS] or "trainFirst" not in header:
        raise TuneRefused(f"{path} is not the header of a train log of these weights")
    if header.get("base", DEFAULT_BASE) != DEFAULT_BASE:
        raise TuneRefused(f"{path} was trained on the base {header['base']!r}: judge pairs weights on Normal, so it judges only a log trained on it")
    if header.get("rules") != identity_of(rules):
        raise TuneRefused(f"{path} was trained under the rules {rules_text(header.get('rules'))}, this command judges under "
                          f"{rules_text(identity_of(rules))} (--weights judges weights under any rules)")
    if len(records) != generations:
        raise TuneRefused(f"{path} holds {len(records)} generations, a finished training holds {generations} (--generations): "
                          "the weights are the last generation's of a finished run")
    try:
        return weights_from_dict(records[-1]["newMean"])
    except (KeyError, TypeError, ValueError) as error:
        raise TuneError(f"{path}: the last generation has no readable newMean ({error!r})") from error


def weights_from_option(text: str, option: str = "--weights") -> Weights:
    """`name=value,...`: every name of `WEIGHTS` once, each a whole number in `0 .. maximum`; anything else is refused, never filled in."""
    named = {}
    for part in text.split(","):
        name, separator, value = part.partition("=")
        if not separator or name not in {weight.name for weight in WEIGHTS}:
            raise TuneRefused(f"{option}: {part!r} is not name=value of a weight ({', '.join(weight.name for weight in WEIGHTS)})")
        if name in named:
            raise TuneRefused(f"{option}: {name} is given twice")
        try:
            named[name] = int(value)
        except ValueError:
            raise TuneRefused(f"{option}: {part!r} is not a whole number") from None
    missing = [weight.name for weight in WEIGHTS if weight.name not in named]
    if missing:
        raise TuneRefused(f"{option} lacks {', '.join(missing)}")
    for weight in WEIGHTS:
        if not 0 <= named[weight.name] <= weight.maximum:
            raise TuneRefused(f"{option}: {weight.name}={named[weight.name]} is outside 0 .. {weight.maximum}")
    return weights_from_dict(named)


def stored_call(judgement: str, document: dict, seconds: float) -> dict:
    """What `judge` keeps of one arena call: the numbers it reads, not the text. A and C: the paired rows of the tuned seat (the second focus
    player); B: Normal's own rows (the only focus player), which are what the seats-turned judgement reads."""
    if judgement == JUDGEMENT_B:
        entry = document["focus"][0]
        points, wins = interval_of(entry["pointsPerHand"]), interval_of(entry["winPercent"])
    else:
        paired = document["focus"][1]["paired"]
        points, wins = paired_of(paired["pointsPerHand"]), paired_of(paired["winPercent"])
    return {"hands": hands_of(document), "points": points, "wallSeconds": round(seconds, 3), "wins": wins}


def pool(first: dict, second: dict) -> dict:
    """The pooled row of two ranges: the mean of the means, the half-width `sqrt(h1^2 + h2^2) / 2`."""
    return {"half": math.sqrt(first["half"] ** 2 + second["half"] ** 2) / 2, "mean": (first["mean"] + second["mean"]) / 2}


@dataclass(frozen=True)
class Judgement:
    name: str
    passed: bool
    failures: tuple  # why it failed, one text each
    pooled: dict  # "points" and "wins": the pooled rows the decision was made of


def pooled_rows(calls: Sequence[dict]) -> dict:
    return {metric: pool(calls[0][metric], calls[1][metric]) for metric in ("points", "wins")}


def judge_a(calls: Sequence[dict]) -> Judgement:
    """Against Normal: on each range the paired points and wins are significant and above 0, and so are the pooled means."""
    failures = []
    for (first, _), call in zip(JUDGED_RANGES, calls):
        for metric in ("points", "wins"):
            cell = call[metric]
            if not cell["significant"]:
                failures.append(f"{metric} on {first} are not significant ({signed(cell)})")
            if not cell["mean"] > 0:
                failures.append(f"{metric} on {first} are not above 0 ({signed(cell)})")
    pooled = pooled_rows(calls)
    for metric, row in pooled.items():
        if not row["mean"] > 0:
            failures.append(f"the pooled {metric} are not above 0 ({signed(row)})")
    return Judgement(JUDGEMENT_A, not failures, tuple(failures), pooled)


def judge_b(calls: Sequence[dict]) -> Judgement:
    """Seats turned: Normal at three tuned seats is not significantly above 0 points a hand and not above 25 % of the wins, pooled."""
    pooled = pooled_rows(calls)
    failures = []
    for metric, limit in (("points", 0.0), ("wins", WINS_SEAT_PERCENT)):
        row = pooled[metric]
        if row["mean"] - row["half"] > limit:
            failures.append(f"Normal's pooled {metric} are significantly above {limit:g} ({signed(row)})")
    return Judgement(JUDGEMENT_B, not failures, tuple(failures), pooled)


def judge_c(calls: Sequence[dict]) -> Judgement:
    """Against random seats: the pooled paired points and wins are not significantly below 0."""
    pooled = pooled_rows(calls)
    failures = [f"the pooled {metric} are significantly below 0 ({signed(row)})" for metric, row in pooled.items() if row["mean"] + row["half"] < 0]
    return Judgement(JUDGEMENT_C, not failures, tuple(failures), pooled)


def verdict(judgements: Sequence[Judgement]) -> tuple:
    """`(stronger, text)`: stronger than Normal only when A, B and C all pass; else the failed ones are named."""
    failed = [judgement.name for judgement in judgements if not judgement.passed]
    if not failed:
        return True, "stronger than Normal"
    return False, f"not stronger than Normal ({', '.join(failed)} failed)"


LEDGER_FORMAT = "bagi-mahjong-judged-ledger"
LEDGER_VERSION = 1
DEFAULT_LEDGER = DEFAULT_LOG.parent / "judged.json"


def ledger_key(spec: str, judgement: str, first: int, seeds: int, rules: Optional[Rules] = None) -> str:
    key = f"{spec}|{judgement}|{first}|{seeds}"
    return key if rules is None else f"{key}|{rules.name}|{rules.hash}"


def empty_ledger() -> dict:
    return {"entries": {}, "format": LEDGER_FORMAT, "version": LEDGER_VERSION}


def read_ledger(path: Path) -> dict:
    """The ledger at `path`, empty when there is none. Only the file itself is read: a half-written temp file next to it is never the ledger."""
    try:
        text = path.read_text(encoding="utf-8")
    except FileNotFoundError:
        return empty_ledger()
    except OSError as error:
        raise TuneError(f"cannot read the ledger {path}: {error}") from error
    try:
        ledger = json.loads(text)
        found = (ledger["format"], ledger["version"])
        entries = ledger["entries"]
    except (ValueError, KeyError, TypeError) as error:
        raise TuneError(f"the ledger {path} is not readable ({error!r})") from error
    if found != (LEDGER_FORMAT, LEDGER_VERSION):
        raise TuneRefused(f"the ledger {path} is of format {found[0]!r} version {found[1]!r}, this tool reads {LEDGER_FORMAT!r} version {LEDGER_VERSION}")
    if not isinstance(entries, dict):
        raise TuneError(f"the ledger {path} has no table of entries")
    return ledger


def with_entry(ledger: dict, key: str, entry: dict) -> dict:
    """The ledger with one more entry; a call that is in it is never replaced (a call is played once)."""
    if key in ledger["entries"]:
        raise TuneError(f"the ledger already holds {key}: a judged call is never played or stored twice")
    return {**ledger, "entries": {**ledger["entries"], key: entry}}


def write_ledger(path: Path, ledger: dict) -> None:
    """Whole file to a temp file beside it, then a rename: a kill leaves the old ledger or the new one, never half of one."""
    check_log_path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    temp = path.with_name(path.name + ".tmp")
    with open(temp, "w", encoding="utf-8") as stream:
        stream.write(json.dumps(ledger, sort_keys=True, indent=1) + "\n")
        stream.flush()
        os.fsync(stream.fileno())
    os.replace(temp, path)


# ----- judge -----

DEFAULT_JUDGE_LOG = DEFAULT_LOG.with_name("train3.jsonl")  # the training of stage 3 (docs/bot-weights.md)
RANDOM_SPEC = "random"
JUDGEMENT_TITLES = {JUDGEMENT_A: "against Normal", JUDGEMENT_B: "seats turned", JUDGEMENT_C: "against random"}
JUDGE_FUNCTIONS = {JUDGEMENT_A: judge_a, JUDGEMENT_B: judge_b, JUDGEMENT_C: judge_c}


@dataclass(frozen=True)
class JudgeOptions:
    weights: Weights
    arena: Path
    ledger: Path
    jobs: int
    rules: Optional[Rules] = None


def judged_call(judgement: str, spec: str) -> tuple:
    """`(focus players, the others)` of a judgement: A and C pair the tuned seat with Normal's on the same walls, B turns the seats."""
    if judgement == JUDGEMENT_A:
        return [NORMAL_SPEC, spec], NORMAL_SPEC
    if judgement == JUDGEMENT_B:
        return [NORMAL_SPEC], spec
    return [NORMAL_SPEC, spec], RANDOM_SPEC


def judged_calls() -> list:
    """The six calls in the order they are played: A, B, C, each on the decision and then the confirmation range."""
    return [(judgement, first) for judgement in JUDGEMENTS for first in JUDGED_FIRSTS]


def call_line(judgement: str, first: int, entry: dict) -> str:
    points, wins = entry["points"], entry["wins"]
    if judgement == JUDGEMENT_B:
        rows = f"Normal's points a hand {signed(points)}, wins % {wins['mean']:.2f} +- {wins['half']:.2f}"
    else:
        rows = (f"paired points a hand {signed(points)}{' (significant)' if points['significant'] else ''}, "
                f"wins % {signed(wins)}{' (significant)' if wins['significant'] else ''}")
    return f"{judgement} {JUDGEMENT_TITLES[judgement]}, first {first}: {rows}, {entry['hands']} hands, {entry['wallSeconds']:.1f} s"


def judgement_text(result: Judgement) -> str:
    pooled = f"pooled points {signed(result.pooled['points'])}, wins % {signed(result.pooled['wins'])}"
    outcome = "passes" if result.passed else "fails: " + "; ".join(result.failures)
    return f"{result.name} {JUDGEMENT_TITLES[result.name]}: {pooled}: {outcome}"


def judge(options: JudgeOptions, play: Optional[Callable[..., dict]] = None, clock: Callable[[], float] = time.monotonic, out=None) -> int:
    """Plays the calls the ledger lacks and prints the verdict. What is printed is made of the ledger alone."""
    out = out or sys.stdout
    play = play or run_arena
    ledger_path = options.ledger.expanduser().resolve()
    check_log_path(ledger_path)
    ledger = read_ledger(ledger_path)
    spec = weights_spec(options.weights)
    print(f"weights: {spec}", file=out)
    if options.rules is not None:
        print(f"rules: {rules_text(options.rules.identity)}", file=out)
    out.flush()
    for judgement, first in judged_calls():
        key = ledger_key(spec, judgement, first, JUDGED_SEEDS, options.rules)
        if key in ledger["entries"]:
            continue
        focus, others = judged_call(judgement, spec)
        print(f"playing {judgement} on {first} ...", file=sys.stderr, flush=True)
        began = clock()
        document = play(options.arena, focus, others, first, JUDGED_SEEDS, options.jobs, options.rules)
        ledger = with_entry(ledger, key, stored_call(judgement, document, clock() - began))
        write_ledger(ledger_path, ledger)
    results = []
    for judgement in JUDGEMENTS:
        calls = [ledger["entries"][ledger_key(spec, judgement, first, JUDGED_SEEDS, options.rules)] for first in JUDGED_FIRSTS]
        for first, entry in zip(JUDGED_FIRSTS, calls):
            print(call_line(judgement, first, entry), file=out)
        results.append(JUDGE_FUNCTIONS[judgement](calls))
    for result in results:
        print(judgement_text(result), file=out)
    print(f"verdict: {verdict(results)[1]}", file=out)
    return EXIT_DONE


# ----- the command line -----

DEFAULT_GENERATIONS = 20
DEFAULT_MONITOR_SEEDS = 250


RULES_HELP = "the rule preset every arena call is played under: a shipped name or a .xml preset file (default classic)"


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Tunes the weights of the weighted computer player by self-play in the bot arena (docs/bot-weights.md).")
    commands = parser.add_subparsers(dest="command", required=True)
    train_parser = commands.add_parser("train", help="CEM generations over the weights of WEIGHTS")
    train_parser.add_argument("--arena", type=Path, default=DEFAULT_ARENA, help=f"BagiMahjongArena (default {DEFAULT_ARENA.relative_to(ROOT)})")
    train_parser.add_argument("--log", type=Path, default=DEFAULT_LOG, help=f"the JSONL log, outside git (default {DEFAULT_LOG})")
    train_parser.add_argument("--seed", type=int, required=True, help="the seed of the run (the candidates are a function of it)")
    train_parser.add_argument("--candidates", type=int, required=True, help="candidates a generation")
    train_parser.add_argument("--seeds", type=int, required=True, help="the arena's seeds in a generation (four hands for each player a seed)")
    train_parser.add_argument("--generations", type=int, default=DEFAULT_GENERATIONS, help=f"generations the log should hold (default {DEFAULT_GENERATIONS})")
    train_parser.add_argument("--monitor-seeds", type=int, default=DEFAULT_MONITOR_SEEDS,
                              help=f"seeds of the monitoring call (default {DEFAULT_MONITOR_SEEDS})")
    train_parser.add_argument("--max-seconds", type=float, default=None, help="stop before a generation that would end after this many seconds")
    train_parser.add_argument("--resume", action="store_true", help="continue an existing log of the same run")
    train_parser.add_argument("--rules", default=None, help=RULES_HELP)
    train_parser.add_argument("--jobs", type=int, default=0, help="the arena's --jobs (default 0: one per core)")
    train_parser.add_argument("--train-first", type=int, default=TRAIN_FIRST_MIN, help=f"the first training seed (default and least {TRAIN_FIRST_MIN})")
    train_parser.add_argument("--base", default=DEFAULT_BASE,
                              help=f"the player the weights are put on: a level or a spec with knobs (default {DEFAULT_BASE})")
    train_parser.add_argument("--start", default=None, help="the start mean, all ten weights name=value,... (default Normal's)")
    train_parser.add_argument("--explore-first", type=int, default=DEFAULT_EXPLORE_FIRST,
                              help=f"the first seed of the monitoring call (default {DEFAULT_EXPLORE_FIRST}, inside [{EXPLORE_RANGE[0]}, {EXPLORE_RANGE[1]}))")
    judge_parser = commands.add_parser("judge", help="the three judgements of the verdict rule on the judged ranges, once per weights")
    source = judge_parser.add_mutually_exclusive_group()
    source.add_argument("--from-log", type=Path, default=None, help=f"a finished train log: its last generation's newMean (default {DEFAULT_JUDGE_LOG})")
    source.add_argument("--weights", default=None, help="all ten weights, name=value,... (instead of a log)")
    judge_parser.add_argument("--generations", type=int, default=TRAINING_GENERATIONS,
                              help=f"the generations a finished log holds (default {TRAINING_GENERATIONS}); another count is refused")
    judge_parser.add_argument("--arena", type=Path, default=DEFAULT_ARENA, help=f"BagiMahjongArena (default {DEFAULT_ARENA.relative_to(ROOT)})")
    judge_parser.add_argument("--ledger", type=Path, default=DEFAULT_LEDGER, help=f"the ledger of played calls, outside git (default {DEFAULT_LEDGER})")
    judge_parser.add_argument("--jobs", type=int, default=0, help="the arena's --jobs (default 0: one per core)")
    judge_parser.add_argument("--rules", default=None, help=RULES_HELP)
    return parser


def judge_main(arguments: argparse.Namespace) -> int:
    rules = probe_rules(arguments.arena, arguments.rules, arguments.jobs)
    if arguments.weights is not None:
        weights = weights_from_option(arguments.weights)
    else:
        weights = weights_of_finished_log((arguments.from_log or DEFAULT_JUDGE_LOG).expanduser(), arguments.generations, rules)
    return judge(JudgeOptions(weights=weights, arena=arguments.arena, ledger=arguments.ledger, jobs=arguments.jobs, rules=rules))


def main(argv: Optional[Sequence[str]] = None) -> int:
    arguments = build_parser().parse_args(argv)
    if arguments.command == "judge":
        try:
            return judge_main(arguments)
        except TuneError as error:
            print(f"error: {error}", file=sys.stderr)
            return error.exit_code
    if arguments.candidates < 2:
        print("error: --candidates is at least 2", file=sys.stderr)
        return EXIT_REFUSED
    try:
        options = TrainOptions(
            arena=arguments.arena, log=arguments.log, seed=arguments.seed, candidates=arguments.candidates, seeds=arguments.seeds,
            generations=arguments.generations, monitor_seeds=arguments.monitor_seeds, train_first=arguments.train_first,
            explore_first=arguments.explore_first, jobs=arguments.jobs, max_seconds=arguments.max_seconds, resume=arguments.resume,
            rules=probe_rules(arguments.arena, arguments.rules, arguments.jobs), base=arguments.base,
            start=None if arguments.start is None else weights_from_option(arguments.start, "--start"))
        return train(options)
    except TuneError as error:
        print(f"error: {error}", file=sys.stderr)
        return error.exit_code


if __name__ == "__main__":
    sys.exit(main())
