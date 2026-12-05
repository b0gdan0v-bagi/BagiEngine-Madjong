"""Writes tests/golden/net/: a tiny network with random weights and the outputs this arithmetic gives it, which ComputerNetTest holds the game's to.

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
    print(outputs[:2, :8], outputs.std())


if __name__ == "__main__":
    main()
