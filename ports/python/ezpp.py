"""Standard-library instrumentation for Python with ezpp JSON schema 1."""

from contextlib import contextmanager
import json
import sys
import threading
from time import perf_counter_ns


class Profiler:
    def __init__(self, *, call_tree=False):
        self._call_tree = call_tree
        # ponytail: one lock keeps merged wall time exact; shard by site if contention dominates.
        self._lock = threading.Lock()
        self._local = threading.local()
        self._ids = {}
        self._generation = 0
        self.clear()

    def clear(self):
        with self._lock:
            self._generation += 1
            self._begin = perf_counter_ns()
            self._sites = {}
            self._paths = {}
            self._dropped = 0

    def scope(self, name, description=""):
        if not isinstance(name, str) or not isinstance(description, str):
            raise TypeError("Scope name and description must be strings")
        caller = sys._getframe(1)
        return self._measure(caller.f_code.co_filename, caller.f_lineno, name, description)

    @contextmanager
    def _measure(self, file, line, name, description):
        stack = getattr(self._local, "stack", None)
        if stack is None:
            stack = self._local.stack = []
        node = None
        with self._lock:
            generation = self._generation
            key = (file, line, name)
            site_id = self._ids.setdefault(key, len(self._ids) + 1)
            if site_id not in self._sites:
                source = dict(site_id=site_id, name=name, file=file, line=line, description=description)
                self._sites[site_id] = dict(source, end_line=0, calls=0, active_calls=0, recursive_calls=0,
                                            wall_ns=0, started=0)
            site = self._sites[site_id]
            start = perf_counter_ns()
            if not site["active_calls"]:
                site["started"] = start
            site["active_calls"] += 1
            site["calls"] += 1
            self_time = [0]
            parent = stack[-1] if stack and stack[-1][0] == generation else None
            depth = parent[4] + 1 if parent else 1
            # ponytail: scan the active frames for recursion; use per-thread site counters for deep stacks.
            if any(frame[0] == generation and frame[1] == site_id for frame in stack):
                site["recursive_calls"] += 1
            if self._call_tree:
                # ponytail: the same capture bounds as C++; expose dropped scopes in the snapshot.
                parent_id = parent[2]["id"] if parent and parent[2] else 0
                path = (parent_id, site_id)
                if depth <= 128 and (not parent or parent_id):
                    node = self._paths.get(path)
                    if node is None and len(self._paths) < 4096:
                        keys = ("site_id", "name", "file", "line", "description")
                        node = {k: site[k] for k in keys}
                        node.update(id=len(self._paths) + 1, parent_id=parent_id, calls=0, inclusive_ns=0, self_ns=0)
                        self._paths[path] = node
                if node is None:
                    self._dropped += 1
        stack.append((generation, site_id, node, self_time, depth))
        try:
            yield
        finally:
            stack.pop()
            with self._lock:
                if generation == self._generation:
                    stop = perf_counter_ns()
                    site["active_calls"] -= 1
                    if not site["active_calls"]:
                        site["wall_ns"] += stop - site["started"]
                    if node is not None:
                        spent = stop - start
                        node["calls"] += 1
                        node["inclusive_ns"] += spent
                        node["self_ns"] += max(0, spent - self_time[0])
                        if parent:
                            parent[3][0] += spent

    def snapshot(self):
        with self._lock:
            now = perf_counter_ns()
            elapsed = now - self._begin
            sites = [dict(site) for site in self._sites.values()]
            nodes = [dict(node) for node in self._paths.values()]
            dropped = self._dropped
        for site in sites:
            started = site.pop("started")
            site["active_wall_ns"] = now - started if site["active_calls"] else 0
            site["wall_percent"] = 100 * site["wall_ns"] / elapsed if elapsed else 0
            site["hotspot"] = elapsed > 0 and site["wall_ns"] * 5 >= elapsed
        captured = sum(node["self_ns"] for node in nodes)
        for node in nodes:
            hint = None
            if not dropped and captured and node["inclusive_ns"] * 5 >= captured:
                hint = "split_scope" if node["self_ns"] * 2 >= node["inclusive_ns"] else "inspect_children"
            node["hint"] = hint
        return dict(schema_version=1, elapsed_ns=elapsed, sites=sites, call_tree=dict(
            enabled=self._call_tree, dropped_calls=dropped, captured_ns=captured, nodes=nodes))

    def snapshot_json(self):
        return json.dumps(self.snapshot(), separators=(",", ":"))
