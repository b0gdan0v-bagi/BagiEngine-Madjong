"""The rows BagiMahjongNet writes (src/Mahjong/Arena/ArenaNetRows.h, docs/bot-net.md) as numpy arrays."""

import struct
import subprocess
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
MAGIC = b"BMNR"
VERSION = 1
KINDS = 34
PLANES = 25
SCALARS = 33
ACTIONS = 144
NUMBERS = PLANES * KINDS + SCALARS
MASK_BYTES = (ACTIONS + 7) // 8
HEADER_BYTES = 4 + 6 * 4
NO_TEACHER = 255

ROW = np.dtype(
    [
        ("input", np.uint8, (NUMBERS,)),
        ("mask", np.uint8, (MASK_BYTES,)),
        ("teacher", np.uint8),
        ("played", np.uint8),
        ("seat", np.uint8),
        ("log_chance", "<f4"),
        ("points", "<i4"),
        ("seed", "<u4"),
    ]
)


def read_rows(path: Path) -> np.ndarray:
    """The rows of a file, mapped from the disk. A file of another input is refused."""
    with open(path, "rb") as file:
        header = file.read(HEADER_BYTES)
    if header[:4] != MAGIC or struct.unpack("<6I", header[4:]) != (VERSION, PLANES, KINDS, SCALARS, ACTIONS, ROW.itemsize):
        raise ValueError(f"{path}: no rows of input version {VERSION}")
    return np.memmap(path, dtype=ROW, mode="r", offset=HEADER_BYTES)


def program(build: str, name: str) -> Path:
    folder = ROOT / "build" / build / "bin"
    for file in (folder / f"{name}.exe", folder / name):
        if file.is_file():
            return file
    raise FileNotFoundError(f"{folder / name}: build it first")


def play_rows(build: str, out: Path, **options) -> dict:
    """Runs BagiMahjongNet; `all_seats=True` is `--all-seats`. Returns the counts it prints."""
    command = [str(program(build, "BagiMahjongNet")), f"--out={out}"]
    for name, value in options.items():
        flag = "--" + name.replace("_", "-")
        if value is True:
            command.append(flag)
        elif value is not None and value is not False:
            command.append(f"{flag}={value}")
    done = subprocess.run(command, capture_output=True, text=True, cwd=ROOT)
    if done.returncode != 0:
        raise RuntimeError(done.stderr.strip())
    words = done.stdout.split()
    return {words[i]: int(words[i + 1]) for i in range(0, len(words), 2)}
