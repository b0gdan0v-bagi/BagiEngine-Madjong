"""The named `set_state` positions of the charters, as data and the params of the calls that make them (`tests/control_smoke.py` holds the
same positions for the smoke; it needs `BAGI_ENGINE_DIR` to import, so the data is written again here and `test_positions.py` checks it).

Importable by a charter script through `sys.path` (`tests/qa/`); no I/O. A tile list is one notation text of `Game/FixedWall.h`.
"""

import copy

SHORT_MATCH_HANDS = 8
SEAT_COUNT = 4
PERSONS = "PPPP"

# Seat 0 discards the 5p, seat 1 pungs it, draws the fourth one and upgrades; seat 3 waits on it.
ROBBING_DEAL = {
    "hands": [
        "5p 7p 8p 9p 4s 5s 6s 7s 8s 9s Ww Ww Nw",
        "5p 5p 1m 2m 3m 4m 5m 6m Sw Sw Wd Wd Gd",
        "1p 2p 3p 2m 3m 4m 6s 6s 6s Rd Wd Sw Ww",
        "3p 4p 1s 2s 3s 7m 8m 9m Ew Ew Ew Rd Rd",
    ],
    "live": "1s 9s Nw Gd 5p",
    "east": 0,
}
# The first two lead to the claim window of seat 1 (it may pung the 5p; the pung is the second action), all of them to the robbing window of seat 3
ROBBING_ACTIONS = [
    {"type": "discard", "tile": "5p", "declareCalling": False},
    {"type": "claim", "claim": "pung"},
    {"type": "discard", "tile": "Gd", "declareCalling": False},
    {"type": "discard", "tile": "9s", "declareCalling": False},
    {"type": "discard", "tile": "Nw", "declareCalling": True},
    {"type": "discard", "tile": "Gd", "declareCalling": False},
    {"type": "upgrade_kong", "tile": "5p"},
]
CLAIM_WINDOW_ACTIONS = ROBBING_ACTIONS[:1]
PUNG_ACTIONS = ROBBING_ACTIONS[:2]
ROBBING_CLAIM = {"type": "claim", "claim": "mahjong"}

# Seat 0 holds four pungs of honours and wins on its second draw
LIMIT_DEAL = {
    "hands": [
        "Ew Ew Ew Sw Sw Sw Ww Ww Ww Rd Rd Rd Nw",
        "2p 5p 8p 2s 5s 8s 2m 5m 8m 3s 6s 9p 4m",
        "3p 6p 9p 3s 6s 9s 3m 6m 9m 4p 7s 5m 1m",
        "4p 7p 1s 4s 7s 1m 7m 9m 3m 6m 8s 5p 2m",
    ],
    "live": "Gd Wd 1p 9s Nw",
    "east": 0,
}
LIMIT_ACTIONS = [
    {"type": "discard", "tile": "Gd", "declareCalling": True},
    {"type": "discard", "tile": "Wd", "declareCalling": False},
    {"type": "discard", "tile": "1p", "declareCalling": False},
    {"type": "discard", "tile": "9s", "declareCalling": False},
    {"type": "win"},
]
LIMIT_SCORES = [100, 200, 300, 400]

# The log of a short match from ROBBING_DEAL by four people: the start with its state, the hand, three actions
LOG_LINES = [
    '{"build":"","event":"start","gameVersion":"","levels":[5,5,5,5],"platform":"unknown","seats":"PPPP","seed":1,"settings":{"flowers":false,"handsPerMatch":8,"limit":500,"replayDrawnHand":true,"startingScore":2000},"state":{"deal":{"east":0,"hands":[["5p","7p","8p","9p","4s","5s","6s","7s","8s","9s","Ww","Ww","Nw"],["5p","5p","1m","2m","3m","4m","5m","6m","Sw","Sw","Wd","Wd","Gd"],["1p","2p","3p","2m","3m","4m","6s","6s","6s","Rd","Wd","Sw","Ww"],["3p","4p","1s","2s","3s","7m","8m","9m","Ew","Ew","Ew","Rd","Rd"]],"live":["1s","9s","Nw","Gd","5p"],"loose":[]},"handsPlayed":0,"scores":[2000,2000,2000,2000]},"version":7}',
    '{"deal":[{"bonus":[],"concealed":["5p","7p","8p","9p","1s","4s","5s","6s","7s","8s","9s","Ww","Ww","Nw"]},{"bonus":[],"concealed":["5p","5p","1m","2m","3m","4m","5m","6m","Sw","Sw","Wd","Wd","Gd"]},{"bonus":[],"concealed":["1p","2p","3p","6s","6s","6s","2m","3m","4m","Sw","Ww","Rd","Wd"]},{"bonus":[],"concealed":["3p","4p","1s","2s","3s","7m","8m","9m","Ew","Ew","Ew","Rd","Rd"]}],"east":0,"event":"hand","number":0,"roundWind":"East","winds":["East","South","West","North"]}',
    '{"action":{"declareCalling":false,"tile":"5p","type":"discard"},"by":"person","event":"action","seat":0}',
    '{"action":{"claim":"pung","type":"claim"},"by":"person","event":"action","seat":1}',
    '{"action":{"declareCalling":false,"tile":"Gd","type":"discard"},"by":"person","event":"action","seat":1}',
]
LOG_TEXT = "\n".join(LOG_LINES) + "\n"
LOG_EVENTS_AT_CLAIM = 4  # the start, the hand, the discard of 5p and the pung: seat 1 has to discard


def _people(seats):
    return {"seats": seats, "settings": {"handsPerMatch": SHORT_MATCH_HANDS}}


def robbing_deal(seats=PERSONS):
    """`set_state` params: the first hand of `ROBBING_DEAL`, seat 0 to discard."""
    return {**_people(seats), "deal": copy.deepcopy(ROBBING_DEAL)}


def limit_deal(seats=PERSONS, hands_played=SHORT_MATCH_HANDS - 1, scores=None):
    """`set_state` params: the last hand of a short match (`LIMIT_ACTIONS` end the hand, `next_hand` the match); `scores` None keeps the starting ones."""
    params = {**_people(seats), "deal": copy.deepcopy(LIMIT_DEAL), "handsPlayed": hands_played}
    if scores is not None:
        params["scores"] = list(scores)
    return params


def log_position(until=LOG_EVENTS_AT_CLAIM, seats=PERSONS):
    """`set_state` params: the log cut after `until` events (None: the whole log); at the default seat 1 has to discard."""
    params = {"log": LOG_TEXT, "seats": seats}
    if until is not None:
        params["until"] = until
    return params


def reset(seed, seats, hands=SHORT_MATCH_HANDS, level=None):
    """`reset` params of a match from a seed (`seats` one letter per seat: P person, C computer)."""
    params = {"seed": seed, "seats": seats, "hands": hands}
    if level is not None:
        params["level"] = level
    return params
