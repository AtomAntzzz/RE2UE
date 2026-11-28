"""Build the ONIMUSHA 24769601 local catalog from its bilingual library and verified sources."""
import argparse
from collections import Counter
import copy
import json
from pathlib import Path
import re
import zipfile


EVIDENCE = Path(__file__).resolve().parents[1] / "docs/acceptance/evidence"
VERSIONS = {"mesh": "260209350", "mdf2": "51", "tex": "251111100"}
COSTUMES = {
    "3935770": ("Izumo no Okuni", "出云阿国", "Flower Dance", "华之舞"),
    "3935780": ("Izumo no Okuni", "出云阿国", "Goldfish Dance", "金鱼之舞"),
    "3935790": ("Izumo no Okuni", "出云阿国", "Oni Dance", "鬼之舞"),
    "3935820": ("Shizuka", "静御前", "Bird Call", "啼鸣"),
    "3935830": ("Shizuka", "静御前", "Snow Camellia", "雪椿"),
    "3935840": ("Shizuka", "静御前", "Elegance", "优美"),
}
GAUNTLET = ("Characters/Miyamoto Musashi/Oni Gauntlet", "Characters/宫本武藏/鬼之笼手")


def character_categories(models):
    owners = {"pl": ("Characters/Miyamoto Musashi", "Characters/宫本武藏")}
    for model in models:
        category = model["enCategory"], model["zhCategory"]
        stem = Path(model["path"]).stem
        if stem in ("ch002_00_00", "ch003_00_00", "ch004_00_00"):
            owners["npc" + stem[2:8]] = category
        for evidence in model["evidence"]:
            for actor in re.findall(r"/(em\d+_\d+)_archive\.pfb", evidence):
                if owners.setdefault(actor, category) != category:
                    raise ValueError(f"Conflicting owners for {actor}")
    return owners


def motion_category(path, owners, equipment):
    parts = path.split("/")
    ext = path.rsplit(".", 1)[1]
    if ext in ("fsmv2", "tmlfsm2"):
        if parts[:2] == ["gamedesign", "story"]:
            group = "Story", "剧情"
            key = parts[3]
        elif parts[:3] == ["gamedesign", "event", "cutscene"]:
            group = "Cutscenes", "过场"
            key = parts[4]
        elif parts[:2] == ["gamedesign", "environment"]:
            group = "Environment", "环境"
            key = parts[2]
        else:
            return
        return f"State Machines/{group[0]}/{key}", f"状态机/{group[1]}/{key}"
    if ext not in ("mot", "motlist", "motbank"):
        return
    if parts[:2] == ["motion", "gimmick"]:
        model = Path(path).stem
        if model in equipment:
            en, zh = equipment[model]
            return en + "/Animations", zh + "/动画"
        return
    if parts[:2] == ["motion", "player"]:
        actor = "pl"
    elif parts[:2] == ["motion", "enemy"] and parts[3].isdigit():
        actor = parts[2] + "_" + parts[3]
    elif parts[:2] == ["motion", "enemy"] and parts[3] == "face":
        match = re.match(r"(em\d{3}_\d{2})(?:_|\.)", parts[-1])
        if not match or match[1].split("_")[0] != parts[2]:
            return
        actor = match[1]
    elif parts[:3] == ["gamedesign", "event", "cutscene"]:
        if "chara" in parts:
            actor = parts[parts.index("chara") + 1]
        elif "egc" in parts:
            actor = parts[parts.index("egc") + 1].removesuffix("_subunit")
        else:
            return
    elif parts[:3] == ["motion", "talk", "oneoff"]:
        actor = parts[4]
    elif parts[:3] == ["motion", "npc", "unique"]:
        actor = parts[3]
    elif parts[:2] == ["motion", "acting"]:
        actor = parts[3]
    elif parts[:2] == ["motion", "talk"]:
        actor = parts[2]
    else:
        return
    if actor in ("pl", "pl000_00"):
        category = owners["pl"]
    else:
        match = re.fullmatch(r"((npc|em)\d{3}_\d{2})(?:_\d+)*", actor)
        if not match:
            return
        key, family = match.groups()
        group = "Characters" if family == "npc" else "Enemies"
        category = owners.get(key, (f"{group}/{key}", f"{group}/{key}"))
    return category[0] + "/Animations", category[1] + "/动画"


