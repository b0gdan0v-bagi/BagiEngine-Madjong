"""Step 1: a network learns the choices of a teacher (docs/bot-net.md).

    python tools/net/imitate.py data  --out build/net/data --seeds 100000
    python tools/net/imitate.py train --data build/net/data --out build/net/imitation
"""

import argparse
import json
import time
from pathlib import Path

import numpy as np
import torch
from torch.nn import functional

import model
import rows

# Seeds of no other run of the project; the test hands are never trained on nor looked at while training
TRAIN_FIRST = 600_000_000
CHECK_FIRST = 690_000_000
TEST_FIRST = 691_000_000
HELD_OUT_SEEDS = 5000
# Level 8 without the network, by whose play the network learnt
PLAIN_LEVEL_EIGHT = "8:classicNet=0"


def make_data(args) -> None:
    args.out.mkdir(parents=True, exist_ok=True)
    for name, first, seeds in (("train", TRAIN_FIRST, args.seeds), ("check", CHECK_FIRST, HELD_OUT_SEEDS), ("test", TEST_FIRST, HELD_OUT_SEEDS)):
        started = time.time()
        counts = rows.play_rows(args.build, args.out / f"{name}.rows", player=args.teacher, others=args.teacher, teacher=args.teacher, all_seats=True, first=first, seeds=seeds, jobs=0)
        print(name, counts, f"{time.time() - started:.1f} s", flush=True)


def unpack_mask(mask: torch.Tensor) -> torch.Tensor:
    bits = (mask.unsqueeze(-1) >> torch.arange(8, device=mask.device, dtype=torch.uint8)) & 1
    return bits.flatten(1)[:, : rows.ACTIONS].bool()


def masked(outputs: torch.Tensor, mask: torch.Tensor) -> torch.Tensor:
    return outputs.float().masked_fill(~unpack_mask(mask), float("-inf"))


def batches(data: np.ndarray, size: int, device, order: np.ndarray | None = None):
    for begin in range(0, len(data), size):
        part = data[begin : begin + size] if order is None else data[np.sort(order[begin : begin + size])]
        yield (torch.from_numpy(np.array(part["input"])).to(device), torch.from_numpy(np.array(part["mask"])).to(device), torch.from_numpy(part["teacher"].astype(np.int64)).to(device))


# What the first listed action says of the decision: the parts of the report
def kinds_of(teacher: np.ndarray, phase: np.ndarray) -> dict:
    return {"turn": phase == 0, "window": phase == 1}


@torch.no_grad()
def agreement(net, data: np.ndarray, device) -> dict:
    net.eval()
    hits, loss = [], 0.0
    for numbers, mask, teacher in batches(data, 32768, device):
        with torch.autocast(device.type, torch.float16, enabled=device.type == "cuda"):
            outputs = net(numbers)
        outputs = masked(outputs, mask)
        loss += functional.cross_entropy(outputs, teacher, reduction="sum").item()
        hits.append((outputs.argmax(1) == teacher).cpu().numpy())
    hits = np.concatenate(hits)
    phase = data["input"][:, rows.PLANES * rows.KINDS]
    report = {"loss": loss / len(data), "all": float(hits.mean())}
    for name, held in kinds_of(data["teacher"], phase).items():
        report[name] = float(hits[held].mean())
    return report


def train(args) -> None:
    device = torch.device(args.device)
    torch.manual_seed(args.seed)
    order_rng = np.random.default_rng(args.seed)
    # Read whole: the rows of one batch lie all over the file
    train_rows = np.concatenate([np.array(rows.read_rows(path)) for path in [args.data / "train.rows", *args.more]])
    check_rows = np.array(rows.read_rows(args.data / "check.rows"))
    net = model.Net(args.width, args.inner, args.blocks).to(device)
    if args.start:
        net.load_state_dict(torch.load(args.start, map_location=device)["net"])
    parameters = sum(p.numel() for p in net.parameters())
    print(f"{len(train_rows)} rows, {net.first.in_features} features, {parameters} parameters", flush=True)
    optimizer = torch.optim.AdamW(net.parameters(), lr=args.rate, weight_decay=args.decay)
    steps = args.epochs * -(-len(train_rows) // args.batch)
    schedule = torch.optim.lr_scheduler.OneCycleLR(optimizer, args.rate, total_steps=steps, pct_start=0.05)
    scaler = torch.amp.GradScaler(device.type, enabled=device.type == "cuda")
    args.out.mkdir(parents=True, exist_ok=True)
    report = {"shape": net.shape, "rows": len(train_rows), "parameters": parameters, "epochs": []}
    for epoch in range(args.epochs):
        net.train()
        started, total = time.time(), 0.0
        for numbers, mask, teacher in batches(train_rows, args.batch, device, order_rng.permutation(len(train_rows))):
            with torch.autocast(device.type, torch.float16, enabled=device.type == "cuda"):
                outputs = net(numbers)
            loss = functional.cross_entropy(masked(outputs, mask), teacher)
            optimizer.zero_grad(set_to_none=True)
            scaler.scale(loss).backward()
            scaler.step(optimizer)
            scaler.update()
            schedule.step()
            total += loss.detach()
        seconds = time.time() - started
        line = {"epoch": epoch + 1, "seconds": round(seconds, 1), "train_loss": float(total) / -(-len(train_rows) // args.batch), **agreement(net, check_rows, device)}
        report["epochs"].append(line)
        print({k: round(v, 4) if isinstance(v, float) else v for k, v in line.items()}, flush=True)
        torch.save({"net": net.state_dict(), "shape": net.shape}, args.out / "net.pt")
    model.export(net, args.out / "net.bin")
    report["test"] = agreement(net, np.array(rows.read_rows(args.data / "test.rows")), device)
    (args.out / "report.json").write_text(json.dumps(report, indent=1))
    print("test", report["test"], flush=True)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    commands = parser.add_subparsers(dest="command", required=True)
    data = commands.add_parser("data")
    data.add_argument("--out", type=Path, required=True)
    data.add_argument("--build", default="windows-clang-release")
    data.add_argument("--teacher", default=PLAIN_LEVEL_EIGHT)
    data.add_argument("--seeds", type=int, default=100_000)
    data.set_defaults(run=make_data)
    learn = commands.add_parser("train")
    learn.add_argument("--data", type=Path, required=True)
    learn.add_argument("--more", type=Path, nargs="*", default=[], help="more files of rows to train on")
    learn.add_argument("--start", type=Path, help="a net.pt to go on from")
    learn.add_argument("--out", type=Path, required=True)
    learn.add_argument("--device", default="cuda")
    learn.add_argument("--seed", type=int, default=1)
    learn.add_argument("--epochs", type=int, default=6)
    learn.add_argument("--batch", type=int, default=4096)
    learn.add_argument("--rate", type=float, default=2e-3)
    learn.add_argument("--decay", type=float, default=1e-4)
    learn.add_argument("--width", type=int, default=512)
    learn.add_argument("--inner", type=int, default=256)
    learn.add_argument("--blocks", type=int, default=2)
    learn.set_defaults(run=train)
    args = parser.parse_args()
    args.run(args)


if __name__ == "__main__":
    main()
