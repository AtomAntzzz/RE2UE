"""Merge the NSACloud RE9 catalog with the named winners of Steam build 23634047.

Inputs are the original upstream zip, one full natives/stm path per line,
and directories containing JP2 files produced by RE2UE.RenderThumbnailList.
The audit distinguishes unavailable catalog records from renderable models.
"""
import argparse
from collections import Counter, defaultdict
import copy
import hashlib
import json
from pathlib import Path
import re
import zipfile
import zlib

from PIL import Image
import zstandard


LABELS = dict(line.split("=", 1) for line in """Characters=角色
Grace=格蕾丝
Leon=里昂
Alyssa=艾莉莎
Emily=艾米莉
Sherry=雪莉
Harry=哈里
Victor=维克托
Nathan=内森
Zeno=泽诺
Other=其他
Civilians=平民
Male=男性
Female=女性
Hair=头发
Heads=头部
Hats=帽子
Glasses=眼镜
Clothes=衣服
Default=默认
Alternate=替换造型
Gibs=残肢
FBI=联邦调查局
Zombies (RC)=浣熊市丧尸
Soldiers=士兵
Bosses=首领
Mutated Victor=变异维克托
Mutated Emily=变异艾米莉
The Girl=女孩
Commander=指挥官
Chef=厨师
Chunk=大块头
Spider=蜘蛛
Tyrant=暴君
Animals=动物
Police=警察
RE4=生化危机4
Suit=西装
RPD=浣熊市警局
Film Noir=黑色电影
Apocalypse=末日
Dimitrescu=蒂米特雷斯库
Props=场景道具
VFX=特效
Stage Models=关卡模型
Items=物品
Key Items=关键物品
Held Objects=手持物品
Inspectable Objects=可调查物品
Healing Items=恢复道具
Weapons=武器
Attachments=配件
Pistols=手枪
Ammo=弹药
Melee=近战武器
Enemy=敌人
Knives=刀具
Shotguns=霰弹枪
SMGs=冲锋枪
Assualt Rifles=突击步枪
Sniper Rifles=狙击步枪
Special=特殊
Magazines=弹匣
Charms=挂件
Casings=弹壳
Throwables=投掷物
Lighting=灯光
Rendering=渲染
Development=开发
Animation=动画
State Machines=状态机
Cutscenes=过场
Environment=环境""".splitlines())
BROWSE = "mesh mdf2 tex motlist mot motbank motfsm2 fsmv2 chain chain2 strands scn pfb mov".split()
CAT = "RE9/REAssetCatalog_RE9.tsv"
PACKED = "RE9/packedAssetCat_RE9.zst"
INFO = "RE9/GameInfo_RE9.json"
PREFIX = "RE9/REAssetLibrary_RE9_thumbnails/"


def member(path):
    return PREFIX + f"{Path(path).name}-{zlib.crc32(path.encode())}.jp2"


def read_winners(file):
    names = set(file.read_text(encoding="utf-8-sig").splitlines())
    if len(names) != 182283:
        raise ValueError(f"Expected 182283 named winners, got {len(names)}")
    result = defaultdict(set)
    for name in names:
        rel = name.removeprefix("natives/stm/")
        if rel == name:
            raise ValueError(name)
        if rel.startswith("streaming/"):
            if "natives/stm/" + rel[10:] not in names:
                raise ValueError(f"Missing streaming base for {name}")
            continue
        path, version, platform, language = re.fullmatch(
            r"(.+\.[a-z0-9_]+)\.(\d+)(?:\.(stm|x64))?(?:\.([a-z0-9]+))?", rel
        ).groups()
        result[path, platform or "", language or ""].add(version)
    return result


