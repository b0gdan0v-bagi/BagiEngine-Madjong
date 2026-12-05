"""The network: in PyTorch for the training, as a file of whole numbers for the game, and the game's arithmetic in numpy.

src/Mahjong/Game/ComputerNet.{h,cpp} reads the file and computes the same; docs/bot-net.md says both."""

import struct
from pathlib import Path

import numpy as np
import torch
from torch import nn

import rows

MAGIC = b"BMNN"
WEIGHT_BITS = 12
NEURON_BITS = 7
NEURON_MAX = 2047
OUTPUT_BITS = 12
NEURON_LIMIT = NEURON_MAX / (1 << NEURON_BITS)

_COPIES = [1, 2, 3, 4]
_SETS = [1, 2, 3]
_WAYS = [*range(1, 25), *range(26, 61, 2)]
# The thresholds of each plane and scalar, in the order of NetPlane and NetScalar (ComputerNetInput.h)
PLANE_THRESHOLDS = [
    _COPIES, _SETS, _COPIES, _COPIES,
    *[_SETS, _COPIES, _COPIES, _COPIES] * 3,
    _COPIES, [1], [1], [1, 2, 3], _WAYS, [1, 2, 3], [*range(1, 14)], [1, 2, 3, 4, 5], [1],
]  # fmt: skip
SCALAR_THRESHOLDS = [
    [1, 2], [*range(1, 12), *range(12, 92, 3)], _COPIES, [*range(1, 9)],
    [1], [1], [1], _COPIES, _COPIES, _COPIES, [1, 2], [1, 2], [1, 2],
    *[[*range(1, 24)]] * 4, [1, 2, 3], [1, 2, 3], [1],
    *[[*range(1, 9)]] * 5, *[_WAYS] * 5, *[[*range(1, 10)]] * 3,
]  # fmt: skip
assert len(PLANE_THRESHOLDS) == rows.PLANES and len(SCALAR_THRESHOLDS) == rows.SCALARS


def features() -> np.ndarray:
    """Every feature as (number of the input, threshold)."""
    made = []
    for plane, thresholds in enumerate(PLANE_THRESHOLDS):
        made += [(plane * rows.KINDS + kind, threshold) for kind in range(rows.KINDS) for threshold in thresholds]
    for scalar, thresholds in enumerate(SCALAR_THRESHOLDS):
        made += [(rows.PLANES * rows.KINDS + scalar, threshold) for threshold in thresholds]
    return np.array(made, dtype=np.uint16)


class Block(nn.Module):
    def __init__(self, width: int, inner: int):
        super().__init__()
        self.inner = nn.Linear(width, inner)
        self.outer = nn.Linear(inner, width)
        nn.init.zeros_(self.outer.weight)
        nn.init.zeros_(self.outer.bias)

    def forward(self, x):
        return (x + self.outer(self.inner(x).clamp(0.0, NEURON_LIMIT))).clamp(0.0, NEURON_LIMIT)


class Net(nn.Module):
    """`value` makes a second network of the same shape beside the first, which says the points to expect; only the training uses it."""

    def __init__(self, width: int = 512, inner: int = 256, blocks: int = 2, outputs: int = rows.ACTIONS):
        super().__init__()
        self.shape = {"width": width, "inner": inner, "blocks": blocks}
        pairs = torch.from_numpy(features().astype(np.int64))
        self.register_buffer("index", pairs[:, 0], persistent=False)
        self.register_buffer("threshold", pairs[:, 1].to(torch.uint8), persistent=False)
        self.first = nn.Linear(len(pairs), width)
        # A few hundred of the thousands of features hold at a time
        nn.init.normal_(self.first.weight, std=0.05)
        self.blocks = nn.ModuleList(Block(width, inner) for _ in range(blocks))
        self.last = nn.Linear(width, outputs)

    def forward(self, numbers):
        x = (numbers[:, self.index] >= self.threshold).to(self.first.weight.dtype)
        x = self.first(x).clamp(0.0, NEURON_LIMIT)
        for block in self.blocks:
            x = block(x)
        return self.last(x)


def _whole(tensor: torch.Tensor, bits: int, kind: str) -> np.ndarray:
    values = np.rint(tensor.detach().cpu().double().numpy() * (1 << bits))
    limit = np.iinfo(kind)
    return np.clip(values, limit.min, limit.max).astype(kind)


def export(net: Net, path: Path) -> None:
    """Writes the file the game reads, through a name of its own so a reader never sees half of it."""
    pairs = np.stack([net.index.cpu().numpy(), net.threshold.cpu().numpy()], axis=1).astype("<u2")
    shape = net.shape
    parts = [MAGIC, struct.pack("<7I", rows.VERSION, rows.NUMBERS, rows.ACTIONS, len(pairs), shape["width"], shape["inner"], shape["blocks"]), pairs.tobytes()]
    # Per feature its neurons, so the file holds the transposed matrix
    parts += [_whole(net.first.weight.T, WEIGHT_BITS, "<i2").tobytes(), _whole(net.first.bias, WEIGHT_BITS, "<i4").tobytes()]
    for layer in [layer for block in net.blocks for layer in (block.inner, block.outer)] + [net.last]:
        parts += [_whole(layer.weight, WEIGHT_BITS, "<i2").tobytes(), _whole(layer.bias, WEIGHT_BITS + NEURON_BITS, "<i4").tobytes()]
    part = path.with_suffix(path.suffix + ".part")
    part.write_bytes(b"".join(parts))
    part.replace(path)


class WholeNet:
    """A file of `export` with the arithmetic of ComputerNet::Evaluate, whole numbers alone."""

    def __init__(self, path: Path):
        data = path.read_bytes()
        if data[:4] != MAGIC:
            raise ValueError(f"{path}: no network")
        self._data, self._at = data, 4 + 7 * 4
        version, numbers, actions, count, width, inner, blocks = struct.unpack("<7I", data[4 : self._at])
        if (version, numbers, actions) != (rows.VERSION, rows.NUMBERS, rows.ACTIONS):
            raise ValueError(f"{path}: a network of another input")
        self.features = self._take("<u2", (count, 2)).astype(np.int64)
        self.first = (self._take("<i2", (count, width)).T, self._take("<i4", (width,)))
        self.blocks = [(self._layer(width, inner), self._layer(inner, width)) for _ in range(blocks)]
        self.last = self._layer(width, actions)
        assert self._at == len(data)

    def _take(self, kind: str, shape: tuple) -> np.ndarray:
        count = int(np.prod(shape))
        part = np.frombuffer(self._data, kind, count, self._at)
        self._at += part.nbytes
        return part.reshape(shape).astype(np.int64)

    def _layer(self, inputs: int, outputs: int):
        return self._take("<i2", (outputs, inputs)), self._take("<i4", (outputs,))

    @staticmethod
    def _apply(layer, x: np.ndarray, shift: int) -> np.ndarray:
        weights, biases = layer
        return (x @ weights.T + biases + (1 << (shift - 1))) >> shift

    def evaluate(self, numbers: np.ndarray) -> np.ndarray:
        held = (numbers[:, self.features[:, 0]] >= self.features[:, 1]).astype(np.int64)
        x = np.clip(self._apply(self.first, held, WEIGHT_BITS - NEURON_BITS), 0, NEURON_MAX)
        for inner, outer in self.blocks:
            middle = np.clip(self._apply(inner, x, WEIGHT_BITS), 0, NEURON_MAX)
            x = np.clip(x + self._apply(outer, middle, WEIGHT_BITS), 0, NEURON_MAX)
        return self._apply(self.last, x, WEIGHT_BITS + NEURON_BITS - OUTPUT_BITS)
