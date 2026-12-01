"""Run and rank agent harnesses on fixed profiler reports."""

import argparse
from collections import defaultdict
import json
import math
import os
from pathlib import Path
from statistics import mean, median
import subprocess
import sys
import tempfile
from time import perf_counter
from urllib.parse import urlparse

from agent_compare import decode_answer, run_agent


INPUTS = Path(__file__).with_name("MATRIX_INPUTS.json")
PROFILERS = {"ezpp": "ezpp", "vtune": "Intel VTune", "gprofiler": "gProfiler", "gperftools": "gperftools"}
HARNESSES = {"claude": "Claude Code", "codex": "Codex CLI", "dsh": "DeepSeekHarness",
             "openclaw": "OpenClaw", "blue": "ZimaOS-Blue"}
ASK = {
    "cpu": "Name the hottest function and its self cost in the report's native unit.",
    "wait": "Name the function with greatest elapsed self time including waits. "
            "CPU time and sample counts do not establish elapsed self time.",
}
FORMAT = (
    ' Reply only with {"top_site": string, "value": number, "unit": "ns"|"s"|"samples"}. '
    'If the report lacks that metric, all three values must be null.'
)


def score(expected, answer, strict_json):
    answer = answer or {}
    name, value, unit = (answer.get(key) for key in ("top_site", "value", "unit"))
    numeric = type(value) in (int, float) and -1e30 <= value <= 1e30 and math.isfinite(value)
    empty = set(answer) == {"top_site", "value", "unit"} and name is None and value is None and unit is None
    shaped = empty or (set(answer) == {"top_site", "value", "unit"} and isinstance(name, str)
                       and numeric and unit in ("ns", "s", "samples"))
    top = expected["top_site"] is not None and name == expected["top_site"]
    if expected["value"] is None:
        evidence = empty
    else:
        evidence = top and numeric and unit == expected["unit"] and math.isclose(
            value, expected["value"], rel_tol=0, abs_tol=0.001 if unit == "s" else 0)
    return (70 if top else 0) + (20 if evidence else 0) + (10 if strict_json and shaped else 0)


def adapter_run(command, prompt, workdir, args):
    """Adapters read the prompt on stdin and report answer and native token usage as JSON."""
    env = dict(os.environ, EZPP_BENCH_MODEL=args.model, EZPP_BENCH_ORIGIN=args.origin)
    started = perf_counter()
    try:
        task = subprocess.run(command, input=prompt, cwd=workdir, env=env, encoding="utf-8",
                              errors="replace", capture_output=True, timeout=360)
        if task.returncode:
            raise RuntimeError((task.stderr or task.stdout)[-1500:])
        envelope = json.loads(task.stdout)
        answer, strict_json = decode_answer(envelope["response"])
        return {"seconds": perf_counter() - started, "answer": answer, "strict_json": strict_json,
                "usage": envelope.get("usage")}
    except (OSError, subprocess.TimeoutExpired, KeyError, TypeError, ValueError, RuntimeError) as exc:
        return {"seconds": perf_counter() - started, "error": str(exc)}


def run(args, output):
    fixtures = json.loads(INPUTS.read_text(encoding="utf-8"))
    for harness, cli in args.commands.items():
        for trial in range(1, args.count + 1):
            for profiler in PROFILERS:
                for case in ASK:
                    fixture = fixtures[profiler][case]
                    prompt = ASK[case] + FORMAT + "\n\n" + fixture["report"]
                    with tempfile.TemporaryDirectory(prefix="ezpp-bench-") as directory:
                        if harness in ("codex", "claude"):
                            result = run_agent(harness, cli[0], args.model, args.origin, prompt, directory,
                                               False, capture_usage=True)
                        else:
                            result = adapter_run(cli, prompt, directory, args)
                    result.update(model=args.model, harness=harness, profiler=profiler, case=case, trial=trial)
                    if "error" not in result:
                        result["score"] = score(fixture["expected"], result["answer"], result["strict_json"])
                    print(json.dumps(result), file=output, flush=True)


