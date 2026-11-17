"""Independent sequential SCN21 oracle for declared inventory manifests.

Checks exact type/CRC selection, field alignment, array bounds, string termination
and complete EOF consumption. This does not replace native hierarchy/resource
validation, Unreal import, save/reload or lighting/runtime checks.
"""
import argparse
import collections
import json
import struct
from pathlib import Path

LIGHT_TYPES = {0xB4370344, 0x08D6F0E8, 0x6C397362, 0x47A4237D}


def read_scene(path, schemas):
    data = Path(path).read_bytes()
    length = len(data)

    def value(fmt, position):
        return struct.unpack_from('<' + fmt, data, position)[0]

    if data[:4] != b'SCN\0':
        raise ValueError('Invalid SCN magic')
    base = value('Q', 56)
    if data[base:base + 4] != b'RSZ\0' or value('I', base + 4) != 16:
        raise ValueError('Invalid RSZ16 header')
    instance_count = value('I', base + 12)
    info = base + value('Q', base + 24)
    position = base + value('Q', base + 32)
    external_table = base + value('Q', base + 40)
    external = {value('I', external_table + index * 16) for index in range(value('I', base + 16))}
    lights = meshes = 0
    for index in range(1, instance_count):
        if index in external:
            continue
        kind, crc = struct.unpack_from('<II', data, info + index * 8)
        if (kind, crc) not in schemas:
            raise ValueError(f'Unknown type/CRC {kind:x}-{crc:08x}')
        lights += int(kind in LIGHT_TYPES)
        meshes += int(kind == 0xBE980941)
        for size, alignment, is_array, is_string in schemas[kind, crc]['fields']:
            count = 1
            if is_array:
                position = (position + 3) & ~3
                count = value('I', position)
                position += 4
            if count * size > length - position:
                raise ValueError(f'Array bounds: type {kind:x}, offset {position}')
            if is_string:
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
        'folders': value('I', 12),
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
    schemas = {}
    for filename in ['DD2Scene.json', 'AdditionalScenes.json']:
        source = json.loads((args.schema_directory / filename).read_text(encoding='utf-8'))
        for key, layout in source.items():
            for crc in layout['crcs']:
                schemas[int(key.split('-')[0], 16), int(crc, 16)] = layout
    for inventory in args.inventory:
        source = json.loads(inventory.read_text(encoding='utf-8'))
        game = source['game']
        paths = [entry['path'] for key, entries in source['groups'].items() if key.startswith('scn.') for entry in entries]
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
