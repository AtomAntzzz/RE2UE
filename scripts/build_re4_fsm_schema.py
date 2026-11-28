"""Build RE4's MOTFSM43/FSM41 exact type/CRC table from the extracted graphs."""
import argparse
import hashlib
import json
from pathlib import Path
import struct
import subprocess


CURRENT_SHA256 = '5f841b5eddf9c7f5767a0971cc5fe5f46b1f0b1fec73c691c17ddb4533e15792'
HISTORICAL_COMMIT = '56f45a82001a05d6fc9f6c2dc2b97f00a64acf6e'


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ('dump', 'source', 'history_repo', 'output'):
        parser.add_argument(name, type=Path)
    args = parser.parse_args()
    raw = args.dump.read_bytes()
    if hashlib.sha256(raw).hexdigest() != CURRENT_SHA256:
        raise ValueError('Unexpected current RE4 dump revision')
    current = json.loads(raw)
    previous = json.loads(subprocess.check_output(
        ['git', '-C', str(args.history_repo), 'show', HISTORICAL_COMMIT + ':rszre4.json']))
    key = 'b7a757da'
    historical = previous[key]
    assert historical['crc'] == 'f70f8d4e' and historical['name'] == current[key]['name']
    # This historical dump labels its two inherited native words as raw data.
    # Later ResetMineSocket and its base explicitly identify these same fields.
    old_fields = historical['fields']
    new_fields = current[key]['fields']
    assert [(f['name'], f['type']) for f in old_fields] == [('v0', 'Data'), ('v1', 'Data'), ('Timing', 'S32')]
    assert [(f['name'], f['type']) for f in new_fields] == [('v0_Enabled', 'Bool'), ('v1_ID', 'U32'), ('Timing', 'S32')]
    for old, new in zip(old_fields, new_fields):
        assert all(old[k] == new[k] for k in ('align', 'size', 'array', 'native', 'original_type'))
        if old['native']:
            old.update(name=new['name'], type=new['type'])

    selected = {}
    for suffix in ('motfsm2.43', 'fsmv2.41'):
        paths = sorted(args.source.rglob('*.' + suffix))
        if not paths:
            raise ValueError('No source files for ' + suffix)
        for path in paths:
            data = path.read_bytes()
            tree = struct.unpack_from('<Q', data, 16)[0] if suffix == 'motfsm2.43' else 0
            assert data[tree:tree+4] == b'BHVT', path
            offsets = struct.unpack_from('<18Q', data, tree + 8)
            for offset in offsets[1:12]:
                base = tree + offset
                magic, version, _, count, _, info, _, _ = struct.unpack_from('<4I4Q', data, base)
                assert (magic, version) == (0x5a5352, 16)
                limit = tree + min(other for other in offsets if other > offset)
                assert base + info + 8 * count <= limit, path
                for type_id, crc in struct.iter_unpack('<II', data[base+info:base+info+8*count]):
                    key = f'{type_id:x}'
                    if (type_id, crc) == (0xb7a757da, 0xf70f8d4e):
                        selected[key + ':f70f8d4e'] = historical
                    else:
                        schema = current[key]
                        if int(schema['crc'], 16) != crc:
                            raise ValueError(f'{path}: unknown {key}/{crc:08x}')
                        selected[key] = schema
        print(f'{suffix}: {len(paths)} files')
    args.output.write_text(json.dumps(dict(sorted(selected.items())), separators=(',', ':')) + '\n', encoding='utf-8')
    print(f'{len(selected)} exact layouts')


if __name__ == '__main__':
    main()
