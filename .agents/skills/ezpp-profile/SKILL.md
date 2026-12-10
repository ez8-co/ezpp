---
name: ezpp-profile
description: Instrument ezpp scopes and diagnose or compare ezpp JSON profiles and folded stacks.
---

# Profile with ezpp

Use supplied hotspot evidence directly. Triage a snapshot with `python tools/ezpp_hotspots.py profile.json` from repo root (top paths only; no cross-path aggregation). Use full JSON for recursion, per-site aggregation, or other paths.

- Check JSON schema version 1. When `call_tree.enabled` is true, rank tree paths by `self_ns` (`inclusive_ns` includes children; follow `parent_id` to root 0). When `call_tree.enabled` is false, `self_ns` is absent: rank flat `sites` by `wall_ns`, which merges overlaps and recursion without double-counting.
- Wall-clock time includes waiting. Tree time sums across threads and coroutine paths. Active calls leave unfinished measurements, and dropped child calls can inflate parent self time.
- Give the source or path, exact timing, call count, and a targeted next measurement as relevant. Inspect the source before suggesting a behavior change.
- Folded lines are `<stack> <self_ns>`: (1) split at the last space, (2) split `<stack>` on `;` then percent-decode each frame (`%3B`→`;`, `%20`→space), (3) sum `self_ns` per leaf frame across all lines.

For a new capture, instrument with `EZPP()` or `EZPP_EX()`, enable `EZPP_OPT_FORCE_ENABLE`, and add `EZPP_OPT_CALL_TREE` for paths. Warm up, clear, run, and check `EZPP_SAVE_JSON(path)` after scopes finish. Compare equivalent source scopes under the same inputs, build, and worker count. Measure workload and collection cost separately.

See the README for capture APIs, schema details, and live IPC. [English](../../../README.en.md) · [简体中文](../../../README.md)
