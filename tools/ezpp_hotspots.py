"""Print ranked hotspots from an ezpp JSON snapshot."""

import argparse
from heapq import nlargest
import json
from operator import itemgetter
from pathlib import Path
import sys


def summarize(snapshot, limit=3):
    if not isinstance(snapshot, dict) or type(snapshot.get("schema_version")) is not int or snapshot["schema_version"] != 1:
        raise ValueError("Expected ezpp schema version 1")
    if limit < 1:
        raise ValueError("Limit must be positive")
    sites = snapshot["sites"]
    tree = snapshot["call_tree"]
    traced = tree["enabled"]
    rows = tree["nodes"] if traced else sites
    metric = "self_ns" if traced else "wall_ns"
    nodes = {row["id"]: row for row in rows} if traced else {}
    if traced and (len(nodes) != len(rows) or 0 in nodes):
        raise ValueError("Invalid call-tree node IDs")

    hotspots = []
    # ponytail: rank paths independently. Use the full snapshot to aggregate a site across paths.
    for row in nlargest(limit, rows, key=itemgetter(metric)):
        hotspot = {key: row[key] for key in ("name", metric, "calls")}
        hotspot["location"] = f"{row['file']}:{row['line']}"
        if traced:
            parents = []
            parent = row["parent_id"]
            seen = {row["id"]}
            while parent:
                if parent in seen or parent not in nodes:
                    raise ValueError("Invalid call-tree parent chain")
                seen.add(parent)
                node = nodes[parent]
                parents.append(node["name"])
                parent = node["parent_id"]
            hotspot["parents"] = parents[::-1]
            hotspot["inclusive_ns"] = row["inclusive_ns"]
            if row.get("hint") and not tree["dropped_calls"]:
                hotspot["hint"] = row["hint"]
        elif row["recursive_calls"]:
            hotspot["recursive_calls"] = row["recursive_calls"]
        hotspots.append(hotspot)

    result = {"elapsed_ns": snapshot["elapsed_ns"],
              "active_calls": sum(row["active_calls"] for row in sites),
              "dropped_calls": tree["dropped_calls"], "hotspots": hotspots}
    if traced:
        result["captured_ns"] = tree["captured_ns"]
    return result


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", help="Snapshot path or - for stdin")
    parser.add_argument("--limit", type=int, default=3)
    args = parser.parse_args()
    try:
        raw = sys.stdin.buffer.read() if args.input == "-" else Path(args.input).read_bytes()
        result = summarize(json.loads(raw), args.limit)
    except (OSError, KeyError, TypeError, ValueError) as exc:
        parser.exit(1, f"{exc}\n")
    sys.stdout.buffer.write((json.dumps(result, ensure_ascii=False, separators=(",", ":")) + "\n").encode("utf-8"))
