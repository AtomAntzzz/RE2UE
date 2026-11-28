"""Localize a versioned RE4 catalog and add separately verified JP2 files."""
import argparse
import collections
import copy
import hashlib
import json
from pathlib import Path
import zipfile
import zlib

import zstandard


# The English labels come from the NSACloud model categories. Chinese labels are search/display translations.
CATEGORIES = {
    "Accessories":"饰品", "Characters":"角色", "Ada":"艾达", "Ashley":"阿什莉", "Hunk":"汉克",
    "Hunnigan":"哈妮根", "Krauser":"克劳萨", "Leon":"里昂", "Luis":"路易斯", "Mendez":"门德斯",
    "Merchant":"商人", "Mike":"迈克", "Other":"其他", "Police":"警察", "Sadler":"萨德勒",
    "Salazar":"萨拉扎", "Verdugo":"刽子手", "Wesker":"威斯克", "Items":"物品",
    "Ammo":"弹药", "Crafting Items":"合成材料", "Healing Items":"恢复道具", "Key Items":"关键物品",
    "Treasure":"珍宝", "Combinable":"可组合", "Single":"独立", "Unlocks":"解锁物品",
    "Props":"场景道具", "Stage Models":"关卡模型", "Weapons":"武器", "Attachments":"配件",
    "DLC":"追加内容", "Enemy":"敌人", "Knives":"刀具", "Magnums":"马格南手枪",
    "Pistols":"手枪", "Rifles":"步枪", "SMGs":"冲锋枪", "SW DLC":"逆命殊途追加内容",
    "Shotguns":"霰弹枪", "Special":"特殊", "Throwables":"投掷物",
    "Post Processing":"后期处理", "Lighting":"光照", "Effects":"特效", "Interface":"界面",
    "Environment":"环境", "Proxies":"代理模型", "Development":"开发", "Tests":"测试",
    "Rendering":"渲染",
}
WEAPONS = {
    "SG-09 R":"SG-09 R", "Punisher":"惩罚者", "Red9":"红九", "Blacktail":"黑尾", "Matilda":"玛蒂尔达",
    "W-870":"W-870", "Riot Gun":"防暴枪", "Striker":"打击者", "TMP":"TMP", "Chicago Sweeper":"芝加哥清道夫",
    "LE 5":"LE 5", "SR M1903":"SR M1903", "Stingray":"刺鳐", "CQBR Assault Rifle":"CQBR 突击步枪",
    "Biosensor Scope":"生物传感瞄准镜", "Broken Butterfly":"折翼蝴蝶", "Killer7":"Killer7", "Handcannon":"手炮",
    "Bolt Thrower":"弩枪", "Bolt Thrower (Variant)":"弩枪（变体）", "Flamethrower":"火焰喷射器",
    "Rocket Launcher":"火箭发射器", "Rocket Launcher (Special)":"特殊火箭发射器", "Combat Knife":"战斗匕首",
    "Fighting Knife":"格斗匕首", "Kitchen Knife":"菜刀", "Boot Knife":"靴刀", "Primal Knife":"原始之刃",
    "Hand Grenade":"手榴弹", "Heavy Grenade":"重型手榴弹", "Flash Grenade":"闪光手榴弹",
    "Chicken Egg":"鸡蛋", "Brown Chicken Egg":"褐壳鸡蛋", "Gold Chicken Egg":"金壳鸡蛋",
    "Sentinel Nine":"哨兵九号", "Scope":"瞄准镜", "Red9 Stock":"红九枪托", "High-power Scope":"高倍瞄准镜",
    "TMP Stock":"TMP 枪托", "Laser Sight":"激光瞄准器", "Matilda Stock":"玛蒂尔达枪托",
}
SOURCE_CATEGORIES = {
    "postprocess/light":"Post Processing/Lighting", "postprocess/other":"Post Processing",
    "environment/proxy":"Environment/Proxies", "appsystem/ui":"Interface",
    "appsystem/rendering":"Rendering", "ui":"Interface", "vfx":"Effects", "vfx_library":"Effects",
    "effect":"Effects", "test":"Development/Tests", "develop":"Development", "rendering":"Rendering",
}


