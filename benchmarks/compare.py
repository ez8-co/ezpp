"""Measure ezpp and the lookup optimization against the same unprofiled binary."""

import argparse
import json
from pathlib import Path
from statistics import median
import subprocess
from time import perf_counter_ns


def run_case(program, kind, implementation, capture, rounds, profile=None):
    command = [str(program), kind, implementation, capture, str(rounds)]
    if profile is not None:
        command.append(str(profile))
    started = perf_counter_ns()
    result = subprocess.run(command, check=True, capture_output=True, text=True, timeout=300)
    elapsed = perf_counter_ns() - started
    values = dict(field.split("=", 1) for field in result.stdout.split())
    return {"workload_ns": int(values["elapsed_ns"]), "process_ns": elapsed, "checksum": int(values["checksum"])}


def benchmark(program, output, count, cpu_rounds, wait_rounds):
    output.mkdir(parents=True, exist_ok=True)
    report = {}
    for kind, rounds in (("cpu", cpu_rounds), ("wait", wait_rounds)):
        configurations = [("scan", "off"), ("scan", "flat"), ("scan", "tree"), ("indexed", "off")]
        runs = {f"{imp}-{capture}": [] for imp, capture in configurations}
        for trial in range(count):
            for impl, capture in configurations[trial % 4:] + configurations[:trial % 4]:
                path = output / f"{kind}-{capture}.json" if trial == 0 and capture != "off" else None
                runs[f"{impl}-{capture}"].append(run_case(program, kind, impl, capture, rounds, path))
        checksums = {run["checksum"] for group in runs.values() for run in group}
        if len(checksums) != 1:
            raise RuntimeError(f"{kind} produced different checksums across configurations")
        report[kind] = {
            "rounds": rounds,
            "checksum": checksums.pop(),
            "runs": runs,
            "medians": {
                name: {field: median(run[field] for run in group) for field in ("workload_ns", "process_ns")}
                for name, group in runs.items()
            },
        }
    return report


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--count", type=int, default=5)
    parser.add_argument("--cpu-rounds", type=int, default=32)
    parser.add_argument("--wait-rounds", type=int, default=8)
    args = parser.parse_args()
    if min(args.count, args.cpu_rounds, args.wait_rounds) < 1:
        parser.error("counts and rounds must be positive")
    print(json.dumps(benchmark(args.binary.resolve(), args.output, args.count, args.cpu_rounds, args.wait_rounds),
                     indent=2))
