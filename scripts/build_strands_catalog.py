"""Update a RE4 or PRAGMATA catalog with character names and RE2UE-rendered STRANDS previews."""
import argparse
import copy
import json
from pathlib import Path
import zipfile
import zlib

import zstandard

from build_local_motion_catalog import check_localized_directories


def build(source, target, previews):
    if source.resolve() == target.resolve():
        raise ValueError("Build to a separate package before replacing the installed library")
    game = source.stem
    if game not in ("RE4", "PRAGMATA"):
        raise ValueError(f"No STRANDS vocabulary for {game}")
    catalog = f"{game}/REAssetCatalog_{game}.tsv"
    packed = f"{game}/packedAssetCat_{game}.zst"
    info = f"{game}/GameInfo_{game}.json"
    with zipfile.ZipFile(source) as src:
        header, *lines = src.read(catalog).decode("utf-8-sig").splitlines()
        rows = [line.split("\t") for line in lines]
        if len(header.split("\t")) == 7:
            header += "\tDisplay Name (zh-Hans)\tCategory (zh-Hans)\tAliases"
            for row in rows:
                row.extend(["", "", ""])
        categories = {r[2]: r[8] for r in rows if r[0].lower().endswith(".mesh") and r[8]}
        changes = {}
        updated = []
        for row in rows:
            path = Path(row[0].lower())
            if path.suffix != ".strands":
                continue
            stem = path.stem.removesuffix("_strand")
            category = row[2].removesuffix("/Hair")
            if game == "RE4":
                # The RE4 catalog already assigns all strands to their character / DLC.
                zh_category = categories[category]
            else:
                family, variant = path.parts[2:4]
                # All four ch01 bindings name Diana's ch0100 head. The two ch09
                # bindings name their respective ch0900 / ch0950 head mesh.
                if family == "ch01":
                    category, zh_category = "Characters/Diana", "角色/戴安娜"
                elif family == "ch09":
                    category, zh_category = "Characters/" + variant, "角色/" + variant
                else:
                    raise ValueError(f"Unknown character for {path}")
            label, zh = category.split("/")[1], zh_category.split("/")[1]
            row[1], row[7] = f"{label} Hair · {stem}", f"{zh}毛发 · {stem}"
            row[2], row[8] = category + "/Hair", zh_category + "/毛发"
            row[9] = ";".join(dict.fromkeys([path.name, label, zh, stem]))
            name = f"{path.name}-{zlib.crc32(path.as_posix().encode())}.jp2"
            member = f"{game}/REAssetLibrary_{game}_thumbnails/{name}"
            changes[member] = (previews / name).read_bytes()
            updated.append((row[0], row[1], row[7], row[2], row[8], member))
        check_localized_directories(rows)
        if not updated:
            raise ValueError(f"No strands in {source}")
        data = ("\n".join([header, *("\t".join(row) for row in rows)]) + "\n").encode()
        changes[catalog] = data
        meta = json.loads(src.read(info))
        if meta["fileTypeWhiteList"] and "strands" not in meta["fileTypeWhiteList"]:
            meta["fileTypeWhiteList"].append("strands")
        changes[info] = json.dumps(meta, ensure_ascii=False, indent=2).encode()
        if packed in src.namelist():
            changes[packed] = zstandard.ZstdCompressor().compress(data)
        with zipfile.ZipFile(target, "w") as out:
            out.comment = src.comment
            for item in src.infolist():
                payload = changes.pop(item.filename) if item.filename in changes else src.read(item)
                out.writestr(copy.copy(item), payload)
            for name, payload in changes.items():
                out.writestr(name, payload)
    return updated


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("source", "target", "previews"):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    print(json.dumps(build(args.source, args.target, args.previews), ensure_ascii=False, indent=2))
