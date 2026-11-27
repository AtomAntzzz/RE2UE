"""Independent sequential SCN/PFB oracle for declared inventory manifests.

Checks exact type/CRC selection, field alignment, array bounds, string termination
and complete EOF consumption. This does not replace native hierarchy/resource
validation, Unreal import, save/reload or lighting/runtime checks.
"""
import argparse
import collections
import json
import hashlib
import struct
from pathlib import Path

LIGHT_TYPES = {0xB4370344, 0x08D6F0E8, 0x6C397362, 0x47A4237D}


def read_scene(path, schemas):
    data = Path(path).read_bytes()
    length = len(data)

    def value(fmt, position):
        return struct.unpack_from('<' + fmt, data, position)[0]

    prefab = path.lower().endswith(('.pfb.16', '.pfb.16.x64'))
    legacy = prefab or path.lower().endswith('.scn.19')
    if data[:4] != (b'PFB\0' if prefab else b'SCN\0'):
        raise ValueError('Invalid scene magic')
    base = value('Q', 32 if prefab else 56)
    if data[base:base + 4] != b'RSZ\0' or value('I', base + 4) != (8 if legacy else 16):
        raise ValueError('Invalid scene RSZ header')
    instance_count = value('I', base + 12)
    info = base + value('Q', base + 24)
    position = base + value('Q', base + 32)
    external_table = base + value('Q', base + 40)
    external = {value('I', external_table + index * (24 if legacy else 16)) for index in range(value('I', base + 16))}
    lights = meshes = 0
    for index in range(1, instance_count):
        if index in external:
            continue
        kind, crc = struct.unpack_from('<II', data, info + index * 8)
        if (kind, crc) not in schemas:
            raise ValueError(f'Unknown type/CRC {kind:x}-{crc:08x}')
        lights += int(kind in LIGHT_TYPES)
        meshes += int(kind == 0xBE980941)
        layout = schemas[kind, crc]
        if 'recordHashes' in layout:
            matches = [int(n) for n, hashes in layout['recordHashes'].items()
                       if position + int(n) <= length and hashlib.sha1(data[position:position + int(n)]).hexdigest().upper() in hashes]
            if len(matches) != 1:
                raise ValueError(f'Unrecognized legacy payload at {position}')
            position += matches[0]
            continue
        for field_index, (size, alignment, is_array, is_string) in enumerate(layout['fields']):
            count = 1
            if is_array:
                position = (position + 3) & ~3
                count = value('I', position)
                position += 4
            if count * size > length - position:
                raise ValueError(f'Array bounds: type {kind:x}, offset {position}')
            if legacy and (kind, crc, field_index) == (0xd4b6b73f, 0xcd6e9332, 4):
                # app.EstimationManager.UnadaptedEstimation has no serialized struct padding.
                for _ in range(count):
                    for member_alignment, member_size in [(1, 1), (4, 4), (4, 4), (8, 8), (8, 8), (4, 4)]:
                        position = (position + member_alignment - 1) & ~(member_alignment - 1)
                        position += member_size
            elif is_string:
                for _ in range(count):
                    position = (position + alignment - 1) & ~(alignment - 1)
                    characters = value('I', position)
                    position += 4
                    if characters and value('H', position + characters * 2 - 2) != 0:
                        raise ValueError(f'String terminator: type {kind:x}, offset {position}')
                    position += characters * 2
            elif count:
                position = (position + alignment - 1) & ~(alignment - 1)
                stride = (size + alignment - 1) & ~(alignment - 1)
                position += (count - 1) * stride + size
            if position > length:
                raise ValueError(f'Field bounds: type {kind:x}, offset {position}')
    if position != length:
        raise ValueError(f'EOF difference: {length - position}')
    return {
        'path': path,
        'bytes': length,
        'objects': value('I', 4),
        'folders': 0 if prefab else value('I', 12),
        'instances': instance_count,
        'lights': lights,
        'meshes': meshes,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--inventory', type=Path, action='append', required=True)
    parser.add_argument('--schema-directory', type=Path, required=True)
    parser.add_argument('--output-directory', type=Path, required=True)
    args = parser.parse_args()
    args.output_directory.mkdir(parents=True, exist_ok=True)
    current_schemas, dmc5_schemas = {}, {}
    for filename in ['DD2Scene.json', 'AdditionalScenes.json', 'DMC5Scene.json', 'DMC5SceneRecords.json']:
        schemas = dmc5_schemas if filename.startswith('DMC5') else current_schemas
        source = json.loads((args.schema_directory / filename).read_text(encoding='utf-8'))
        for key, layout in source.items():
            for crc in layout['crcs']:
                schemas[int(key.split('-')[0], 16), int(crc, 16)] = layout
    for inventory in args.inventory:
        source = json.loads(inventory.read_text(encoding='utf-8'))
        game = source['game']
        schemas = dmc5_schemas if game == 'DMC5' else current_schemas
        paths = [entry['path'] for key, entries in source['groups'].items() if key.startswith('scn.') or (game == 'DMC5' and key.startswith('pfb.16')) for entry in entries]
        passed, failed = [], []
        causes = collections.Counter()
        for path in paths:
            try:
                passed.append(read_scene(path, schemas))
            except (ValueError, struct.error, OSError) as error:
                failed.append({'path': path, 'error': str(error)})
                causes[str(error)] += 1
        report = {
            'total': len(paths),
            'readable': len(passed),
            'failed': failed,
            'causes': dict(causes),
            'counts': {key: sum(row[key] for row in passed) for key in ['objects', 'folders', 'meshes', 'lights']},
            'largest': sorted(passed, key=lambda row: row['instances'], reverse=True)[:20],
            'with_lights': sorted((row for row in passed if row['lights']), key=lambda row: row['instances'])[:20],
        }
        output = args.output_directory / (game + '-scene-survey.json')
        output.write_text(json.dumps(report, indent=2), encoding='utf-8')
        print(game, 'total', len(paths), 'readable', len(passed), 'failed', len(failed), 'causes', causes.most_common(12), flush=True)


if __name__ == '__main__':
    main()
