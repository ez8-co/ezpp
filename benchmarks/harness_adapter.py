"""Local OpenClaw, DeepSeekHarness and ZimaOS-Blue adapters."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys
from urllib.parse import quote, urlparse
from urllib.request import Request, urlopen
from uuid import uuid4

from agent_compare import embedded_objects


def openclaw(node, cli, prompt):
    root = Path.cwd()
    config = root / "openclaw.json"
    model = os.environ["EZPP_BENCH_MODEL"]
    config.write_text(json.dumps({
        "models": {"mode": "replace", "providers": {"ezpp": {
            "baseUrl": os.environ["EZPP_BENCH_ORIGIN"] + "/v1",
            "apiKey": os.environ.get("EZPP_EVAL_API_KEY", "local-evaluation"),
            "api": "openai-completions",
            "models": [{"id": model, "name": model, "contextWindow": 16384, "maxTokens": 2048,
                        "compat": {"supportsUsageInStreaming": True}}],
        }}},
        "agents": {"defaults": {"model": {"primary": "ezpp/" + model}, "workspace": str(root / "workspace"),
                               "skipBootstrap": True}},
        "tools": {"profile": "minimal"},
        "plugins": {"enabled": False},
    }), encoding="utf-8")
    env = dict(os.environ, OPENCLAW_CONFIG_PATH=str(config), OPENCLAW_STATE_DIR=str(root / "state"))
    done = subprocess.run([node, cli, "agent", "--local", "--agent", "main", "--session-id", uuid4().hex,
                           "--message", prompt, "--json", "--thinking", "off", "--timeout", "120"],
                          env=env, capture_output=True, encoding="utf-8", errors="replace", timeout=150)
    if done.returncode:
        raise RuntimeError((done.stderr or done.stdout)[-1500:])
    result = next(row for row in embedded_objects(done.stdout) if "payloads" in row)
    raw_usage = result.get("meta", {}).get("agentMeta", {}).get("usage") or {}
    usage = None
    if "input" in raw_usage and "output" in raw_usage:
        usage = {
            "input_tokens": sum(raw_usage.get(k, 0) for k in ("input", "cacheRead", "cacheWrite")),
            "output_tokens": raw_usage["output"],
        }
    return {"response": "\n".join(x.get("text", "") for x in result["payloads"]), "usage": usage}


def dsh(node, cli, prompt):
    root = Path.cwd()
    model = os.environ["EZPP_BENCH_MODEL"]
    patch = root / "dsh-patch.json"
    config = [
        {"id": "agent-default-model", "config": {"provider": "ezpp-local", "model": model}},
        {"id": "llm-pi-ai", "config": {"providers": {"ezpp-local": {
            "api": "openai-completions", "baseURL": os.environ["EZPP_BENCH_ORIGIN"] + "/v1",
            "apiKeyEnv": "EZPP_EVAL_API_KEY", "compat": {"supportsUsageInStreaming": True},
            "models": [{"id": model, "contextWindow": 16384, "maxTokens": 2048}],
        }}}},
    ]
    patch.write_text(json.dumps(config), encoding="utf-8")
    env = dict(os.environ, DSH_HOME=str(root / "state"))
    env.setdefault("EZPP_EVAL_API_KEY", "local-evaluation")
    env.pop("DEEPSEEK_API_KEY", None)
    done = subprocess.run([node, cli, "headless", "--patch", str(patch), "--json", "--permission-mode", "read-only",
                           "--approval-policy", "never", "-"], input=prompt, env=env, capture_output=True,
                          encoding="utf-8", errors="replace", timeout=150)
    events = [json.loads(line) for line in done.stdout.splitlines() if line.strip()]
    final = next((event for event in reversed(events) if event.get("type") == "final"), {})
    if done.returncode or (final.get("reason") or {}).get("kind") != "completed":
        raise RuntimeError((done.stderr or done.stdout)[-1500:])
    steps = [row.get("usage") for row in events if row.get("phase") == "step_end"]
    usage = None
    if steps and all(step and "inputTokens" in step and "outputTokens" in step for step in steps):
        usage = {
            "input_tokens": sum(step.get("totalTokens", step["inputTokens"] + step["outputTokens"])
                                - step["outputTokens"] for step in steps),
            "output_tokens": sum(step["outputTokens"] for step in steps),
        }
    return {"response": final["text"], "usage": usage}


def blue_response(lines):
    # ponytail: Blue emits each JSON event on one SSE data line.
    chunks = []
    for raw in lines:
        if not raw.startswith(b"data:"):
            continue
        data = raw[5:].strip()
        if data == b"[DONE]":
            break
        event = json.loads(data)
        if event.get("error"):
            raise RuntimeError("Blue stream error: " + str(event["error"]))
        chunks.append(event.get("delta") or "")
        if event.get("done"):
            # Blue's stats can contain estimates when the provider omits usage.
            actual = event.get("usage") or {}
            usage = {"input_tokens": actual["prompt_tokens"], "output_tokens": actual["completion_tokens"]} if (
                "prompt_tokens" in actual and "completion_tokens" in actual) else None
            return {"response": event.get("content") or "".join(chunks), "usage": usage}
    raise RuntimeError("Blue stream ended before reporting a final answer")


def blue(origin, provider, prompt):
    parsed = urlparse(origin)
    if parsed.scheme != "http" or parsed.hostname != "127.0.0.1" or parsed.path or parsed.query or parsed.fragment:
        raise ValueError("Blue origin must be loopback-only")
    headers = {"Content-Type": "application/json"}
    if token := os.environ.get("EZPP_BLUE_TOKEN"):
        headers["Authorization"] = "Bearer " + token
    elif key := os.environ.get("EZPP_BLUE_API_KEY"):
        headers["X-API-Key"] = key

    def request(method, path, data=None):
        body = json.dumps(data).encode("utf-8") if data is not None else None
        return urlopen(Request(origin + "/api/v1" + path, method=method, data=body, headers=headers),
                       timeout=150)

    with request("POST", "/conversations", {"title": "ezpp bench"}) as response:
        conversation = json.load(response)
    path = "/conversations/" + quote(conversation["id"], safe="")
    try:
        with request("POST", path + "/messages/stream", {
            "message": prompt, "model": os.environ["EZPP_BENCH_MODEL"], "provider": provider,
            "web_search_enabled": False, "deep_research_enabled": False,
        }) as response:
            return blue_response(response)
    finally:
        try:
            request("DELETE", path).close()
        except OSError:
            pass


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="mode", required=True)
    claw = commands.add_parser("openclaw")
    claw.add_argument("node")
    claw.add_argument("cli")
    headless = commands.add_parser("dsh")
    headless.add_argument("node")
    headless.add_argument("cli")
    server = commands.add_parser("blue")
    server.add_argument("origin")
    server.add_argument("--provider", default="openai")
    args = parser.parse_args()
    prompt = sys.stdin.read()
    if args.mode == "openclaw":
        result = openclaw(args.node, args.cli, prompt)
    elif args.mode == "dsh":
        result = dsh(args.node, args.cli, prompt)
    else:
        result = blue(args.origin, args.provider, prompt)
    print(json.dumps(result))