def model_labels(path, display, category):
    if not category or category == "STMESH Files":
        parts = path.split("/")[1:]
        category = SOURCE_CATEGORIES.get("/".join(parts[:2])) or SOURCE_CATEGORIES[parts[0]]
    components = category.split("/")
    local = "/".join(CATEGORIES[part] for part in components)
    source_name = path.rsplit("/", 1)[-1]
    aliases = [source_name, display]
    zh = display
    if components[0] == "Characters" and components[1] != "Other":
        who = components[1]
        aliases += [who, CATEGORIES[who]]
        zh = f"{CATEGORIES[who]} · {display}"
    if components[0] == "Weapons" and display in WEAPONS:
        zh = WEAPONS[display]
        aliases += [zh, components[-1], CATEGORIES[components[-1]]]
    return category, zh, local, ";".join(dict.fromkeys(aliases))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for key in ("versioned_library", "images", "output", "audit"):
        parser.add_argument(key, type=Path)
    parser.add_argument("--media-images", type=Path, help="Verified scene, motion and movie previews from the same build.")
    args = parser.parse_args()
    catalog = "RE4/REAssetCatalog_RE4.tsv"
    packed = "RE4/packedAssetCat_RE4.zst"
    info = "RE4/GameInfo_RE4.json"
    with zipfile.ZipFile(args.versioned_library) as original:
        members = set(original.namelist())
        rows = [v.split("\t") for v in original.read(catalog).decode("utf-8-sig").splitlines()]
        assert rows[0][-1] == "Version" and len(rows[0]) == 7
        rows[0].extend(["Display Name (zh-Hans)", "Category (zh-Hans)", "Aliases"])
        models = set()
        categories = collections.Counter()
        characters = named_weapons = 0
        for row in rows[1:]:
            assert len(row) == 7
            path = row[0].lower()
            if path.endswith((".mesh", ".stmesh")):
                models.add(path)
                category, zh, local, aliases = model_labels(path, row[1], row[2])
                row[2] = category
                row.extend([zh, local, aliases])
                categories[category] += 1
                characters += category.startswith("Characters/") and category != "Characters/Other"
                named_weapons += category.startswith("Weapons/") and row[1] in WEAPONS
            else:
                row.extend(["", "", ""])
        meta = json.loads(original.read(info))
        browse_types = ["mot", "fsmv2"]
        if args.media_images:
            browse_types.append("mov")
        meta["fileTypeWhiteList"] = list(dict.fromkeys([*meta["fileTypeWhiteList"], *browse_types]))
        data = ("\n".join("\t".join(row) for row in rows) + "\n").encode()
        changes = {catalog:data, packed:zstandard.ZstdCompressor().compress(data), info:json.dumps(meta, indent=2).encode()}
        prefix = "RE4/REAssetLibrary_RE4_thumbnails/"
        assert any(m.startswith(prefix) for m in members)
        expected = {f"{p.rsplit('/',1)[-1]}-{zlib.crc32(p.encode())}.jp2":p for p in models}
        previews = sorted(args.images.glob("*.jp2"))
        media = []
        if args.media_images:
            paths = {row[0].lower() for row in rows[1:] if row[0].lower().endswith((".mov", ".scn", ".motbank", ".motlist"))}
            names = {f"{p.rsplit('/',1)[-1]}-{zlib.crc32(p.encode())}.jp2" for p in paths}
            for image in sorted(args.media_images.glob("*.jp2")):
                assert image.name in names, image
                if prefix + image.name not in members:
                    media.append(image)
        with zipfile.ZipFile(args.output, "x") as out:
            for member in original.infolist():
                out.writestr(copy.copy(member), changes.get(member.filename) if member.filename in changes else original.read(member))
            for p in previews:
                assert p.name in expected and prefix+p.name not in members
                out.write(p, prefix+p.name, compress_type=zipfile.ZIP_DEFLATED)
            for p in media:
                out.write(p, prefix+p.name, compress_type=zipfile.ZIP_DEFLATED)
        with zipfile.ZipFile(args.output) as out:
            assert out.testzip() is None
            assert zstandard.ZstdDecompressor().decompress(out.read(packed)) == out.read(catalog) == data
            assert all(out.read(n) == original.read(n) for n in members - changes.keys())
            assert all(out.read(prefix+p.name) == p.read_bytes() for p in previews + media)
            set_members = set(out.namelist())
            missing = sorted(path for name,path in expected.items() if prefix+name not in set_members)
    report = dict(rows=len(rows)-1, models=len(models), categories=categories, named_character_models=characters, named_weapon_models=named_weapons,
                  upstream_images=sum(m.endswith(".jp2") for m in members), added_images=len(previews), missing=missing,
                  media_images=collections.Counter(p.name.rsplit(".", 2)[1].split("-")[0] for p in media),
                  sha256=hashlib.sha256(args.output.read_bytes()).hexdigest(), whitelist=meta["fileTypeWhiteList"])
    args.audit.write_text(json.dumps(report,ensure_ascii=False,indent=2)+"\n",encoding="utf8")


if __name__ == "__main__":
    main()
