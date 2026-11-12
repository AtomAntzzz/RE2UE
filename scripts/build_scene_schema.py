"""Build the compact DD2 SCN layout table from an RSZ dump and a verified source corpus.

This records observed type/CRC pairs; it does not prove layout compatibility.
Run RE2UE.Survey.SceneReader against the same corpus before accepting the result.
"""
import argparse
import json
import struct
from collections import defaultdict
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("dump", type=Path)
parser.add_argument("source_root", type=Path)
parser.add_argument("output", type=Path)
args = parser.parse_args()
schemas = json.loads(args.dump.read_text(encoding="utf-8-sig"))
profiles = defaultdict(set)
paths = sorted(args.source_root.rglob("*.scn.21"))
if not paths:
    raise ValueError("No SCN21 sources found")
for path in paths:
    data = path.read_bytes()
    if data[:4] != b"SCN\0":
        raise ValueError(f"Invalid SCN: {path}")
    base = struct.unpack_from("<Q", data, 56)[0]
    count = struct.unpack_from("<I", data, base + 12)[0]
    table = base + struct.unpack_from("<Q", data, base + 24)[0]
    for index in range(1, count):
        kind, crc = struct.unpack_from("<II", data, table + index * 8)
        profiles[f"{kind:x}"].add(f"{crc:08x}")
result = {}
for key in sorted(profiles):
    source = schemas[key]
    result[key] = {
        "name": source["name"],
        "crcs": sorted(profiles[key]),
        "fields": [[field["size"], field["align"], int(field["array"]),
                    int(field["type"] in ("String", "Resource"))] for field in source["fields"]],
    }
args.output.parent.mkdir(parents=True, exist_ok=True)
args.output.write_text(json.dumps(result, separators=(",", ":")), encoding="utf-8")
print(f"{len(paths)} SCNs, {len(profiles)} types; verify native reader survey before shipping")
