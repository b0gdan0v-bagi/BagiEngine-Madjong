"""Step 2: the network of step 1 improves by playing (docs/bot-net.md).

    python tools/net/play.py --start build/net/imitation/net.pt --out build/net/play --rounds 100

A round: BagiMahjongNet plays hands on the CPU with the network drawing its actions, then the GPU moves the network towards the actions that
brought more points than the value network expected (PPO). Run again with the same --out it goes on where it stopped."""

import argparse
import json
import subprocess
import time
from pathlib import Path

import numpy as np
import torch
from torch.nn import functional

import model
import rows
from imitate import PLAIN_LEVEL_EIGHT, masked
from progress import write_page

PLAY_FIRST = 700_000_000
# The explored seeds of the project: looked at while training, so no verdict comes from them
CHECK_FIRST = 4000
POINTS_UNIT = 100.0


def advantages(points: np.ndarray, hand_ends: np.ndarray, values: np.ndarray, decay: float) -> np.ndarray:
    """Per decision how much better it went than expected: the steps of the expectation up to the end of the hand, where the points come, later
    ones weighing less (generalised advantage estimation; the points are not discounted)."""
    result = np.empty(len(points), np.float32)
    following, running = 0.0, 0.0
    for at in range(len(points) - 1, -1, -1):
        if hand_ends[at]:
            following, running = points[at], 0.0
        running = following - values[at] + decay * running
        result[at] = running
        following = values[at]
    return result


def hand_ends_of(data: np.ndarray) -> np.ndarray:
    ends = np.ones(len(data), bool)
    ends[:-1] = (data["seed"][1:] != data["seed"][:-1]) | (data["seat"][1:] != data["seat"][:-1])
    return ends


def arena_points(args, net: Path, seeds: int, others: str) -> dict:
    """The points a hand of the network taking its best action. Three level 8 without the network against one more share 0, so against them
    this is the paired difference to it."""
    command = [str(rows.program(args.build, "BagiMahjongArena")), f"--focus=net:{net}", f"--others={others}", f"--first={CHECK_FIRST}", f"--seeds={seeds}", f"--jobs={args.jobs}", "--json"]
    report = json.loads(subprocess.run(command, capture_output=True, text=True, check=True, cwd=rows.ROOT).stdout)
    points = report["focus"][0]["pointsPerHand"]
    return {"points": points["mean"], "half": points["half"]}


