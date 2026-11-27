"""Apply DMC5 model categories and names to a copy of a formal RE asset library."""
import argparse
import collections
import copy
import hashlib
import json
import re
import struct
import zipfile
from pathlib import Path

PEOPLE = {
    'nero': ('Nero', '尼禄'), 'dante': ('Dante', '但丁'), 'v': ('V', 'V'),
    'vergil': ('Vergil', '维吉尔'), 'vergilpl': ('Vergil', '维吉尔'),
    'nico': ('Nico', '妮可'), 'lady': ('Lady', '蕾蒂'), 'trish': ('Trish', '翠西'),
    'eva': ('Eva', '伊娃'), 'morrison': ('Morrison', '莫里森'),
}
PARTS = {
    'body': ('Body', '身体'), 'head': ('Head', '头部'), 'head_event': ('Cutscene Head', '过场头部'),
    'hair': ('Hair', '头发'), 'hairhood': ('Hood Hair', '兜帽发型'), 'bloodypalacehead': ('Bloody Palace Head', '血宫头部'),
    'devilarm': ('Devil Arm', '恶魔手臂'), 'cuttingarm': ('Severed Arm', '断臂'), 'bandagearm': ('Bandaged Arm', '绷带断臂'),
    'humanarm': ('Human Arm', '人类手臂'), 'astralarm': ('Astral Arm', '幻影手臂'), 'hand': ('Hand', '手'),
    'wingl': ('Left Wing', '左翼'), 'wingr': ('Right Wing', '右翼'), 'tail': ('Tail', '尾巴'), 'blanket': ('Blanket', '毛毯'),
}
# Only names confirmed by a gallery scene that directly lists the model are assigned.
WEAPONS = {
    'redqueen': ('Swords', 'Red Queen', '绯红女皇'), 'bluerose': ('Firearms', 'Blue Rose', '湛蓝玫瑰'),
    'rebellion': ('Swords', 'Rebellion', '叛逆之刃'), 'yamato': ('Swords', 'Yamato', '阎魔刀'),
    'devilswordsparda': ('Swords', 'Devil Sword Sparda', '魔剑斯巴达'), 'devilsworddante': ('Swords', 'Devil Sword Dante', '魔剑但丁'),
    'forceedge': ('Swords', 'Force Edge', '力量之刃'), 'ebony': ('Firearms', 'Ebony', '黑檀木'), 'ivory': ('Firearms', 'Ivory', '白象牙'),
    'coyotea': ('Firearms', 'Coyote-A', '郊狼 A'), 'kalinaann': ('Firearms', 'Kalina Ann', '卡琳娜·安'),
    'kalinaann2': ('Firearms', 'Kalina Ann II', '卡琳娜·安 II'), 'beowulf': ('Gauntlets', 'Beowulf', '贝奥武夫'),
    'overture': ('Devil Breakers', 'Overture', '序曲'), 'ragtime': ('Devil Breakers', 'Ragtime', '时缓'),
    'helterskelter': ('Devil Breakers', 'Helter Skelter', '螺旋钻头'), 'gerbera': ('Devil Breakers', 'Gerbera', '非洲菊'),
    'busterarm': ('Devil Breakers', 'Buster Arm', '投技义手'), 'rawhide': ('Devil Breakers', 'Rawhide', '生皮鞭'),
    'tomboy': ('Devil Breakers', 'Tomboy', '假小子'), 'panchline': ('Devil Breakers', 'Punch Line', '火箭拳'),
}
TOP = {'props':'Props','environments':'Environments','vfx':'Effects','ui':'Interface','light':'Lighting',
       'systems':'Systems','alphatest':'Development','event':'Events','re_engine_library':'Engine'}
CHAR = {'enemy':'Enemies','weapon':'Weapons','player':'Characters','item':'Items','orb':'Items/Orbs','people':'Characters/Civilians',
        'soldier':'Characters/Soldiers','shell':'Effects/Projectiles','guimodel':'Interface/Models'}
