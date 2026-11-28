"""Build the compact scene and prefab layout table from an RSZ dump and a verified source corpus.

This records observed type/CRC pairs; it does not prove layout compatibility.
Run RE2UE.Survey.SceneReader against the same corpus before accepting the result.
"""
import argparse
import hashlib
import json
import struct
import subprocess
from collections import defaultdict
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("dump", type=Path)
parser.add_argument("source_root", type=Path)
parser.add_argument("output", type=Path)
games = parser.add_mutually_exclusive_group()
games.add_argument("--re4", action="store_true", help="Collect exact RSZ16 layouts from SCN20 and PFB17")
games.add_argument("--dmc5", action="store_true", help="Collect exact RSZ8 layouts from SCN19 and PFB16")
parser.add_argument("--re4-history", type=Path, help="Local alphazolam/RE_RSZ checkout with the pinned RE4 revisions")
args = parser.parse_args()
raw = args.dump.read_bytes()
if args.dmc5 and hashlib.sha256(raw).hexdigest() != "0f3ac8676b3fb1ad8f06be0c7e92c568adc029490e199f29ab98449c9029f954":
    raise ValueError("Expected pinned REasy DMC5 dump")
if args.re4 and hashlib.sha256(raw).hexdigest() != "5f841b5eddf9c7f5767a0971cc5fe5f46b1f0b1fec73c691c17ddb4533e15792":
    raise ValueError("Expected pinned REasy RE4 dump")
schemas = json.loads(raw.decode("utf-8-sig"))
profiles = defaultdict(set)
missing = set()
patterns = ["*.scn.19", "*.pfb.16", "*.pfb.16.x64"] if args.dmc5 else ["*.scn.21"]
if args.re4:
    patterns = ["*.scn.20", "*.scn.20.x64", "*.pfb.17", "*.pfb.17.x64", "*.pfb.17.stm"]
paths = sorted(path for pattern in patterns for path in args.source_root.rglob(pattern))
if not paths:
    raise ValueError("No matching scene sources found")
for path in paths:
    data = path.read_bytes()
    prefab = path.name.endswith((".pfb.16", ".pfb.16.x64", ".pfb.17", ".pfb.17.x64", ".pfb.17.stm"))
    if data[:4] != (b"PFB\0" if prefab else b"SCN\0"):
        raise ValueError(f"Invalid SCN: {path}")
    base = struct.unpack_from("<Q", data, (32 if args.dmc5 else 48) if prefab else 56)[0]
    count = struct.unpack_from("<I", data, base + 12)[0]
    table = base + struct.unpack_from("<Q", data, base + 24)[0]
    external = set()
    if args.dmc5 or args.re4:
        expected_version = 8 if args.dmc5 else 16
        if struct.unpack_from("<4sI", data, base) != (b"RSZ\0", expected_version):
            raise ValueError(f"Expected RSZ{expected_version}: {path}")
        external_table = base + struct.unpack_from("<Q", data, base + 40)[0]
        external_count = struct.unpack_from("<I", data, base + 16)[0]
        external = {struct.unpack_from("<I", data, external_table + i * (24 if args.dmc5 else 16))[0] for i in range(external_count)}
    for index in range(1, count):
        if index in external:
            continue
        kind, crc = struct.unpack_from("<II", data, table + index * 8)
        key = f"{kind:x}"
        if (args.dmc5 or args.re4) and (key not in schemas or int(schemas[key]["crc"], 16) != crc):
            if args.re4:
                missing.add((key, crc))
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
if args.re4_history:
    for rev in ["56f45a82001a05d6fc9f6c2dc2b97f00a64acf6e", "33a5bdede5e050a5e66cbf33f90e4126161475bf",
                "208fbcf031ff48ff54fbe3d87aef075e1af575cc"]:
        raw = subprocess.check_output(["git", "-C", str(args.re4_history), "show", rev + ":rszre4.json"])
        layouts = json.loads(raw.decode("utf-8-sig"))
        for key, crc in sorted(missing):
            source = layouts.get(key)
            if source and int(source["crc"], 16) == crc:
                result[f"{key}-{crc:08x}"] = {
                    "name": source["name"], "crcs": [f"{crc:08x}"], "preserveBytes": True,
                    "fields": [[f["size"], f["align"], int(f["array"]), int(f["type"] in ("String", "Resource"))]
                               for f in source["fields"]],
                }
                missing.remove((key, crc))
    if missing:
        raise ValueError(f"No exact RE4 definition for {sorted(missing)}")
args.output.parent.mkdir(parents=True, exist_ok=True)
args.output.write_text(json.dumps(result, separators=(",", ":")), encoding="utf-8")
print(f"{len(paths)} scene files, {len(profiles)} types; verify native reader survey before shipping")
