"""Collect native profiler results from the same executable as compare.py."""

import argparse
import json
import os
from pathlib import Path
import re
from statistics import median
import subprocess
from time import perf_counter, sleep


TARGET = re.compile(r"elapsed_ns=(\d+) checksum=(\d+)")


def measured(command, env=None):
    started = perf_counter()
    proc = subprocess.run(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                          env=env, text=True, timeout=90)
    return proc.returncode, proc.stdout, perf_counter() - started


def attach_gprofiler(args, target, directory):
    log = directory / "gprofiler.log"
    with subprocess.Popen([*target, "--wait"], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                          stderr=subprocess.STDOUT, text=True) as process:
        command = [
            args.gprofiler, "--pids", str(process.pid), "-d", "2", "-f", "99", "-o", str(directory),
            "--perf-mode", "fp", "--perf-event", "cpu-clock", "--no-flamegraph", "--disable-pidns-check",
            "--disable-metadata-collection", "--disable-metrics-collection", "--dont-send-logs",
            "--no-java", "--no-python", "--no-dotnet", "--no-php", "--no-ruby", "--no-nodejs",
            "--log-file", str(log), "--pid-file", str(directory / "gprofiler.pid"),
        ]
        started = perf_counter()
        with (directory / "collector.txt").open("wb") as output:
            with subprocess.Popen(command, stdout=output, stderr=subprocess.STDOUT) as collector:
                # ponytail: gProfiler 1.57 logs attachment readiness; use a machine-readable signal when available.
                ready = False
                while collector.poll() is None and perf_counter() - started < 40:
                    if log.is_file() and "Started perf (fp mode)" in log.read_text(encoding="utf-8", errors="replace"):
                        ready = True
                        break
                    sleep(0.025)
                if ready:
                    process.stdin.write("\n")
                    process.stdin.flush()
                try:
                    code = collector.wait(timeout=20)
                except subprocess.TimeoutExpired:
                    collector.kill()
                    collector.wait()
                    code = 1
                seconds = perf_counter() - started
        output, _ = process.communicate(timeout=90)
    return code or process.returncode, output, seconds


def collect(tool, args, workload, rounds, directory):
    directory.mkdir(parents=True, exist_ok=False)
    target = [str(args.binary), workload, "scan", "off", str(rounds)]
    report = ""
    report_seconds = None
    report_code = None
    if tool == "gperftools":
        profile = directory / "profile.prof"
        env = dict(os.environ, LD_PRELOAD=str(args.libprofiler), CPUPROFILE=str(profile), LC_ALL="C")
        code, output, seconds = measured(target, env)
        if code == 0 and profile.is_file():
            report_code, report, report_seconds = measured([args.google_pprof, "--text", target[0], str(profile)])
            if report_code:
                report = "Report failed\n" + report
    elif tool == "gprofiler":
        code, output, seconds = attach_gprofiler(args, target, directory)
        collapsed = directory / "last_profile.col"
        if code == 0 and collapsed.is_file():
            report = "\n".join(line for line in collapsed.read_text(encoding="utf-8").splitlines()
                               if not line.startswith("#"))
    else:
        result = directory / "collection"
        code, output, seconds = measured(
            [args.vtune, "-collect", "hotspots", "-knob", "sampling-mode=sw",
             "-knob", "enable-characterization-insights=false", "-result-dir", str(result), "--", *target])
        if code == 0:
            report_code, report, report_seconds = measured(
                [args.vtune, "-report", "hotspots", "-result-dir", str(result), "-format", "csv"])
            if report_code:
                report = "Report failed\n" + report
    (directory / "stdout.txt").write_text(output, encoding="utf-8")
    (directory / "report.txt").write_text(report, encoding="utf-8")
    elapsed = TARGET.search(output)
    return {
        "exit_code": code,
        "collector_s": seconds,
        "report_s": report_seconds,
        "workload_ns": int(elapsed[1]) if elapsed else None,
        "checksum": int(elapsed[2]) if elapsed else None,
        "report_available": code == 0 and report_code in (None, 0) and bool(report.strip()),
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("binary", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--vtune")
    parser.add_argument("--gprofiler")
    parser.add_argument("--libprofiler")
    parser.add_argument("--google-pprof", default="google-pprof")
    parser.add_argument("--count", type=int, default=3)
    parser.add_argument("--cpu-rounds", type=int, default=64)
    parser.add_argument("--wait-rounds", type=int, default=24)
    args = parser.parse_args()
    args.binary = args.binary.resolve()
    tools = [name for name, value in (("vtune", args.vtune), ("gprofiler", args.gprofiler),
                                       ("gperftools", args.libprofiler)) if value]
    if not tools or min(args.count, args.cpu_rounds, args.wait_rounds) < 1:
        parser.error("Choose at least one profiler and use positive counts and rounds")
    for tool in tools:
        for workload, rounds in (("cpu", args.cpu_rounds), ("wait", args.wait_rounds)):
            runs = [collect(tool, args, workload, rounds, args.output / f"{tool}-{workload}-{trial + 1}")
                    for trial in range(args.count)]
            totals = {}
            for key in ("collector_s", "report_s", "workload_ns"):
                values = [run[key] for run in runs if run["exit_code"] == 0 and run[key] is not None]
                totals[key] = median(values) if values else None
            print(json.dumps(dict(tool=tool, workload=workload, runs=runs, medians=totals)), flush=True)
