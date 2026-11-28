"""Independent MOTBANK3/4 reference decoder for RE4 and DD2.

python scripts/motbank_oracle.py <extracted-root> <output.json>
Both profiles have a JMAP pointer at 0x20 and a 32-bit count at 0x28.
"""
import argparse
import hashlib
import json
from pathlib import Path
import struct


def decode(path):
    data = path.read_bytes()
    version, magic, reserved, table, uvar, jmap, count = struct.unpack_from('<IIQQQQI', data)
    if version not in (3, 4) or magic != 0x6B6E626D:
        raise ValueError(f'{path}: expected MOTBANK3/4')
    if table + count * 24 > len(data):
        raise ValueError(f'{path}: entry table out of bounds')

    def string(offset):
        if offset < 44 or offset % 2:
            raise ValueError(f'{path}: invalid string offset {offset}')
        end = offset
        while end + 2 <= len(data):
            if data[end:end + 2] == b'\0\0':
                return data[offset:end].decode('utf-16-le')
            end += 2
        raise ValueError(f'{path}: unterminated string at {offset}')

    entries = []
    for index in range(count):
        offset, identity, attributes = struct.unpack_from('<QQQ', data, table + index * 24)
        entries.append({'path': string(offset), 'bank_id': identity, 'flags': attributes})
    return {'source': str(path), 'sha256': hashlib.sha256(data).hexdigest(),
            'version': version, 'reserved': reserved,
            'uvar': string(uvar) if uvar else '', 'jmap': string(jmap) if jmap else '',
            'refs': entries}


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source_root', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    rows = [decode(path) for path in sorted(path for path in args.source_root.rglob('*.motbank.*') if path.suffix in ('.3', '.4'))]
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(rows, indent=2), encoding='utf-8')
    print(f'{len(rows)} banks; {sum(len(row["refs"]) for row in rows)} references')
