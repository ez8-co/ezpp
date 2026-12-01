import json
from pathlib import Path
import subprocess
import sys
from threading import Barrier, Thread
from time import sleep


repo = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(repo / "ports" / "python"))
from ezpp import Profiler


def recurse(profiler, depth):
    with profiler.scope("recursive work"):
        if depth:
            recurse(profiler, depth - 1)
        else:
            sleep(0.001)


profiler = Profiler(call_tree=True)
with profiler.scope("boundary"):
    recurse(profiler, 2)
data = json.loads(profiler.snapshot_json())
assert data["schema_version"] == 1
assert next(site for site in data["sites"] if site["name"] == "recursive work")["recursive_calls"] == 2
tree = data["call_tree"]
root, parent, child, leaf = tree["nodes"]
assert [parent["parent_id"], child["parent_id"], leaf["parent_id"]] == [root["id"], parent["id"], child["id"]]
assert root["inclusive_ns"] == tree["captured_ns"]

summary = json.loads(subprocess.check_output(
    [sys.executable, str(repo / "tools" / "ezpp_hotspots.py"), "-", "--limit", "1"],
    input=json.dumps(data).encode("utf-8"),
))
hottest = max(tree["nodes"], key=lambda row: row["self_ns"])
assert len(summary["hotspots"]) == 1
hotspot = summary["hotspots"][0]
assert hotspot["self_ns"] == hottest["self_ns"] and hotspot["calls"] == hottest["calls"]
assert hotspot["parents"] == [row["name"] for row in tree["nodes"][:tree["nodes"].index(hottest)]]

with profiler.scope("old"):
    profiler.clear()
    recurse(profiler, 0)
assert [site["name"] for site in profiler.snapshot()["sites"]] == ["recursive work"]

profiler.clear()
barrier = Barrier(2, timeout=3)


def overlap():
    with profiler.scope("shared"):
        barrier.wait()
        sleep(0.001)


worker = Thread(target=overlap)
worker.start()
overlap()
worker.join()
data = profiler.snapshot()
assert data["sites"][0]["calls"] == 2
assert data["sites"][0]["active_calls"] == 0
assert data["sites"][0]["wall_ns"] < data["call_tree"]["captured_ns"]