class Trainer:
    def __init__(self, args):
        self.args = args
        self.device = torch.device(args.device)
        self.state_path = args.out / "state.pt"
        going_on = self.state_path.is_file()
        state = torch.load(self.state_path if going_on else args.start, map_location=self.device)
        self.net = model.Net(**state["shape"]).to(self.device)
        self.net.load_state_dict(state["net"])
        self.value = model.Net(**state["shape"], outputs=1).to(self.device)
        self.optimizer = torch.optim.Adam(self.net.parameters(), lr=args.rate, eps=1e-5)
        self.value_optimizer = torch.optim.Adam(self.value.parameters(), lr=args.value_rate, eps=1e-5)
        self.round = 0
        if going_on:
            self.value.load_state_dict(state["value"])
            self.optimizer.load_state_dict(state["optimizer"])
            self.value_optimizer.load_state_dict(state["value_optimizer"])
            self.round = state["round"]
        for group in self.optimizer.param_groups:
            group["lr"] = args.rate

    def save(self) -> None:
        state = {"shape": self.net.shape, "net": self.net.state_dict(), "value": self.value.state_dict(), "optimizer": self.optimizer.state_dict()}
        state |= {"value_optimizer": self.value_optimizer.state_dict(), "round": self.round}
        part = self.state_path.with_suffix(".part")
        torch.save(state, part)
        part.replace(self.state_path)

    def autocast(self):
        return torch.autocast(self.device.type, torch.bfloat16, enabled=self.device.type == "cuda")

    @torch.no_grad()
    def expected(self, numbers: torch.Tensor) -> np.ndarray:
        parts = []
        for part in numbers.split(65536):
            with self.autocast():
                parts.append(self.value(part.to(self.device, non_blocking=True))[:, 0].float().cpu())
        return torch.cat(parts).numpy()

    def learn(self, data: np.ndarray) -> dict:
        args, device = self.args, self.device
        numbers = torch.from_numpy(np.array(data["input"]))
        mask = torch.from_numpy(np.array(data["mask"]))
        played = torch.from_numpy(data["played"].astype(np.int64))
        old = torch.from_numpy(np.array(data["log_chance"]))
        points = np.array(data["points"], np.float32) / POINTS_UNIT
        goal = torch.from_numpy(points)
        values = self.expected(numbers)
        gained = advantages(points, hand_ends_of(data), values, args.trace)
        explained = 1.0 - float(np.var(points - values) / np.var(points))
        gained = torch.from_numpy((gained - gained.mean()) / gained.std())
        totals = {"policy": 0.0, "entropy": 0.0, "moved": 0.0, "value": 0.0}
        steps = 0
        # The value network sees the hands more often than the policy does: it only has to be right
        for epoch in range(max(args.epochs, args.value_epochs)):
            for part in torch.randperm(len(data)).split(args.batch):
                batch = numbers[part].to(device, non_blocking=True)
                with self.autocast():
                    expected = self.value(batch)[:, 0]
                value_loss = functional.mse_loss(expected.float(), goal[part].to(device))
                self.value_optimizer.zero_grad(set_to_none=True)
                value_loss.backward()
                self.value_optimizer.step()
                if epoch >= args.epochs or self.round < args.value_rounds:
                    continue
                with self.autocast():
                    outputs = self.net(batch)
                chances = functional.log_softmax(masked(outputs, mask[part].to(device)), dim=1)
                chosen = chances.gather(1, played[part].to(device)[:, None])[:, 0]
                ratio = (chosen - old[part].to(device)).exp()
                better = gained[part].to(device)
                policy_loss = -torch.minimum(ratio * better, ratio.clamp(1 - args.clip, 1 + args.clip) * better).mean()
                entropy = -(chances.exp() * chances.masked_fill(chances == float("-inf"), 0.0)).sum(1).mean()
                loss = policy_loss - args.entropy * entropy
                self.optimizer.zero_grad(set_to_none=True)
                loss.backward()
                torch.nn.utils.clip_grad_norm_(self.net.parameters(), 0.5)
                self.optimizer.step()
                for name, value in (("policy", policy_loss), ("entropy", entropy), ("moved", ((ratio - 1) - ratio.log()).mean()), ("value", value_loss)):
                    totals[name] += value.detach()
                steps += 1
        return {"explained": explained, **{name: float(value) / max(steps, 1) for name, value in totals.items()}}

    def run(self) -> None:
        args = self.args
        net_path = args.out / "net.bin"
        rows_path = args.out / "round.rows"
        log_path = args.out / "log.jsonl"
        model.export(self.net, net_path)
        while self.round < args.rounds:
            started = time.time()
            others = args.others[self.round % len(args.others)]
            first = PLAY_FIRST + args.seed_offset + self.round * args.seeds
            counts = rows.play_rows(args.build, rows_path, player=f"net:{net_path}", others=others, sample=True, first=first, seeds=args.seeds, jobs=args.jobs)
            played = time.time()
            data = np.array(rows.read_rows(rows_path))
            line = {"round": self.round + 1, "others": others, "hands": counts["hands"], "points": round(counts["points"] / counts["hands"], 2), "play_s": round(played - started, 1)}
            line |= {name: round(value, 4) for name, value in self.learn(data).items()}
            line["learn_s"] = round(time.time() - played, 1)
            self.round += 1
            model.export(self.net, net_path)
            self.save()
            if self.round % args.check_every == 0:
                line["check"] = arena_points(args, net_path, args.check_seeds, PLAIN_LEVEL_EIGHT)
                model.export(self.net, args.out / f"net-{self.round}.bin")
            with open(log_path, "a", encoding="utf-8") as log:
                log.write(json.dumps(line) + "\n")
            write_page(args.out, args.rounds)
            print(line, flush=True)
        rows_path.unlink(missing_ok=True)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--start", type=Path, required=True, help="the net.pt of step 1")
    parser.add_argument("--out", type=Path, required=True)
    parser.add_argument("--build", default="windows-clang-release")
    parser.add_argument("--device", default="cuda")
    parser.add_argument("--others", nargs="+", default=[PLAIN_LEVEL_EIGHT], help="the opponents, one spec a round in turn")
    parser.add_argument("--rounds", type=int, default=100)
    parser.add_argument("--jobs", type=int, default=0, help="the threads that play; 0 is one per core")
    parser.add_argument("--seeds", type=int, default=20_000, help="a round plays four hands a seed")
    parser.add_argument("--seed-offset", type=int, default=0, help="another run plays other seeds")
    parser.add_argument("--epochs", type=int, default=3)
    parser.add_argument("--value-epochs", type=int, default=3)
    parser.add_argument("--value-rounds", type=int, default=3, help="the first rounds only teach the value network")
    parser.add_argument("--batch", type=int, default=16384)
    parser.add_argument("--rate", type=float, default=1e-4)
    parser.add_argument("--value-rate", type=float, default=3e-4)
    parser.add_argument("--clip", type=float, default=0.2)
    parser.add_argument("--trace", type=float, default=0.95)
    parser.add_argument("--entropy", type=float, default=0.003)
    parser.add_argument("--check-every", type=int, default=10)
    parser.add_argument("--check-seeds", type=int, default=10_000)
    args = parser.parse_args()
    args.out.mkdir(parents=True, exist_ok=True)
    Trainer(args).run()


if __name__ == "__main__":
    main()
