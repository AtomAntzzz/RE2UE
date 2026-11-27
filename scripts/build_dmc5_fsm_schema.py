"""Build the DMC5 FSM schema subset from the pinned dump and extracted source graphs."""
import argparse
import hashlib
import json
import struct
from pathlib import Path

DUMP_SHA256 = '0f3ac8676b3fb1ad8f06be0c7e92c568adc029490e199f29ab98449c9029f954'


def collect_section(data, base, limit, schema, selected):
    magic, version, _, count, users, info, _, table = struct.unpack_from('<4I4Q', data, base)
    assert (magic, version) == (0x5a5352, 8) and base + info + 8 * count <= limit
    types = data[base + info:base + info + count * 8]
    for type_id, crc in struct.iter_unpack('<II', types):
        key = f'{type_id:x}'
        definition = schema.get(key)
        if definition is None or int(definition['crc'], 16) != crc:
            raise ValueError(f'No exact layout for {type_id:08x}/{crc:08x}')
        selected[key] = definition
    for index in range(users):
        _, _, _, size, offset = struct.unpack_from('<4IQ', data, base + table + index * 24)
        assert offset >= table + users * 24 and base + offset + size <= limit
        collect_section(data, base + offset, base + offset + size, schema, selected)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('dump', 'source', 'output'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    dump = args.dump.read_bytes()
    if hashlib.sha256(dump).hexdigest() != DUMP_SHA256:
        raise ValueError('Unexpected REasy dump revision')
    schema = json.loads(dump)
    selected = {}
    for suffix in ('motfsm2.31', 'fsmv2.30'):
        files = sorted(args.source.rglob('*.' + suffix))
        if not files:
            raise ValueError('No source files for ' + suffix)
        for path in files:
            data = path.read_bytes()
            tree = struct.unpack_from('<Q', data, 16)[0] if suffix == 'motfsm2.31' else 0
            assert data[tree:tree + 4] == b'BHVT', path
            offsets = struct.unpack_from('<17Q', data, tree + 8)
            for offset in offsets[1:12]:
                end = min((tree + other for other in offsets if other > offset), default=len(data))
                collect_section(data, tree + offset, end, schema, selected)
        print(f'{suffix}: {len(files)} source files')
    args.output.write_text(json.dumps(dict(sorted(selected.items())), ensure_ascii=False, separators=(',', ':')), encoding='utf-8')
    print(f'{len(selected)} exact layouts')


if __name__ == '__main__':
    main()
