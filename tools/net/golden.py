"""Writes tests/golden/net/: a tiny network with random weights, its packed form and the outputs this arithmetic gives both, which ComputerNetTest holds
the game's to.

    python tools/net/golden.py

Run again only after a change of the input or of the file (rows.VERSION)."""

from pathlib import Path

import numpy as np
import torch

import model
import rows

INPUTS = 16
FOLDER = rows.ROOT / "tests" / "golden" / "net"


def made_inputs() -> np.ndarray:
    """The inputs the test makes again (MadeInput)."""
    at = np.arange(INPUTS)[:, None] * 31 + np.arange(rows.NUMBERS)[None, :] * 7
    return (at % 11 * (at % 3)).astype(np.uint8)


def pack_rows(weights: np.ndarray) -> tuple[bytes, np.ndarray]:
    """The rows of `weights` in the packed form (docs/bot-net.md, "Eight bits") and the weights the game reads back from them."""
    size = np.abs(weights)
    step = np.maximum(1, (size.max(axis=1, keepdims=True) + 126) // 127)
    stored = np.sign(weights) * np.minimum((2 * size + step) // (2 * step), np.minimum(127, 32767 // step))
    data = b"".join(s.astype("<u2").tobytes() + row.astype("i1").tobytes() for s, row in zip(step, stored))
    return data, stored * step


def write_packed() -> None:
    """tiny.packed.bin and its outputs from tiny.bin, by a packer of its own that the game's is held to."""
    source = FOLDER / "tiny.bin"
    net = model.WholeNet(source)
    head = 4 + 7 * 4 + len(net.features) * 4
    parts = [b"BMN8", source.read_bytes()[4:head]]

    def layer(weights: np.ndarray, biases: np.ndarray) -> tuple:
        data, read_back = pack_rows(weights)
        parts.extend((data, biases.astype("<i4").tobytes()))
        return read_back, biases

    # The file holds the first layer by features, WholeNet by neurons
    first, biases = layer(net.first[0].T, net.first[1])
    net.first = (first.T, biases)
    net.blocks = [(layer(*inner), layer(*outer)) for inner, outer in net.blocks]
    net.last = layer(*net.last)
    (FOLDER / "tiny.packed.bin").write_bytes(b"".join(parts))
    (FOLDER / "tiny.packed.out").write_bytes(net.evaluate(made_inputs()).astype("<i4").tobytes())


def main() -> None:
    torch.manual_seed(1)
    FOLDER.mkdir(parents=True, exist_ok=True)
    net = model.Net(width=8, inner=6, blocks=2)
    # Few features keep the file small; spread over the whole input
    kept = torch.arange(0, len(net.index), 61)
    net.index, net.threshold = net.index[kept], net.threshold[kept]
    net.first = torch.nn.Linear(len(kept), 8)
    for parameter in net.parameters():
        torch.nn.init.normal_(parameter, std=1.0)
    model.export(net, FOLDER / "tiny.bin")
    outputs = model.WholeNet(FOLDER / "tiny.bin").evaluate(made_inputs())
    (FOLDER / "tiny.out").write_bytes(outputs.astype("<i4").tobytes())
    write_packed()
    print(outputs[:2, :8], outputs.std())


if __name__ == "__main__":
    main()
