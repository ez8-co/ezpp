---
name: ezpp-profile
description: Instrument ezpp scopes and diagnose or compare ezpp JSON profiles and folded stacks.
---

# Profile with ezpp

Use supplied hotspot evidence directly. To triage a snapshot file, run `python tools/ezpp_hotspots.py profile.json` from the repo root. Use full JSON for recursion, per-site aggregation, or other paths.

- Check JSON schema version 1. Rank tree paths by `self_ns`. `inclusive_ns` includes children. Follow `parent_id` to root 0. For flat sites, `wall_ns` merges overlaps within a site.
- Wall-clock time includes waiting. Tree time sums across threads and coroutine paths. Active calls leave unfinished measurements, and dropped child calls can inflate parent self time.
- Give the source or path, exact timing, call count, and a targeted next measurement as relevant. Inspect the source before suggesting a behavior change.
- Folded lines end in a self-time weight in ns. Split at the last space, then split frames on semicolons before percent decoding.

For a new capture, instrument with `EZPP()` or `EZPP_EX()`, enable `EZPP_OPT_FORCE_ENABLE`, and add `EZPP_OPT_CALL_TREE` for paths. Warm up, clear, run, and check `EZPP_SAVE_JSON(path)` after scopes finish. Compare equivalent source scopes under the same inputs, build, and worker count. Measure workload and collection cost separately.

See the README for capture APIs, schema details, and live IPC. [English](../../../README.en.md) · [简体中文](../../../README.md)