def build(source, target, native):
    if source.resolve() == target.resolve():
        raise ValueError("Choose a separate output package")
    models = json.loads((EVIDENCE / "2026-11-26-onimusha-formal-names.json").read_bytes())
    owners = character_categories(models)
    gauntlets = {r["path"] for r in models if r["enCategory"] == GAUNTLET[0].rsplit("/", 1)[0] and "Gauntlet" in r["enName"]}
    equipment = {
        Path(r["path"]).stem: (r["enCategory"], r["zhCategory"])
        for r in models if r["enCategory"].startswith(("Characters/", "Weapons/"))
    }
    for path in gauntlets:
        equipment[Path(path).stem] = GAUNTLET
    equipment["ch001_32_60"] = GAUNTLET[0] + "/DLC/Crimson Lotus", GAUNTLET[1] + "/DLC/红莲"
    catalog = "ONIMUSHA/REAssetCatalog_ONIMUSHA.tsv"
    sources = dict(line.split("\t") for line in (EVIDENCE / "2026-11-28-onimusha-costume-sources.tsv").read_text(encoding="utf8").splitlines()[1:])
    with zipfile.ZipFile(source) as original:
        header, *lines = original.read(catalog).decode("utf8").splitlines()
        rows = [line.split("\t") for line in lines]
        keys = {(r[0], r[4], r[5], r[6]) for r in rows}
        stats = Counter()
        for path in sorted(sources):
            ext = path.rsplit(".", 1)[1]
            version = VERSIONS[ext]
            if not (native / (path + "." + version)).is_file():
                raise FileNotFoundError(path)
            if (path, "", "", version) not in keys:
                rows.append([path, Path(path).name, ext.upper()+" Files", "", "", "", version, "", "", ""])
                stats["added " + ext] += 1
        for row in rows:
            path = row[0]
            pak = sources.get(path, "")
            dlc = re.fullmatch(r"re_dlc_stm_(\d+)\.pak", pak)
            aliases = []
            if dlc and dlc[1] in COSTUMES:
                en, zh, outfit, skin = COSTUMES[dlc[1]]
                category = f"Characters/{en}/DLC/{outfit}", f"Characters/{zh}/DLC/{skin}"
                aliases = [en, zh, outfit, skin]
            elif (dlc and dlc[1] == "3935760") or path in gauntlets:
                category = GAUNTLET
                if dlc:
                    category = category[0]+"/DLC/Crimson Lotus", category[1]+"/DLC/红莲"
                aliases = ["Oni Gauntlet", "鬼之龙手", "鬼之笼手"]
            else:
                category = motion_category(path, owners, equipment)
                if category and category[0].endswith("/Animations"):
                    aliases.extend([category[0].split("/")[1], category[1].split("/")[1]])
            if category:
                row[2], row[8] = category
                if category[0].startswith(GAUNTLET[0]):
                    aliases.extend(["鬼之笼手", "鬼之龙手"])
                stats[path.rsplit(".", 1)[1]] += 1
            if row[2].startswith("Characters/Shizuka"):
                aliases.extend(["Oni Lady", "鬼之佳人", "静御前"])
            if aliases:
                row[9] = ";".join(dict.fromkeys(filter(None, row[9].split(";") + aliases)))
        with zipfile.ZipFile(target, "w") as output:
            for member in original.infolist():
                data = original.read(member)
                if member.filename == catalog:
                    data = (header + "\n" + "".join("\t".join(r) + "\n" for r in rows)).encode("utf8")
                output.writestr(copy.copy(member), data)
    print(len(rows), dict(stats))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("source", "target", "native"):
        parser.add_argument(arg, type=Path)
    args = parser.parse_args()
    build(args.source, args.target, args.native)
