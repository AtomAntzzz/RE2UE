"""Build the compact DD2 SCN layout table from an RSZ dump and a verified source corpus.

This records observed type/CRC pairs; it does not prove layout compatibility.
Run RE2UE.Survey.SceneReader against the same corpus before accepting the result.
"""
import argparse
import hashlib
import json
import struct
from collections import defaultdict
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("dump", type=Path)
parser.add_argument("source_root", type=Path)
parser.add_argument("output", type=Path)
parser.add_argument("--dmc5", action="store_true", help="Collect exact RSZ8 layouts from SCN19 and PFB16")
args = parser.parse_args()
raw = args.dump.read_bytes()
if args.dmc5 and hashlib.sha256(raw).hexdigest() != "0f3ac8676b3fb1ad8f06be0c7e92c568adc029490e199f29ab98449c9029f954":
    raise ValueError("Expected pinned REasy DMC5 dump")
schemas = json.loads(raw.decode("utf-8-sig"))
profiles = defaultdict(set)
patterns = ["*.scn.19", "*.pfb.16", "*.pfb.16.x64"] if args.dmc5 else ["*.scn.21"]
paths = sorted(path for pattern in patterns for path in args.source_root.rglob(pattern))
if not paths:
    raise ValueError("No matching scene sources found")
for path in paths:
    data = path.read_bytes()
    prefab = args.dmc5 and path.name.endswith((".pfb.16", ".pfb.16.x64"))
    if data[:4] != (b"PFB\0" if prefab else b"SCN\0"):
        raise ValueError(f"Invalid SCN: {path}")
    base = struct.unpack_from("<Q", data, 32 if prefab else 56)[0]
    count = struct.unpack_from("<I", data, base + 12)[0]
    table = base + struct.unpack_from("<Q", data, base + 24)[0]
    external = set()
    if args.dmc5:
        if data[base:base + 8] != b"RSZ\0\x08\0\0\0":
            raise ValueError(f"Expected RSZ8: {path}")
        external_table = base + struct.unpack_from("<Q", data, base + 40)[0]
        external_count = struct.unpack_from("<I", data, base + 16)[0]
        external = {struct.unpack_from("<I", data, external_table + i * 24)[0] for i in range(external_count)}
    for index in range(1, count):
        if index in external:
            continue
        kind, crc = struct.unpack_from("<II", data, table + index * 8)
        key = f"{kind:x}"
        if args.dmc5 and (key not in schemas or int(schemas[key]["crc"], 16) != crc):
            continue
        profiles[key].add(f"{crc:08x}")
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
print(f"{len(paths)} scene files, {len(profiles)} types; verify native reader survey before shipping")
