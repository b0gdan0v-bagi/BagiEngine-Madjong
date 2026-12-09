# The arena lab: long runs of the bot arena

A run of the bot arena that takes hours (`docs/bot-weights.md`, "The sieve") is not a command held open in a console. It is a **task
file** that the engine's arena runner (`engine/tools/arena/CLAUDE.md`) plays in the background: it can be paused, resumed after anything
ended it, watched, and it ends with a report. It also keeps the register of the seeds already played, so no verdict is made on seeds somebody
has looked at. The game's side is `tools/arena_project/`: the tasks (`tasks/*.json`), the adapter of `BagiMahjongArena` and the game's list
of played seeds (`seed_ranges.json`).

## Build the arena

A run plays the **release** build of `BagiMahjongArena`. From the root of the checkout, on Windows (Git Bash):

```bash
export PATH="$PWD/engine/.venv/Scripts:$PATH"      # the reflection generator needs jinja2
cmake --preset windows-clang-release
cmake --build --preset windows-clang-release --target BagiMahjongArena --parallel 12
```

On macOS:

```bash
export PATH="$PWD/engine/.venv/bin:$PATH"
cmake --preset macos-release
cmake --build --preset macos-release --target BagiMahjongArena
```

`--parallel` is the threads of the build; leave some to whoever works on the PC.

## Commands

All from the root of the checkout, with a Python of 3.10 or newer: `python3`, or `engine/.venv/Scripts/python` on a Windows PC whose
`python3` is the Store's stub. Below `arena` stands for `python3 engine/tools/arena/arena.py`.

| Command | What it does |
|---------|--------------|
| `arena list` | the tasks (and why one cannot start now) and the runs: state, progress, stage, speed, time left, the ranking so far |
| `arena check <task>` | `ok`, or every reason why the task cannot start |
| `arena start <task> --scale 0.01` | a rehearsal ("Rehearsals"); prints the run's id |
| `arena start <task>` | **the real run**: it plays the task's seeds and claims the judged ones for good |
| `arena threads <run> <n>` | how many threads the run takes, from its next portion on |
| `arena pause <run>` | no new portion after the one in flight |
| `arena resume <run>` | goes on: a paused run, or one that stopped, failed or whose process is gone |
| `arena stop <run>` | ends the run at once; what it has played stays, and `resume` goes on from there |
| `arena report <run>` | the whole report, markdown; it grows while the run plays |
| `arena pack <run>` | writes the result pack and prints its folder ("Taking a run to another machine") |
| `arena schema` | after a change of the fields of a task: rewrites `tools/arena_project/task.schema.json`, which gives an editor completion in task files |
| `arena list --json` | the same list for a program |

**Starting and watching.** `start` returns at once: the run is a detached process, so closing the console or ending the session that started
it does not end it. One run of the whole PC plays at a time; another one started meanwhile waits as `queued`, also behind a run that was paused while it
played (`stop` that one to let the next go). The PC is kept from sleeping while a run plays. A run plays in **portions** of a few seconds: a pause takes effect after the portion in flight, and a portion that was cut
off (a stop, a killed process, a reboot) is played again. A run whose process ended from outside shows as `stopped`, "the process is gone";
`resume` goes on, and an interrupted run ends with the same report, byte for byte, as one nobody touched.

**Half of the processor while somebody works on the PC.** A new run leaves only two processors free. Right after `start`, give it half of them
(`arena threads <run> 12` on a PC of 24). The portions run at a low priority anyway.

**Where the runs live:** `~/.bagi-ci/arena/mahjong/<run>/` (`BAGI_ARENA_HOME` moves `~/.bagi-ci/arena`). `report.md` is the report, `log.txt` what
happened, `journal.jsonl` every portion played with its numbers. After `start` a run reads **nothing of the checkout**: it has its own copies
of the program, the adapter and the files the task names, so a branch switch, a rebuild or an edit does not reach it. A finished run's folder
may be deleted; the list of the seeds it played stays beside the runs.

**Runs of an older engine** are in `~/.claude/arena`. Move that folder by hand, whole, since the list of the played seeds is in it:

```bash
mkdir -p ~/.bagi-ci && mv ~/.claude/arena ~/.bagi-ci/arena                            # macOS, Git Bash
```

```powershell
mkdir -Force $HOME\.bagi-ci; Move-Item $HOME\.claude\arena $HOME\.bagi-ci\arena       # PowerShell
```

Do it with no run live (`stop` it first), with `~/.bagi-ci/arena` not there yet (else the folder lands inside it) and before the first
`start` with the newer runner, which would not know the seeds already played. A moved run can be resumed. Afterwards start no run from a
checkout whose engine still uses the old folder.

## Taking a run to another machine

A run's folder is more than a person wants to carry: it has a copy of the program, and its journal and log grow as long as it plays. On the
PC that played it, `arena pack <run>` writes the **result pack** into `<run>/pack/` and prints that folder:

- `report.md`, `run.json` and `task.json`;
- `journal.jsonl.gz` and `log.txt.gz`;
- `seed_ranges.json`: the seeds of the portions in the journal, judged and not (empty for a rehearsal).

A run that still plays can be packed too, a run started from build.bagiz.dev like any other; each call writes the pack anew.

**A run from the page packs itself.** When it is done or stopped (Stop on the page or on the PC), the CI's runner calls `pack <run>`, zips
the folder into `<run>.zip` and keeps it as a file of the job, also of a `canceled` one; a failed run has none. The zip lies on the owner's
Google Drive in `bagi-ci/<repository>/<launch>/<node>/`, or on the server when the PC is not signed in to Drive. The run's page
downloads it either way. Reaching that Drive folder otherwise needs `bagi-ci drive login` with the same Google account and the same client:
`drive.file` shows a client only its own files (`BagiEngineSite/docs/ci.md`, "Долгий прогон" and "Google Drive").

**On a Mac:** download the zip from the run's page and unzip it; a pack of a console run is copied over by any means. Its files are read
as they are (`gunzip -k journal.jsonl.gz log.txt.gz` first for the two packed ones), without a build. A pack is for reading: no command of
the runner takes it back.

**The seeds are not carried over.** The register of the played seeds belongs to the PC that played: a Mac has none of the Windows PC's, and
nothing reads the pack's `seed_ranges.json`. The judged ranges of a real run still go into `tools/arena_project/seed_ranges.json` by hand,
in git ("Judged seeds"); the pack's file lists them in the same format.

## From build.bagiz.dev

The pipeline `arena` of `pipelines.toml` starts and watches a run from the page; its parameter `task` names the task file, and it runs on
the Windows PC. The job builds the release arena in a clean worktree of the branch's last commit and then starts the same detached run as
`arena start` does (`arena list` shows it), which reads nothing of the checkout afterwards.

