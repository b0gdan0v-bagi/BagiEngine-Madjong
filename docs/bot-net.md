# The trained network

The entry `mahjong-bot-neural-net`: a small neural network trained on the owner's graphics card, first to repeat the choices of level 8, then by
playing. It is an arena player (`net:FILE`) and an experiment: no level, hint or control command reaches it.

## The rule (written before any judged hand)

The teacher and the ruler is **level 8**, the strongest level (owner, 2026-12-04). The player that is judged is the file the last round of the
training wrote, never the best of the checks on the way. Each range is played once:

| Range | First seed | Seeds | The three others |
|-------|-----------|-------|------------------|
| decision | 900 000 000 | 100 000 | level 8 |
| confirmation | 910 000 000 | 100 000 | level 8 |
| normal | 920 000 000 | 50 000 | Normal |
| random | 930 000 000 | 50 000 | random |

- **Stronger than level 8:** the paired points a hand against level 8 (`--focus=8,net:FILE`) are above 0 and significant on *decision* and on
  *confirmation*, and not significantly below 0 on *normal* and on *random*.
- **As strong:** not that, and not significantly below 0 on any of the four.
- **Weaker:** the rest.

The wins % is reported and decides nothing: the match is scored by points. The seeds from 600 000 000 (the rows of step 1) and from 700 000 000
(the rounds of step 2) are trained on; the checks while training play the explored seeds from 4000.