ITEMS = {
    'it1001_broken_rebelion': ('Weapon Parts', 'Broken Rebellion', '断裂的叛逆之刃'),
    'it1046_ebony_bullet': ('Ammunition', 'Ebony Bullet', '黑檀木子弹'),
    'it1047_ivory_bullet': ('Ammunition', 'Ivory Bullet', '白象牙子弹'),
    'it1048_bluerose_bullet_a': ('Ammunition', 'Blue Rose Bullet A', '湛蓝玫瑰子弹 A'),
    'it1049_bluerose_bullet_b': ('Ammunition', 'Blue Rose Bullet B', '湛蓝玫瑰子弹 B'),
    'it1052_bluerose_bullet_c': ('Ammunition', 'Blue Rose Bullet C', '湛蓝玫瑰子弹 C'),
    'it1053_coyote_bullet': ('Ammunition', 'Coyote-A Shell', '郊狼 A 弹药'),
    'it1054_kalina_missiles': ('Ammunition', 'Kalina Ann Missiles', '卡琳娜·安导弹'),
    'it1055_kalina_micro_missiles': ('Ammunition', 'Kalina Ann Micro Missiles', '卡琳娜·安微型导弹'),
    'it1050_welding_mask': ('Tools', 'Welding Mask', '焊接面罩'),
}
ENEMIES = {
    'hell_caina':'地狱该隐','hell_antenora':'地狱安特诺拉','hell_judecca':'地狱朱狄卡','riot':'暴乱',
    'gilgamesh':'吉尔伽美什','goliath':'歌利亚','artemis':'阿尔忒弥斯','malphas':'玛尔法斯',
    'griffon':'格里芬','shadow':'暗影','nightmare':'梦魇','king_cerberus':'地狱犬之王',
}


def gallery_models(root):
    result = collections.defaultdict(dict)
    for file in (root / 'scene/menu/gallery/viewer/modelviewer/weapon').glob('*.scn.19'):
        title = file.name.partition('_viewer_')[2].split('.')[0].split('_')[0]
        if title not in WEAPONS:
            continue
        data = file.read_bytes()
        count = struct.unpack_from('<I', data, 8)[0]
        table = struct.unpack_from('<Q', data, 32)[0]
        end = struct.unpack_from('<Q', data, 56)[0]
        for (offset,) in struct.iter_unpack('<Q', data[table:table + count * 8]):
            assert offset < end and offset % 2 == 0
            path = data[offset:end].decode('utf-16le', errors='surrogatepass').split('\0', 1)[0].lower().replace('\\', '/')
            if path.startswith('character/weapon/') and path.endswith('.mesh'):
                result[path][title] = file.relative_to(root).as_posix()
    return result