def localize(row, owners):
    path, display, category = row[:3]
    ext = path.rsplit(".", 1)[1]
    if not category and ext == "mesh":
        category = {"environment": "Stage Models", "light": "Lighting", "re_engine_library": "VFX",
                    "systems": {"effect": "VFX", "develop": "Development"}.get(path.split("/")[1], "Rendering")}[path.split("/")[0]]
    if ext in {"motlist", "mot", "motbank", "fsmv2", "motfsm2"} and category.endswith(" Files"):
        group = "State Machines" if ext in {"fsmv2", "motfsm2"} else "Animation"
        match = re.match(r"animation/(?:ch|wp)/(?:ch|wp)\d+/((?:ch|wp)\d{4})(?:/|_)", path)
        ident = match[1] if match else None
        root = owners.get(ident, set())
        category = (next(iter(root)) + "/" if len(root) == 1 else "") + group
        if path.startswith("event/cutscene/"):
            category += "/Cutscenes"
    if ext == "strands":
        who = category.split("/")[-1]
        style = "Guide" if Path(path).stem.endswith("_guide") else "Hair"
        display = f"{who} {style} · {Path(path).stem}"
        row[1] = display
        category += "/Hair"
    row[2] = category
    parts = category.split("/")
    zh_category = "/".join(LABELS.get(p, p) for p in parts)
    zh = display
    for word in sorted(set(parts) & LABELS.keys(), key=len, reverse=True):
        zh = re.sub(r"\b" + re.escape(word) + r"\b", LABELS[word], zh)
    for en, cn in (("R Arm", "右臂"), ("L Arm", "左臂"), ("Torso", "躯干"), ("Head", "头部")):
        zh = zh.replace("(" + en + ")", "（" + cn + "）")
    if ext == "strands":
        zh = f"{LABELS[who]}{'导向曲线' if style == 'Guide' else '发型'} · {Path(path).stem}"
        zh_category = zh_category.rsplit("/", 1)[0] + "/毛发"
    aliases = [Path(path).name, display, zh, *parts, *zh_category.split("/")]
    row.extend([zh, zh_category, ";".join(dict.fromkeys(filter(None, aliases)))])


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for arg in ("upstream", "winners", "output", "audit"):
        parser.add_argument(arg, type=Path)
    parser.add_argument("--images", nargs="+", type=Path, required=True)
    parser.add_argument("--user-diff", type=Path, help="Apply edits exported from the versioned RE9 library.")
    args = parser.parse_args()
    winners = read_winners(args.winners)
    if args.upstream.stat().st_size != 342700647 or zlib.crc32(args.upstream.read_bytes()) != 2214959416:
        raise ValueError("Wrong upstream release")
    with zipfile.ZipFile(args.upstream) as src:
        meta = json.loads(src.read(INFO))
        header, *rows = [s.split("\t") for s in src.read(CAT).decode("utf-8-sig").splitlines()]
        owners = defaultdict(set)
        for path, _, cat, *_ in rows:
            m = re.fullmatch(r"character/(ch|wp)/\w+/(\d{4})/.+\.mesh", path)
            if m and cat.startswith(("Characters/", "Weapons/")):
                owners[m[1]+m[2]].add("/".join(cat.split("/")[:2]))
        upstream = {(r[0].lower(), r[4], r[5]): r for r in rows}
        if len(upstream) != len(rows):
            raise ValueError("Duplicate upstream identities")
        header += ["Version", "Display Name (zh-Hans)", "Category (zh-Hans)", "Aliases"]
        edits = {}
        if args.user_diff:
            with zipfile.ZipFile(args.user_diff) as diff:
                name, = diff.namelist()
                if not re.fullmatch(r"Diff_REAssetCatalog_RE9_\d{8}_\d{6}\.tsv", name):
                    raise ValueError(f"Unexpected RE9 diff member: {name}")
                diff_header, *edited = [s.split("\t") for s in diff.read(name).decode("utf-8-sig").splitlines()]
                # The native exporter uses standardized header labels for the first six columns.
                if len(diff_header) != 10 or diff_header[6:] != header[6:]:
                    raise ValueError("A localized, versioned diff is required")
                for row in edited:
                    if len(row) != 10:
                        raise ValueError("Invalid RE9 diff row")
                    identity = (row[0].lower(), *row[4:7])
                    if identity in edits:
                        raise ValueError(f"Duplicate edited identity: {identity}")
                    edits[identity] = row
        lines = [header]
        absent = []
        available_models = set()
        entries = {}
        for key in [*upstream, *sorted(winners.keys() - upstream.keys())]:
            path, platform, language = key
            ext = path.rsplit(".", 1)[1]
            versions = winners.get(key)
            if not versions:
                absent.append(key)
                versions = [meta["fileVersionDict"][ext.upper()+"_VERSION"]]
            elif ext == "mesh":
                available_models.add(path)
            row = upstream.get(key, [path, Path(path).name, ext.upper()+" Files", Path(path).name, platform, language])
            for version in sorted(versions):
                entry = [*row, version]
                localize(entry, owners)
                edited = edits.pop((*key, version), None)
                if edited:
                    entry[1:4] = edited[1:4]
                    entry[7:] = edited[7:]
                lines.append(entry)
            entries[member(path)] = path
        if edits:
            raise ValueError(f"Edited identities absent from this catalog: {list(edits)}")
        tsv = ("\n".join("\t".join(r) for r in lines)+"\n").encode()
        meta["fileTypeWhiteList"] = list(dict.fromkeys(meta["fileTypeWhiteList"] + BROWSE))
        changes = {CAT: tsv, PACKED: zstandard.ZstdCompressor().compress(tsv), INFO: json.dumps(meta,indent=2).encode()}
        originals = {n: hashlib.sha256(src.read(n)).hexdigest() for n in src.namelist() if n.lower().endswith(".jp2")}
        added = {}
        for directory in args.images:
            for file in directory.glob("*.jp2"):
                name = PREFIX + file.name
                if name in originals:
                    continue
                if name not in entries or name in added:
                    raise ValueError(file)
                with Image.open(file) as im:
                    if im.size != (256, 256) or im.mode != "RGBA" or not im.getchannel("A").getbbox():
                        raise ValueError(f"Invalid preview {file}")
                added[name] = file
        missing = sorted(p for p in available_models if member(p) not in originals and member(p) not in added)
        if missing:
            raise ValueError(f"{len(missing)} sourced models still missing previews: {missing}")
        with zipfile.ZipFile(args.output, "x") as out:
            for item in src.infolist():
                out.writestr(copy.copy(item), changes[item.filename] if item.filename in changes else src.read(item))
            for name, file in sorted(added.items()):
                out.write(file, name, zipfile.ZIP_DEFLATED)
    with zipfile.ZipFile(args.output) as out:
        if out.testzip() or zstandard.ZstdDecompressor().decompress(out.read(PACKED)) != out.read(CAT):
            raise ValueError("Catalog verification failed")
        for name, digest in originals.items():
            if hashlib.sha256(out.read(name)).hexdigest() != digest:
                raise ValueError(name)
        all_models = {r[0].lower() for r in lines[1:] if r[0].lower().endswith(".mesh")}
        members = set(out.namelist())
        absent_images = sorted(p for p in all_models if member(p) not in members)
    audit = dict(rows=len(lines)-1, models=len(all_models), sourced_models=len(available_models),
                 upstream_images=len(originals), added=Counter(entries[n].rsplit(".",1)[1] for n in added),
                 missing_images=absent_images, unsourced=absent, sha256=hashlib.sha256(args.output.read_bytes()).hexdigest())
    args.audit.write_text(json.dumps(audit, ensure_ascii=False, indent=2), encoding="utf8")


if __name__ == "__main__":
    main()
