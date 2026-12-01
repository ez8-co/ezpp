"""Convert an ezpp JSON snapshot to a gzip-compressed Go pprof profile."""

import argparse
import gzip
import json
from pathlib import Path


def varint(value):
    if type(value) is not int or not 0 <= value <= (1 << 63) - 1:
        raise ValueError("Invalid profile integer")
    result = bytearray()
    while value >= 128:
        result.append((value & 127) | 128)
        value >>= 7
    result.append(value)
    return result


def integer(field, value):
    return varint(field << 3) + varint(value)


def message(field, value):
    return varint((field << 3) | 2) + varint(len(value)) + value


def convert(snapshot):
    if not isinstance(snapshot, dict) or snapshot.get("schema_version") != 1:
        raise ValueError("Expected ezpp schema version 1")

    strings = {"": 0}

    def intern(text):
        return strings.setdefault(text, len(strings))

    weight = intern("wall")
    unit = intern("nanoseconds")
    # Fields follow google/pprof's profile.proto. Paths are leaf first.
    profile = bytearray(message(1, integer(1, weight) + integer(2, unit)))
    paths = {0: ()}
    sites = set()
    for row in snapshot["call_tree"]["nodes"]:
        node_id, parent_id, site_id = row["id"], row["parent_id"], row["site_id"]
        if node_id <= 0 or node_id in paths or parent_id not in paths or len(paths[parent_id]) >= 128 or site_id <= 0:
            raise ValueError("Invalid call path")
        path = (site_id,) + paths[parent_id]
        paths[node_id] = path
        if site_id not in sites:
            sites.add(site_id)
            name = intern(row["name"])
            file = intern(row["file"])
            line = row["line"]
            source = integer(1, site_id) + integer(2, line)
            profile.extend(message(4, integer(1, site_id) + message(4, source)))
            function = integer(1, site_id) + integer(2, name) + integer(4, file) + integer(5, line)
            profile.extend(message(5, function))
        self_ns = row["self_ns"]
        if self_ns:
            locations = b"".join(varint(site) for site in path)
            profile.extend(message(2, message(1, locations) + message(2, varint(self_ns))))

    for text in strings:
        profile.extend(message(6, text.encode("utf-8")))
    profile.extend(integer(10, snapshot["elapsed_ns"]) + integer(14, weight))
    return gzip.compress(profile, mtime=0)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        result = convert(json.loads(args.input.read_text(encoding="utf-8")))
        args.output.write_bytes(result)
    except (OSError, KeyError, TypeError, ValueError) as exc:
        parser.exit(1, f"{exc}\n")