It offers two tasks: `levels-scale` (the default; the classic levels against level 8, to see whether the steps of `docs/bot-levels.md` are
still even) and `net-vs-netsearch` (level 8 against the search with its network's rollouts, `docs/bot-search.md`, "The network in the
rollouts"; hours). Each task's `description` says what it measures and how long it takes.

**A run from the page is a real run.** The page has no rehearsal: a task with judged ranges started there claims them for good. Neither of
the two has one. Rehearse from the console ("Rehearsals").

The page shows the run's progress, stage, speed, time left, tables, log and report. **Pause** takes effect after the portion in flight,
**Resume** goes on, **Processor** sets the threads, and **Stop** makes the job `canceled` (its result pack still comes: "Taking a run to
another machine"); "Run the failed jobs again" then goes on with the
same run without a new build, also after a reboot. The site controls a run it started: a pause set from the console is lifted, and a stop
from the console cancels the job. A run started in a console is not shown there.

**Load.** The pipeline's `cpu` gives the build and the run half of the processor, the default while the owner works on the PC. The run gets
its threads right after its start (its first portion may take more). Its `priority` is `low`: it yields to builds.

A new task file of the folder needs its name in the `options` of `task` (`tests/arena_pipeline_test.py` fails without it); a task from a
todo entry needs no name there ("A task from a todo entry"). The machine needs this
repository in its `machine.toml` and the CI's daemon: `BagiEngineSite/docs/ci.md`, "Долгий прогон" and "Демон".

## A task from a todo entry

A task need not be a file of `tools/arena_project/tasks/`: it can live in a todo entry of area `mahjong` with the tag `arena`, as a fenced
block ```` ```json arena-task ```` in the body, written to the schema `tools/arena_project/task.schema.json`. Nothing is committed for it.

The page's Run form lists the `options` and the open entries of that kind together, each entry as `<title> (<id>)`. A run started from an
entry is named by the entry's id (`arena list` shows it under that name), plays on the Windows PC at the commit the branch stands on, and
commits or pushes nothing. The pack goes to Google Drive, and its link and the report come back into the entry.

**Judged seeds of such a task are held only by the PC's register.** The ranges of the folder's tasks and the game's file hold against
it, but no folder task is told of its ranges, and a git branch does not know what another PC played. Rehearse first ("Rehearsals"); the
real run is the one that claims the seeds for good.

## Rehearsals

`--scale s` below 1 plays `s` of every range's seeds (2 at least), `1 000 000 000` above the real ones. Nothing is checked against the
register or written to it, and the report says that its results decide nothing. Rehearse every new task (`--scale 0.01`) before the real run:
it goes through every stage with the same program, short. `list` estimates the real run from the speed the latest run measured.

A task of a todo entry is rehearsed from a file with the entry's id as its name (the same name the page gives the real run); `check` takes
no `--scale`:

```bash
python3 engine/tools/arena/arena.py --root . check --task-file <file> --name <entry id>
python3 engine/tools/arena/arena.py --root . start --task-file <file> --name <entry id> --scale 0.01
```

## Writing a task

A task is `tools/arena_project/tasks/<name>.json`; its name is the file's. `$schema` as in the examples lets the editor check it, and
`arena check <name>` says everything that stands against it.

Fields of every task: `title` (required) and `description`, words for people; `kind` (`compare` or `sieve`); `rules` (required): a shipped
preset's name (`classic`, `hong-kong`, ..., `docs/bot-arena.md`, "Rules") or the path of a preset file ending in `.xml`; `portionCells`,
optional: the participant x seed pairs of a portion, when the adapter's own size does not fit.

**A player** is written as the arena's `--focus` takes one (`docs/bot-arena.md`, "Build and run"): `random`, a level `1` .. `8`, a level with
knobs (`7:planMemory=1`), a level under a profile file (`7@<path>.xml`, "A bot profile in data"), a trained network (`net:<path>`,
`docs/bot-net.md`) or the search with a network (`netsearch:<base>:<rollouts>:<worlds>:<candidates>:<margin>:<path>`, `docs/bot-arena.md`,
"The search with the network's rollouts"). Level 8 takes knobs or a file only with `classicNet=0` among them. A path is relative to the root
of the checkout, holds no comma, and the run copies the file. Each player of a list is a
whole one: a part with knobs only, which `--focus` would put on the player before it, is refused when the run reads the answer.

**A range** is seeds: `first` and `seeds`. `others` is the player on the three other seats. A `judged` range gives a verdict, so its seeds must
be ones nobody has looked at ("Judged seeds").

The metrics are `points` (points a hand) and `wins` (the share of hands won, %); more is better. A verdict looks at the 95 % interval of a
player's paired difference to the player it is compared with, on the ranges it names: `above` needs the whole interval above 0, `notBelow`
needs it not wholly below 0.

### `compare`

The players on the same seeds, each range in turn. `players` are at least two, the first is what the others are compared with. `ranges` have
`name`, `first`, `seeds`, `others` (all required) and `judged`. `verdict` is optional: `player` (not the first), `metric`, and `above` /
`notBelow`, names of judged ranges. Without it the run gives tables only. `tasks/levels-scale.json` is one that reserves nothing.

```json
{
  "$schema": "../task.schema.json",
  "title": "A profile file against level 8",
  "kind": "compare",
  "rules": "classic",
  "players": ["8:classicNet=0", "8@config/bots/MahjongBotNormal.xml"],
  "ranges": [
    {"name": "decision", "first": 140000000, "seeds": 100000, "judged": true, "others": "normal"},
    {"name": "random", "first": 141000000, "seeds": 50000, "judged": true, "others": "random"}
  ],
  "verdict": {"player": "8@config/bots/MahjongBotNormal.xml", "metric": "points", "above": ["decision"], "notBelow": ["random"]}
}
```

### `sieve`

Many weight sets of the weighted player around a level (`docs/bot-weights.md`), ranked in stages, the better part on more seeds, until one is
left; that one is judged on seeds the ranking never saw. The long run of `docs/bot-weights.md`, "The sieve", was a task of this kind,
played once and removed; `arena list` estimates a task's duration from the latest measured speed ("Rehearsals"). `tests/golden/arena_lab/sieve_task.json` holds its stages: a new task is written
from it into `tools/arena_project/tasks/` with fresh judged ranges and the `$schema` of the examples, and its name goes into the pipeline's
`options` ("From build.bagiz.dev").

| Field | Meaning |
|-------|---------|
| `base` | the level the sets are drawn around and compared with: `"8"` |
| `randomSeed` | of the rng that draws the sets |
| `stages` | in order, each with `name`, `sets`, `first`, `seeds`, `others` (`normal` when absent) and one of `keep` and `notBelow` |
| `stages[].sets` | one of `{"sample": N}` (new sets around the base), `{"from": ["A", "B"]}` (what those earlier stages kept, a set of both once) and `{"childrenOf": "A", "count": N}` (new sets crossed from what `A` kept) |
| `stages[].keep` / `notBelow` | the best this many by paired points go on / `true`: those not significantly below the base go on |
| `judged` | the ranges of the winner alone: `name`, `first`, `seeds`, `others` |
| `verdict` | `metric`, and `above` / `notBelow`, names of `judged` ranges |

The first stage samples; a stage names only earlier ones; the parent of `childrenOf` must keep at least 2 sets; the last stage keeps exactly 1;
no two stages share a seed. The run first checks that the weights it has for the level play as the level does. When a `notBelow` stage keeps
nothing, the level stays and no further seed is played. How sets are drawn is code (`tools/arena_project/sieve.py`): the same task and the
same arena give the same sets.

```json
{
  "$schema": "../task.schema.json",
  "title": "A small sieve",
  "kind": "sieve",
  "rules": "classic",
  "base": "8",
  "randomSeed": 2,
  "stages": [
    {"name": "first", "sets": {"sample": 64}, "first": 150000000, "seeds": 10000, "keep": 8},
    {"name": "born", "sets": {"childrenOf": "first", "count": 64}, "first": 151000000, "seeds": 10000, "keep": 8},
    {"name": "last", "sets": {"from": ["first", "born"]}, "first": 152000000, "seeds": 100000, "keep": 1}
  ],
  "judged": [{"name": "decision", "first": 153000000, "seeds": 200000, "others": "normal"}],
  "verdict": {"metric": "points", "above": ["decision"]}
}
```

## Judged seeds

A player tuned or picked on some seeds would pass a verdict on them by its luck there. So a task cannot start, and a run does not play, where
its ranges overlap seeds held by another and **either of the two is judged**. Seeds no verdict rests on may be looked at any number of times.
The judged ranges from 12 000, 30 000 and 60 000 (1000 seeds each) lie inside the exploration range from 4000, so a task that explores there
steps over them.
Who holds seeds:

- **The game's list**, `tools/arena_project/seed_ranges.json`, in git: every range a page of `docs/` records as played, `judged` for one a
  verdict was or will be made on. It holds against every task. **Add a range here when a doc records it** - after a real run of this runner
  too, since the next list is of one PC only. A range on this list under `judged` can be played by no task.
- **The register of this PC**, `~/.bagi-ci/arena/mahjong/seeds.json`: what real runs have played here, by the task's content. The same task may
  be run again on its own judged seeds; a changed one (anything but `$schema`, `title`, `description` and `portionCells`) is another task
  and needs fresh ones.
- **The other task files**: the ranges they declare.
