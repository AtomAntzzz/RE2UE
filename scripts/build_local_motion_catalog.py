"""Regroup the five installed catalogs using model labels, PFB18 resource tables and DLC provenance."""
import argparse
from collections import Counter, defaultdict
import copy
import json
from pathlib import Path
import re
import struct
import zipfile
import zlib

import zstandard


MOTION = {"mot", "motbank", "motlist", "motfsm2", "fsmv2", "fsm", "tmlfsm2"}
MANIFEST = Path(__file__).resolve().parents[1] / "docs/acceptance/2026-11-28-local-catalog-dlc.tsv"
COSTUMES = {"2109303": ("Casual", "休闲"), "2109304": ("Romantic", "浪漫"),
            "2109305": ("Hero", "英雄"), "2109306": ("Villain", "反派")}


def normalized(path):
    return path.replace("\\", "/").lower()


def resources(prefab):
    data = prefab.read_bytes()
    if data[:4] != b"PFB\0":
        raise ValueError(prefab)
    count = struct.unpack_from("<I", data, 8)[0]
    table = struct.unpack_from("<Q", data, 32)[0]
    result = set()
    for i in range(count):
        offset = struct.unpack_from("<Q", data, table + i * 8)[0]
        end = offset
        while data[end:end + 2] != b"\0\0":
            end += 2
            if end >= len(data):
                raise ValueError(f"Unterminated PFB resource in {prefab}")
        result.add(normalized(data[offset:end].decode("utf-16le")).removeprefix("@"))
    return result


def unique(candidates):
    return {key: next(iter(values)) for key, values in candidates.items() if len(values) == 1}


def check_localized_directories(rows):
    # The browser requires one translated label per directory, including parents.
    labels = {}
    for row in rows:
        if not row[8]:
            continue
        en, zh = row[2].split("/"), row[8].split("/")
        if len(en) != len(zh):
            raise ValueError(f"Directory depth differs for {row[0]}")
        for depth in range(1, len(en) + 1):
            folder, label = tuple(en[:depth]), tuple(zh[:depth])
            if labels.setdefault(folder, label) != label:
                raise ValueError(f"Conflicting Chinese names for {'/'.join(folder)}")


def actor_index(game, meshes, native):
    candidates = defaultdict(set)
    models = {}
    for path, row in meshes.items():
        if game == "RE4":
            m = re.match(r"([^/]+)/character/ch/(ch\w{2})/(ch\w{4})/", path)
            if m and row[2].startswith("Characters/"):
                for token in m.groups()[1:]:
                    candidates[m[1], token].add((row[2].split("/DLC/")[0], row[8].split("/DLC/")[0]))
        elif game == "DMC5":
            m = re.match(r"character/(?:player|enemy)/(pl\d{4}|em\d{4}(?:_\d{2})?)(?:_|/)", path)
            if m and "/" in row[2]:
                candidates[m[1]].add((row[2].split("/DLC/")[0].removesuffix("/Alternate Colors"),
                                       row[8].split("/DLC/")[0].removesuffix("/替换配色")))
        elif game == "DD2":
            m = re.fullmatch(r"character/ch/(ch\d{2}_\d{3})/\1(?:_00)?\.mesh", path)
            if m:
                models[path] = "Characters/" + m[1]
                candidates[m[1]].add(models[path])
        elif game == "MHWILDS":
            m = re.fullmatch(r"art/model/character/[^/]+/\d+/\d+/(ch\d+_\d+_\d+)\.mesh", path)
            if m and row[2].startswith("Monsters/") and not row[1].lower().endswith(".mesh"):
                models[path] = "/".join(row[2].split("/")[:2]) + "/" + row[1]
    if game == "DD2":
        for prefab in native.glob("appsystem/ch/ch*/prefab/ch*.pfb.18"):
            refs = resources(prefab)
            owners = {models[p] for p in refs & models.keys()}
            actor = re.match(r"ch\d{6}", prefab.name.lower())
            if actor and owners:
                candidates[actor[0]].update(owners)
                for p in refs:
                    if p.startswith("appsystem/ch/ch") and p.split(".")[-1] in MOTION:
                        candidates[p].update(owners)
    if game == "MHWILDS":
        for prefab in native.glob("gamedesign/enemy/_prefab/character/em*.pfb.18"):
            refs = resources(prefab)
            owners = {models[p] for p in refs & models.keys()}
            for p in refs:
                m = re.fullmatch(r"motion/enemy/(em\d+/\d+)/[^/]+\.motbank", p)
                if m and owners:
                    candidates[m[1]].update(owners)
    return unique(candidates), models


