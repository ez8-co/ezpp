<h1 align="center">ezpp</h1>

<p align="center">A single-header C++ profiler for timed scopes, call trees, and flame graphs.</p>

<p align="center">
  <a href="https://github.com/ez8-co/ezpp/actions/workflows/ci.yml"><img alt="Build and test status" src="https://github.com/ez8-co/ezpp/actions/workflows/ci.yml/badge.svg?branch=master"></a>
  <a href="LICENSE"><img alt="MIT License" src="https://img.shields.io/badge/license-MIT-31775b"></a>
  <img alt="C++11 and later" src="https://img.shields.io/badge/C%2B%2B-11%2B-3263a8">
</p>

<p align="center"><a href="README.md">简体中文</a> · <strong>English</strong></p>

[EZPP Bench](#ezpp-bench) · [When to use ezpp](#when-to-use-ezpp) · [Quick start](#quick-start) · [Reports and agents](#reports-and-agents) · [Coroutine call paths](#coroutine-call-paths) · [Live profiling](#live-profiling) · [Python](#python) · [Measured overhead](#measured-overhead) · [Performance optimization guidelines](#performance-optimization-guidelines) · [Build and test](#build-and-test) · [Roadmap](#roadmap)

## EZPP Bench

[![EZPP Bench matrix comparing five agent harnesses on four profilers by score, latency, and token usage.](benchmarks/bench-matrix.png)](benchmarks/BENCH.md)

See the diagnostic scores, latency, token usage, and reproduction steps. [EZPP Bench leaderboard](benchmarks/BENCH.md)

Copy this prompt into your agent to install `ezpp-profile`, the skill for analyzing ezpp reports.

```text
Please install the ezpp-profile skill for this agent.
If the workspace contains the ezpp repository, use its .agents/skills/ezpp-profile directory.
Otherwise, fetch it from https://github.com/ez8-co/ezpp/tree/master/.agents/skills/ezpp-profile.
Use this agent's supported installation method, verify that SKILL.md is present,
and tell me the installation path.
```

## When to use ezpp

**Use ezpp when you can change the source and want to see which step makes an operation slow.** Add `EZPP()` to the functions you care about, enable the call tree, and export JSON. The report gives you functions, source locations, call counts, and timings that an agent can read directly.

In the wait-heavy benchmark, ezpp measured **3.79 seconds across 1,200 calls** to `await_batch`, about **67%** of the run. CPU sampling on the same workload ranked `scan_batch` first, showing where CPU time went. Use VTune when you have an existing binary or want hardware metrics such as cache misses. [See the measured call tree](benchmarks/RESULTS.md#先看一个慢任务)

## Quick start

Drop `ezpp.hpp` into your project and compile with C++11 or newer. This example times a nested call and exports JSON and folded stacks.

```cpp
#include "ezpp.hpp"
#include <chrono>
#include <thread>

void read_batch() {
    EZPP_EX("read batch");
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
}

int main() {
    EZPP_ADD_OPTION(EZPP_OPT_FORCE_ENABLE | EZPP_OPT_CALL_TREE);
    {
        EZPP();
        read_batch();
    }
    return EZPP_SAVE_JSON("profile.json") && EZPP_SAVE_FOLDED("profile.folded") ? 0 : 1;
}
```

`EZPP_OPT_FORCE_ENABLE` enables flat profiling. Add `EZPP_OPT_CALL_TREE` for nested scopes and matched `EZPP_BEGIN` / `EZPP_END` pairs on the same thread. Object lifetime macros contribute to flat reports. Direct-output macros print when their timing ends and also contribute to call paths when tree capture is enabled.

## Reports and agents

| Question | Entry point | Output |
| --- | --- | --- |
| Which sites take the most time? | `EZPP_PRINT()` / `EZPP_SAVE(path)` | Text report with recursion counts and hotspot markers |
| Where does the time go and what should I measure next? | `ezpp::inst().snapshot_json()` / `EZPP_SAVE_JSON(path)` | Versioned UTF-8 JSON with call paths and hints |
| How is time distributed across call paths? | `ezpp::inst().folded_stacks()` / `EZPP_SAVE_FOLDED(path)` | Folded stacks weighted in nanoseconds |

### Flame graph and JSON example

In the wait-heavy benchmark, `run_batches` took about 5.70 seconds, with about 66.5% spent in `await_batch`. Frame widths show wall-clock time, including waits. [Benchmark results](benchmarks/RESULTS.md#先看一个慢任务)

![Wall-clock flame graph of run_batches, with await_batch occupying about two-thirds of the width and scan_batch about one-third](benchmarks/wait-flamegraph.svg)

The JSON excerpt shows the call tree from the same capture, with timings in nanoseconds. [Full snapshot](benchmarks/RESULTS.json#L686)

```json
{
  "schema_version": 1,
  "call_tree": {
    "captured_ns": 5696356063,
    "nodes": [
      {"id": 1, "parent_id": 0, "name": "run_batches", "calls": 1, "self_ns": 1366803},
      {"id": 2, "parent_id": 1, "name": "prepare_queries", "calls": 1, "self_ns": 143600},
      {"id": 3, "parent_id": 1, "name": "await_batch", "calls": 1200, "self_ns": 3789886342},
      {"id": 4, "parent_id": 1, "name": "scan_batch", "calls": 24, "self_ns": 1904959318}
    ]
  }
}
```

For hotspot triage, give the agent a locally generated summary. It includes the top three entries with source locations, call counts, exact nanoseconds, and parent paths. It ranks call paths by `self_ns` and flat sites by `wall_ns`. Use the full `profile.json` for recursion, per-site aggregation, or additional paths. [ezpp-profile skill](.agents/skills/ezpp-profile/SKILL.md)

```sh
python tools/ezpp_hotspots.py profile.json
```

```sh
flamegraph.pl --countname nanoseconds profile.folded > profile.svg
```

<details>
<summary>JSON fields and capture limits</summary>

- Check `schema_version == 1`. A `site_id` identifies a site within one process. Both file exporters return whether the write succeeded.
- `sites[].wall_ns` is the completed wall-clock time for a site, with overlapping calls counted once. `wall_percent` divides this by the current capture's `elapsed_ns`. A site is a `hotspot` at 20% or more. Sites can overlap, so their percentages can add up to more than 100%.
- `recursive_calls` counts re-entries into a site on the same thread. `active_calls` and `active_wall_ns` describe calls still in progress.
- `call_tree.nodes` aggregates call paths across threads and coroutines. A root has `parent_id == 0`. `inclusive_ns` includes children, and `self_ns` subtracts the time of captured children. `captured_ns` sums `self_ns` across paths, which may overlap in wall-clock time.
- Capture is limited to 128 levels and 4096 paths. Excluded calls increment `dropped_calls`, and their time can remain in the parent's `self_ns`. With a complete capture, a path gets a `hint` when its inclusive time reaches 20% of `captured_ns`. If at least half is self time, the hint is `split_scope`. Other hot paths get `inspect_children`.
- `EZPP_CLEAR()` starts a fresh capture and discards prior statistics and scopes still in progress. Live snapshots sample sites individually. Export after the workers finish when comparing complete call counts.

</details>

## Coroutine call paths

A C++20 scheduler can keep one `ezpp::coroutine_context` per coroutine handle. Enable `EZPP_OPT_CALL_TREE` and instrument the coroutine body with `EZPP()`. Use the context whenever the scheduler resumes or destroys the handle.

```cpp
ezpp::coroutine_context profile;
profile.resume(handle);
// After suspension, another thread can resume with the same profile.
profile.resume(handle);
profile.destroy(handle);
```

Start the coroutine suspended and keep its context in the scheduler through handle destruction. Serialize resume and destroy operations for the same handle, with a synchronized handoff between threads. Each coroutine starts tracing at the root, and paths through the same sites are aggregated. A scope that spans `co_await` includes suspension in its wall time. Symmetric transfer through a handle returned from `await_suspend` bypasses the scheduler interface. Schedule the target explicitly to switch its profiling context. [Example and regression test](test/coroutine.cpp)

## Live profiling

Live profiling uses local IPC. Linux and macOS use a Unix domain socket, and Windows uses a named pipe. Include `ezpp_live.hpp`, enable profiling, and call `ezpp::serve_local(address, stop)` on an application-owned thread. To shut it down, set the atomic stop flag and join the thread. `ezpp::local_endpoint()` returns a default address containing the process ID. Standard input and output stay available to the application. [Example source](test/live.cpp)

Build and run the example. Press Enter to shut it down cleanly.

```sh
cmake -S test -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target ezpp_live
./build/ezpp_live /tmp/ezpp-demo.sock
```

When you need HTTP, start the Python 3.9+ bridge in a separate terminal. It connects to the existing process and can start and stop independently.

```sh
python tools/ezpp_live.py --socket /tmp/ezpp-demo.sock --port 7070
```

On Windows, run these commands in separate terminals. The example path assumes the Visual Studio generator.

```powershell
.\build\Release\ezpp_live.exe '\\.\pipe\ezpp-demo'
python tools/ezpp_live.py --pipe '\\.\pipe\ezpp-demo' --port 7070
```

The bridge listens only on `127.0.0.1` and prints its address and a per-run token. Include `Authorization: Bearer <token>` in HTTP requests. The local IPC endpoint is for clients running as the same user.

| Endpoint | Response |
| --- | --- |
| `GET /snapshot` | Current JSON snapshot |
| `GET /folded` | Folded stacks for flame graphs |
| `GET /pprof` | Gzip-compressed native Go pprof data |

To read directly over IPC, send one line containing `json` or `folded`. Replies start with `ok` or `error` and end with a blank line. Custom transports can still use `ezpp::serve_live(input, output)`. Link `advapi32` when building the IPC listener with MinGW.

Enable `EZPP_OPT_CALL_TREE` for `/folded` and `/pprof`. You can also convert a saved snapshot.

```sh
python tools/ezpp_pprof.py profile.json profile.pb.gz
go tool pprof -top profile.pb.gz
```

The pprof weights are instrumented self time. They include waiting and accumulate across threads.

## Python

Add `ports/python` to the module search path. The Python version uses the standard library and explicit `with` scopes. It supports flat statistics across threads and call trees within each thread. Its JSON works with the same agent skill and Go pprof converter. [Python implementation](ports/python/ezpp.py)

```python
from pathlib import Path
from ezpp import Profiler

profiler = Profiler(call_tree=True)
with profiler.scope("process batch"):
    result = sum(range(100_000))
Path("profile.json").write_text(profiler.snapshot_json(), encoding="utf-8")
```

## Measured overhead

- **Profiler overhead.** Hashing the call-path index reduced tree capture overhead from 169 to 153 ns/scope.
- **Speedup in the sample program.** Replacing repeated linear searches with a membership index reduced the synthetic CPU workload from 3.89 s to 3.33 ms with the same checksum. [Comparison results](benchmarks/RESULTS.md)

WSL2, GCC 14.2, musl 1.2.5, `-O3`. Medians from five alternating runs per build of the same benchmark. [Reproduction details](benchmarks/RESULTS.md#采集开销复测)

| Scenario | Scope entries per run | Before | After |
| --- | ---: | ---: | ---: |
| Flat, one thread | 2,000,000 | 134 ns/scope | **121 ns/scope** |
| Flat, four threads sharing one site | 1,600,000 | 794 ns/scope | **448 ns/scope** |
| Flat, one thread recursing 11 levels at one site | 2,200,000 | 125 ns/scope | **60 ns/scope** |
| Call tree, one thread | 2,200,000 | 208 ns/scope | **188 ns/scope** |

Flat profiling uses a mutex per site to merge overlapping time. On x86-64 Linux, contenders spin briefly before blocking. With the call tree disabled, inner recursive scopes can use the outer scope's timing.

## Performance optimization guidelines

> [!IMPORTANT]
> **Measure before optimizing, then rerun the same workload after the change.** _Refactoring: Improving the Design of Existing Code_ (p. 69) advises measuring actual performance even when you know the system well.

- Start with language-level costs such as iterator operations, copies, inlining, and RVO or NRVO.
- Improve algorithms and execution flow through better data structures, cache locality, parallelism, or batching where the measurements support them.
- Remove unnecessary work at the architecture level.
- Weigh scaling out or up against engineering time and stability, taking deployment cost and hardware constraints into account.

## Build and test

```sh
cmake -S test -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

With a C++20 compiler that supports `<coroutine>`, add `-DEZPP_TEST_COROUTINES=ON` to the configure command. GitHub Actions runs these tests and the Bench self-check on Windows and Linux.

## Roadmap

- [x] Recursion detection, hotspot markers, wall-time shares, and self-time hints
- [x] Call trees, JSON snapshots, FlameGraph folded stacks, and an agent skill
- [x] Live profiling over Unix sockets and Windows named pipes, a standalone HTTP bridge, and native Go pprof output
- [x] Python instrumentation with the shared JSON schema
- [x] C++20 call paths for coroutines resumed explicitly by a scheduler