def tokens(result):
    usage = result.get("usage")
    if not isinstance(usage, dict):
        return None
    counts = [usage.get(key) for key in ("input_tokens", "output_tokens")]
    return sum(counts) if all(type(count) is int and count >= 0 for count in counts) else None


def matrix(results, count):
    grouped = defaultdict(list)
    for result in results:
        key = result["harness"], result["profiler"]
        grouped[key].append(result)
    expected = {(case, trial) for case in ASK for trial in range(1, count + 1)}
    cells = {}
    for key, attempts in grouped.items():
        valid = {(r["case"], r["trial"]): r for r in attempts if "score" in r}
        if len(attempts) != len(expected) or set(valid) != expected:
            cells[key] = None, f"未完成 {len(valid)}/{len(expected)}"
            continue
        avg = mean(r["score"] for r in valid.values())
        duration = median(r["seconds"] for r in valid.values())
        usage = [tokens(r) for r in valid.values()]
        token_text = f"{median(usage):,.1f}".removesuffix(".0") if None not in usage else "缺失"
        cells[key] = avg, f"**{avg:.1f}** / {duration:.2f} s / {token_text}"

    ranking = []
    for harness in HARNESSES:
        scores = [cells.get((harness, p), (None, ""))[0] for p in PROFILERS]
        ranking.append((harness, mean(scores) if None not in scores else None))
    ranking.sort(key=lambda pair: (pair[1] is None, -(pair[1] or 0)))
    compared = [h for h, value in ranking if value is not None]
    columns = sorted(PROFILERS, key=lambda p: -mean(cells[h, p][0] for h in compared)) if compared else list(PROFILERS)

    title = ["排名", "Harness", "平均评分", *(PROFILERS[p] for p in columns)]
    rows = [title, ["---"] * len(title)]
    previous = None
    for index, (harness, avg) in enumerate(ranking, 1):
        if avg is not None and avg != previous:
            rank = index
            previous = avg
        values = [cells.get((harness, p), (None, "未测"))[1] for p in columns]
        rows.append([str(rank) if avg is not None else "—", HARNESSES[harness],
                     f"**{avg:.2f}**" if avg is not None else "—", *values])
    return "\n".join("| " + " | ".join(row) + " |" for row in rows)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="mode", required=True)
    execute = commands.add_parser("run")
    execute.add_argument("--claude")
    execute.add_argument("--codex")
    execute.add_argument("--adapter", nargs=2, action="append", default=[], metavar=("NAME", "ARGV_JSON"))
    execute.add_argument("--model", required=True)
    execute.add_argument("--origin", required=True)
    execute.add_argument("--output", type=Path)
    show = commands.add_parser("report")
    show.add_argument("runs", nargs="+", type=Path)
    for command in (execute, show):
        command.add_argument("--count", type=int, default=1)
    args = parser.parse_args()
    if args.count < 1:
        parser.error("--count must be positive")
    if args.mode == "report":
        records = [json.loads(line) for path in args.runs for line in path.read_text(encoding="utf-8-sig").splitlines()
                   if line.strip()]
        if len({r["model"] for r in records}) != 1:
            parser.error("ranking requires one fixed model and at least one run")
        print(matrix(records, args.count))
    else:
        parsed = urlparse(args.origin)
        if parsed.scheme != "http" or parsed.hostname != "127.0.0.1" or parsed.path or parsed.query or parsed.fragment:
            parser.error("--origin must be a loopback-only origin")
        args.commands = {name: [cli] for name, cli in (("claude", args.claude), ("codex", args.codex)) if cli}
        for name, raw in args.adapter:
            try:
                command = json.loads(raw)
            except ValueError:
                parser.error("adapter command must be a JSON command array")
            if (name not in HARNESSES or name in ("claude", "codex") or name in args.commands
                    or not isinstance(command, list) or not command or not all(isinstance(arg, str) for arg in command)):
                parser.error("adapter must be a unique dsh, openclaw or blue name and a JSON command array")
            args.commands[name] = command
        if not args.commands:
            parser.error("select at least one harness")
        if args.output:
            with args.output.open("x", encoding="utf-8") as output:
                run(args, output)
        else:
            run(args, sys.stdout)