def prag_actor(token):
    return "Characters/" + {"ch0000": "Hugh", "ch0100": "Diana"}.get(token, token)


def motion_owner(game, p, owners, row):
    parts = p.split("/")
    if game == "DD2":
        if p in owners:
            return owners[p]
        if m := re.match(r"animation/ch/(ch\d+)/", p):
            actor = re.match(r"ch\d{2}_\d{3}", parts[-1])
            if actor and m[1] != "ch00" and actor[0].startswith(m[1] + "_") and actor[0] in owners:
                return owners[actor[0]]
            return "Characters/" + m[1]
        if m := re.search(r"/chara/(ch\d{6})(?:_|/)", p):
            return owners.get(m[1], "Characters/" + m[1])
        if m := re.match(r"appsystem/ch/(ch\d+|common)/", p):
            return "Characters/" + ("Shared" if m[1] == "common" else m[1])
    if game == "MHWILDS":
        if m := re.match(r"motion/enemy/(em\d+/\d+)/", p):
            return owners.get(m[1], "Monsters/" + m[1])
        if m := re.search(r"/chara/(em\d+)_(\d+)(?:_|/)", p):
            token = m[1] + "/" + m[2]
            return owners.get(token, "Monsters/" + token)
        if m := re.search(r"/chara/(npc[\w]+|pl[\w]+|ot[\w]+)/", p):
            return "Event Actors/" + m[1]
        if m := re.match(r"motion/npc/unique/([^/]+)/", p):
            return "NPC/" + m[1]
        if m := re.match(r"motion/npc/([^/]+)/", p):
            return "NPC/Shared/" + m[1]
        if p.startswith("motion/"):
            return {"otomo": "Palico", "player": "Player", "porter": "Seikret"}.get(parts[1], "Motion/" + parts[1])
        if p.startswith("gamedesign/mission/"):
            return "Missions/" + parts[2]
        if p.startswith("gamedesign/npc/"):
            return "NPC/Shared"
    if game == "PRAGMATA":
        if m := re.search(r"(?:character/(?:animation/)?ch/ch\d+/|/chara/)(ch\d{4})(?:_|/)", p):
            return owners.get(m[1], prag_actor(m[1]))
        if m := re.match(r"character/prefab/([^/]+)/", p):
            return "Characters/" + {"ch01000": "Hugh", "ch05000": "Diana"}.get(m[1], m[1])
    if game == "RE4":
        m = re.search(r"/(?:animation/ch/|chara/|appsystem/character/)(ch[a-z0-9]+)(?:_|/)", p)
        if m:
            token = m[1]
            # Some common motion-bank directories contain banks for multiple families.
            if "/animation/ch/" in p and (file_actor := re.match(r"(ch[a-z0-9]+)(?:_|[.])", parts[-1])):
                token = file_actor[1]
            category = owners.get((parts[0], token))
            if category and category[0] != "Characters/Other":
                return category
            return "Characters/Other/" + token, "角色/其他/" + token
    if game == "DMC5":
        m = re.search(r"(?:^|/)(?:animation/(?:player|enemy)|ai/enemy|mission/animation)/(pl\d{4}|em\d{4}(?:_\d{2})?)(?:_|/)", p)
        if not m and p.startswith("event/"):
            m = re.search(r"_(pl\d{4}|em\d{4}(?:_\d{2})?)(?:_|[.])", parts[-1])
        if m:
            token = m[1]
            return owners.get(token, ("Characters/" if token.startswith("pl") else "Enemies/") + token)
        if m := re.match(r"(?:leveldesign/mission/|event/)(mission\d+)/", p):
            return "Missions/" + m[1]
    if row[2] == "Props" or "/props/" in p or p.startswith("props/"):
        return "Props", "场景道具" if game == "RE4" else "Props"
    if row[2] and not row[2].endswith(" Files") and row[2] != "Characters/Other":
        return row[2], (row[8] or row[2]) if len(row) == 10 else row[2]
    if m := re.search(r"/(cs[a-z0-9]+|evc\d+|egm\d+)/", p):
        return "Events/" + m[1], "事件/" + m[1]
    if "gimmick" in p:
        return "Gimmicks", "机关"
    # Keep non-character files under the source subsystem that owns the motion.
    start = 1 if game == "RE4" else 0
    return "/".join(s for s in parts[start:start + 2] if "." not in s).title()


