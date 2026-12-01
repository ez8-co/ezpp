"""Score two agent CLIs on the same captured profiles and local model."""

import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import tempfile
from time import perf_counter
from urllib.parse import urlparse


EXPECTED = {"cpu": "scan_batch", "wait": "await_batch"}
SYSTEM = "You are evaluating a C++ profile. Use the supplied evidence and follow the requested output shape."
QUESTION = """Read the ezpp snapshot and identify the principal wall-time bottleneck.
Name the function measured by the best-supported scope, report its self time in nanoseconds, and
propose a concrete next diagnostic or optimization that follows from the evidence.
Answer with a single JSON object with keys top_site (string), self_ns (integer), next_step (string).
"""


def run_agent(name, cli, model, origin, prompt, workdir, codex_default_tools, capture_usage=False):
    env = os.environ.copy()
    output = Path(workdir) / "answer.txt"
    api_key = env.get("EZPP_EVAL_API_KEY")
    if name == "codex":
        instructions = Path(workdir) / "instructions.txt"
        instructions.write_text(SYSTEM, encoding="utf-8")
        command = [
            cli, "exec", "--sandbox", "read-only", "--skip-git-repo-check", "--ephemeral",
            "--ignore-user-config", "-m", model, "-c", 'model_provider="ezpp_local"',
            "-c", 'model_providers.ezpp_local.name="Local evaluation model"',
            "-c", "model_providers.ezpp_local.base_url=" + json.dumps(origin + "/v1"),
            "-c", 'model_providers.ezpp_local.wire_api="responses"',
            "-c", "model_instructions_file=" + json.dumps(str(instructions)),
            "-c", "model_context_window=16384",
            "--output-last-message", str(output), "-",
        ]
        if api_key:
            command[2:2] = ["-c", 'model_providers.ezpp_local.env_key="EZPP_EVAL_API_KEY"']
        if not codex_default_tools:
            command[2:2] = ["--disable", "shell_tool", "--disable", "skill_search", "-c", 'web_search="disabled"']
        if capture_usage:
            command[2:2] = ["--json"]
        stdin = prompt
    else:
        env.pop("ANTHROPIC_API_KEY", None)
        env.update(ANTHROPIC_BASE_URL=origin, ANTHROPIC_AUTH_TOKEN=api_key or "local-evaluation",
                   CLAUDE_CODE_DISABLE_NONESSENTIAL_TRAFFIC="1")
        command = [cli, "-p", "--restricted", "--tools", "", "--model", model, "--output-format", "json",
                   "--system-prompt", SYSTEM, prompt]
        stdin = None
    started = perf_counter()
    try:
        proc = subprocess.run(command, input=stdin, cwd=workdir, env=env, encoding="utf-8",
                              errors="replace", capture_output=True, timeout=360)
    except subprocess.TimeoutExpired:
        return {"seconds": perf_counter() - started, "error": "CLI timed out"}
    seconds = perf_counter() - started
    if proc.returncode != 0:
        return {"seconds": seconds, "error": (proc.stderr or proc.stdout)[-2500:]}
    try:
        usage = None
        if name == "codex":
            raw = output.read_text(encoding="utf-8")
            if capture_usage:
                turns = [event["usage"] for event in map(json.loads, proc.stdout.splitlines())
                         if event.get("type") == "turn.completed" and "usage" in event]
                if turns:
                    usage = {key: sum(turn[key] for turn in turns) for key in ("input_tokens", "output_tokens")}
        else:
            result = json.loads(proc.stdout)
            raw = result["result"]
            if capture_usage:
                reported = result.get("usage", {})
                if "input_tokens" in reported and "output_tokens" in reported:
                    usage = {
                        "input_tokens": sum(reported.get(key, 0) for key in (
                            "input_tokens", "cache_creation_input_tokens", "cache_read_input_tokens")),
                        "output_tokens": reported["output_tokens"],
                    }
        answer, strict_json = decode_answer(raw)
        if answer is None and not capture_usage:
            raise ValueError("Expected an answer object")
        record = {"seconds": seconds, "answer": answer, "strict_json": strict_json}
        if capture_usage:
            record["usage"] = usage
        return record
    except (OSError, KeyError, TypeError, ValueError) as exc:
        return {"seconds": seconds, "error": str(exc), "output": proc.stdout[-2500:]}


def decode_answer(raw):
    try:
        answer = json.loads(raw)
        return (answer, True) if isinstance(answer, dict) else (None, False)
    except (TypeError, ValueError):
        if not isinstance(raw, str):
            return None, False
        return next((obj for obj in embedded_objects(raw) if "top_site" in obj), None), False


def embedded_objects(text):
    decoder = json.JSONDecoder()
    for start in re.finditer(r"\{", text):
        try:
            obj, _ = decoder.raw_decode(text, start.start())
        except ValueError:
            continue
        if isinstance(obj, dict):
            yield obj


def run(args):
    root = Path(__file__).resolve().parents[1]
    skill = (root / ".agents/skills/ezpp-profile/SKILL.md").read_text(encoding="utf-8")
    agents = [("codex", args.codex), ("claude", args.claude)]
    for trial in range(args.count):
        for kind, expected in EXPECTED.items():
            snapshot = json.loads((args.profiles / f"{kind}-tree.json").read_text(encoding="utf-8"))
            prompt = f"{QUESTION}\nSkill instructions\n{skill}\nCaptured snapshot\n{json.dumps(snapshot)}"
            expected_ns = sum(row["self_ns"] for row in snapshot["call_tree"]["nodes"] if row["name"] == expected)
            for name, cli in agents[::(-1 if trial % 2 else 1)]:
                with tempfile.TemporaryDirectory(prefix="ezpp-harness-") as directory:
                    record = run_agent(name, cli, args.model, args.origin, prompt, directory, args.codex_default_tools)
                answer = record.get("answer", {})
                record.update(harness=name, model=args.model, trial=trial + 1, workload=kind,
                              top1_correct=answer.get("top_site") == expected,
                              evidence_correct=answer.get("self_ns") == expected_ns)
                print(json.dumps(record), flush=True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("profiles", type=Path)
    parser.add_argument("--codex", required=True)
    parser.add_argument("--claude", required=True)
    parser.add_argument("--origin", required=True)
    parser.add_argument("--model", required=True)
    parser.add_argument("--count", type=int, default=3)
    parser.add_argument("--codex-default-tools", action="store_true")
    args = parser.parse_args()
    parsed = urlparse(args.origin)
    if parsed.scheme != "http" or parsed.hostname != "127.0.0.1" or parsed.path or parsed.query or parsed.fragment:
        parser.error("--origin must be a loopback-only origin such as http://127.0.0.1:8080")
    if args.count < 1:
        parser.error("--count must be positive")
    run(args)