def annotate(path, gallery, enemies):
    parts = path.split('/')
    original = parts[-1]
    category = CHAR[parts[1]] if parts[0] == 'character' else TOP[parts[0]]
    local = category
    en = zh = original
    evidence = path
    aliases = []
    if parts[:2] == ['character', 'player']:
        names = [PEOPLE[token] for token in parts[2].split('_') if token in PEOPLE]
        if names:
            who, cn = names[0]
            category, local = f'Characters/{who}', f'Characters/{cn}'
            aliases.extend((who, cn))
            part = re.sub(r'^pl\d+(?:_c\d+)?(?:_\d+)?_', '', parts[-2])
            if part in PARTS:
                en, zh = f'{who} · {PARTS[part][0]}', f'{cn} · {PARTS[part][1]}'
    elif parts[:2] == ['character', 'enemy'] and parts[2] in enemies:
        tag, evidence = enemies[parts[2]]
        name = tag.replace('_', ' ').title()
        category, local = 'Enemies/' + name, 'Enemies/' + ENEMIES.get(tag, name)
        aliases.extend((name, ENEMIES.get(tag, name)))
        if parts[2] + '.mesh' == original:
            en, zh = name, ENEMIES.get(tag, name)
    elif parts[:2] == ['character', 'item']:
        if parts[2] in ITEMS:
            group, en, zh = ITEMS[parts[2]]
            category = local = 'Items/' + group
        elif parts[2] == 'it1007_tools':
            category = local = 'Items/Tools'
        elif '_debris' in parts[2]:
            category = local = 'Props/Debris'
        elif '_viewer_' in parts[2]:
            category = local = 'Props/Gallery'
    elif path in gallery:
        for title, scene in sorted(gallery[path].items()):
            group, label, cn = WEAPONS[title]
            aliases.extend((label, cn))
        if len(gallery[path]) == 1:
            category = local = 'Weapons/' + group
            en, zh, evidence = label, cn, scene
    elif parts[:2] == ['environments', 'location']:
        category = local = 'Environments/' + parts[2].capitalize()
    aliases = list(dict.fromkeys([original, *aliases]))
    return [en, category, zh, local, ';'.join(aliases), evidence]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('library', 'natives_x64', 'output', 'report'):
        parser.add_argument(name, type=Path)
    parser.add_argument('--previews', type=Path, help='Directory of generated source JP2 thumbnails')
    args = parser.parse_args()
    gallery = gallery_models(args.natives_x64)
    by_id = collections.defaultdict(dict)
    for p in sorted((args.natives_x64/'animation/enemy').glob('*/motfsm/*.motfsm2.31')):
        match = re.fullmatch(r'(em\d+)_(.+)\.motfsm2\.31', p.name)
        if match and p.parents[1].name == match[1]:
            by_id[match[1]][match[2]] = p.relative_to(args.natives_x64).as_posix()
    enemies = {}
    for model_id, candidates in by_id.items():
        # A subordinate footwork/tail graph cannot rename its owning character.
        base = min(candidates, key=lambda name: (len(name), name))
        if all(name == base or name.startswith(base + '_') for name in candidates):
            enemies[model_id] = (base, candidates[base])
    catalog = 'DMC5/REAssetCatalog_DMC5.tsv'
    evidence = {}
    previews = sorted(args.previews.glob('*.jp2')) if args.previews else []
    with zipfile.ZipFile(args.library) as src:
        rows = [line.split('\t') for line in src.read(catalog).decode('utf-8-sig').splitlines()]
        assert len(rows[0]) == 6 and len(rows) == 60574
        rows[0].extend(['Version', 'Display Name (zh-Hans)', 'Category (zh-Hans)', 'Aliases'])
        for row in rows[1:]:
            assert len(row) == 6
            path = row[0].replace('\\', '/').lower()
            if path.endswith('.mesh'):
                en, cat, zh, local, aliases, why = annotate(path, gallery, enemies)
                evidence[path] = [en, cat, zh, local, aliases, why]
                row[1:3] = [en, cat]
                row.extend(['', zh, local, aliases])
            else:
                row.extend(['', '', '', ''])
        new_catalog = ('\n'.join('\t'.join(row) for row in rows) + '\n').encode('utf-8')
        info_name = 'DMC5/GameInfo_DMC5.json'
        game = json.loads(src.read(info_name))
        game['fileTypeWhiteList'] = list(dict.fromkeys(game['fileTypeWhiteList'] +
            ['mot', 'motlist', 'motbank', 'motfsm2', 'fsmv2', 'pfb', 'scn', 'mdf2', 'tex', 'mov']))
        updates = {catalog: new_catalog, info_name: json.dumps(game, indent=4).encode('utf-8')}
        with zipfile.ZipFile(args.output, 'x') as out:
            for info in src.infolist():
                out.writestr(copy.copy(info), updates[info.filename] if info.filename in updates else src.read(info))
            for preview in previews:
                member = 'DMC5/REAssetLibrary_DMC5_thumbnails/' + preview.name
                if member in src.namelist():
                    raise ValueError('Existing thumbnail: ' + member)
                out.write(preview, member, compress_type=zipfile.ZIP_DEFLATED)
        with zipfile.ZipFile(args.output) as out:
            assert out.namelist() == src.namelist() + ['DMC5/REAssetLibrary_DMC5_thumbnails/' + p.name for p in previews]
            assert out.testzip() is None
            assert all(src.read(n) == out.read(n) for n in src.namelist() if n not in updates)
    assert len(evidence) == 5065
    args.report.write_text(json.dumps(evidence, ensure_ascii=False, indent=1), encoding='utf-8')
    print('Models', len(evidence), 'categories', len({r[1] for r in evidence.values()}), 'SHA256', hashlib.sha256(args.output.read_bytes()).hexdigest())


if __name__ == '__main__':
    main()