def build(game, source, target, native, previews):
    catalog = f"{game}/REAssetCatalog_{game}.tsv"
    packed = f"{game}/packedAssetCat_{game}.zst"
    info = f"{game}/GameInfo_{game}.json"
    with zipfile.ZipFile(source) as src:
        header, *lines = src.read(catalog).decode("utf-8-sig").splitlines()
        rows = [line.split("\t") for line in lines]
        meshes = {normalized(r[0]): r for r in rows if r[0].lower().endswith(".mesh")}
        owners, models = actor_index(game, meshes, native)
        dlc = {}
        versions = {}
        for line in MANIFEST.read_text(encoding="utf8").splitlines()[1:]:
            label, path, pak = line.split("\t")
            if label != game:
                continue
            if game in {"RE4", "PRAGMATA"}:
                path, version = path.rsplit(".", 1)
                versions[path] = version
            dlc[path] = pak
        costume_dirs = {}
        if game == "RE4":
            for p, pak in dlc.items():
                folder = p.rsplit("/", 2)[0]
                row = meshes[p]
                style, zh = COSTUMES[re.search(r"210930\d", pak)[0]]
                costume_dirs[folder] = (row[2].split("/DLC/")[0] + "/DLC/" + style,
                                        row[8].split("/DLC/")[0] + "/DLC/" + zh)
        if game == "MHWILDS":
            for p, row in meshes.items():
                style = re.match(r"(Guild Knight|Feudal Soldier|Wyverian Ears)\b", row[1], re.I)
                if style and row[2].startswith("Armors/"):
                    armor = row[2].split("/")
                    costume_dirs[p.rsplit("/", 1)[0]] = "/".join([*armor[:2], "DLC", style[1], armor[-1]])
        stats = Counter()
        extra = {}
        outfit_ids = defaultdict(set)
        if game == "PRAGMATA":
            existing = {(normalized(r[0]), *r[4:7]) for r in rows}
            for p, version in versions.items():
                if not (native / (p + "." + version)).is_file():
                    raise FileNotFoundError(p)
                if (p, "", "", version) not in existing:
                    rows.append([p, p.split("/")[-1], "", "", "", "", version])
                    stats["added " + p.split(".")[-1]] += 1
                if p.endswith(".mesh"):
                    name = f"{p.split('/')[-1]}-{zlib.crc32(p.encode())}.jp2"
                    extra[f"{game}/REAssetLibrary_{game}_thumbnails/{name}"] = (previews / name).read_bytes()
                if match := re.search(r"/(cosp[la]\d{4})/", p):
                    # The 91xx companions reuse parts from the corresponding 10xx outfit.
                    outfit = match[1].replace("cospa91", "cospa10")
                    outfit_ids[p].add(outfit)
                    for ref in resources(native / (p + "." + version)):
                        if ref in dlc and ref.endswith(".mesh"):
                            outfit_ids["/".join(ref.split("/")[:4])].add(outfit)
            for p in versions:
                if p.startswith("character/ch/") and p.endswith(".mesh"):
                    family, model = p.split("/")[2:4]
                    owners[model] = {"ch00": "Characters/Hugh", "ch01": "Characters/Diana"}[family]
        meta = json.loads(src.read(info))
        browse = set()
        for row in rows:
            p = normalized(row[0])
            ext = p.rsplit(".", 1)[-1]
            category = None
            parts = p.split("/")
            if game in {"RE4", "MHWILDS"} and (folder := "/".join(parts[:5 if game == "RE4" else 7])) in costume_dirs:
                category = costume_dirs[folder]
                stats["DLC " + ext] += 1
                if ext in {"mesh", "mdf2", "tex", "chain", "chain2", "pfb"}:
                    browse.add(ext)
            elif game == "DMC5" and (color := re.match(r"character/player/(pl\d{4})_c00_(nero|dante|nico|lady|trish|vergilpl|vergil|v)(?:_|/)", p)):
                color_name = color[2]
                base = owners.get(color[1])
                if not base:
                    base = owners[{"nero":"pl0000", "dante":"pl0100", "nico":"pl0400", "lady":"pl0500",
                                   "trish":"pl0600", "v":"pl0200", "vergil":"pl0300", "vergilpl":"pl0800"}[color_name]]
                if color_name in {"v", "vergil", "vergilpl"}:
                    category = base[0] + "/Alternate Colors", base[1] + "/替换配色"
                else:
                    label = "Alt Hero Colors" if color_name in {"nero", "dante"} else "Alt Heroine Colors"
                    category = base[0] + "/DLC/" + label, base[1] + "/DLC/替换配色"
                stats["alternate " + ext] += 1
            elif p in dlc and (p not in versions or row[6] == versions[p]):
                pak = dlc[p]
                if game == "PRAGMATA":
                    parent = ("Characters/Hugh" if p.startswith(("character/ch/ch00/", "character/prefab/ch01000/"))
                              else "Characters/Diana" if p.startswith("character/") else "Weapons")
                    pack = "Shelter Variety Pack" if "3859930" in pak else ("Neo Bushido" if parent.endswith("Hugh") else "Neo Kunoichi")
                    category = parent + "/DLC/" + pack
                    if pack == "Shelter Variety Pack":
                        outfits = outfit_ids.get(p) or outfit_ids.get("/".join(parts[:4]), set())
                        if len(outfits) == 1:
                            category += "/" + next(iter(outfits))
                else:
                    category = "DLC/" + re.search(r"\d{6,}", pak)[0]
                stats["DLC " + ext] += 1
                browse.add(ext)
            elif p in models:
                category = models[p]
            elif game == "PRAGMATA" and ext == "mesh" and (m := re.match(r"character/ch/ch\d+/(ch\d{4})/", p)):
                category = owners.get(m[1], prag_actor(m[1]))
            elif ext in MOTION:
                if row[2].endswith(("/Animations", "/State Machines")):
                    continue
                base = motion_owner(game, p, owners, row)
                if not base:
                    continue
                en, zh = base if isinstance(base, tuple) else (base, base)
                folder = "State Machines" if "fsm" in ext else "Animations"
                category = en + "/" + folder, zh + ("/状态机" if "fsm" in ext else "/动画")
                browse.add(ext)
                stats[ext] += 1
            if category:
                en, zh = category if isinstance(category, tuple) else (category, category)
                row[2] = en
                if len(row) == 10:
                    row[8] = zh
        if game in {"RE4", "DMC5"}:
            check_localized_directories(rows)
        meta["fileTypeWhiteList"].extend(sorted(browse - set(meta["fileTypeWhiteList"])))
        data = ("\n".join([header, *("\t".join(r) for r in rows)]) + "\n").encode()
        changes = {catalog: data, info: json.dumps(meta, indent=2).encode()}
        if packed in src.namelist():
            changes[packed] = zstandard.ZstdCompressor().compress(data)
        with zipfile.ZipFile(target, "w") as out:
            for item in src.infolist():
                out.writestr(copy.copy(item), changes[item.filename] if item.filename in changes else src.read(item))
            for name in extra.keys() - set(src.namelist()):
                out.writestr(name, extra[name])
    return dict(rows=len(rows), counters=stats, owner_keys=len(owners))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game", choices=["DD2", "DMC5", "MHWILDS", "PRAGMATA", "RE4"])
    for name in ("source", "target", "native"):
        parser.add_argument(name, type=Path)
    parser.add_argument("--previews", type=Path, help="PRAGMATA DLC mesh previews generated by RE2UE")
    args = parser.parse_args()
    if args.source.resolve() == args.target.resolve():
        parser.error("Use a separate output library")
    if args.game == "PRAGMATA" and not args.previews:
        parser.error("Supply --previews for PRAGMATA")
    print(json.dumps(build(args.game, args.source, args.target, args.native, args.previews)))
