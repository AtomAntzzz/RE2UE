"""Rebuild additional SCN layouts from pinned dumps and observed type/CRC profiles.

Each profile is a JSON map of type hex -> observed CRC hex strings. The sources
manifest pins dump hashes and precedence; CRCs are never replaced or aliased.
Run native and independent full-corpus readers after regenerating.
"""
import argparse
import hashlib
import json
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--sources', type=Path, required=True)
parser.add_argument('--dump-directory', type=Path, required=True)
parser.add_argument('--base-schema', type=Path, required=True)
parser.add_argument('--profile', type=Path, action='append', required=True)
parser.add_argument('--output', type=Path, required=True)
args = parser.parse_args()
manifest = json.loads(args.sources.read_text(encoding='utf-8'))
observed = {(key, crc) for path in args.profile for key, crcs in json.loads(path.read_text()).items() for crc in crcs}
base = json.loads(args.base_schema.read_text())
known = {(key, crc) for key, value in base.items() for crc in value['crcs']}
result = {}
for source in manifest['sources']:
    raw = (args.dump_directory / source['file']).read_bytes()
    if hashlib.sha256(raw).hexdigest() != source['sha256']:
        raise ValueError(f"Dump hash differs: {source['file']}")
    dump = json.loads(raw.decode('utf-8-sig'))
    for key, crc in sorted(observed - known):
        if key + '-' + crc not in source['layout_keys']:
            continue
        layout = dump.get(key)
        if layout is None or int(layout['crc'], 16) != int(crc, 16):
            continue
        fields = [[f['size'], f['align'], int(f['array']), int(f['type'] in ('String', 'Resource'))] for f in layout['fields']]
        record = {'name': layout['name'], 'crcs': [crc], 'fields': fields}
        identity = key + '-' + crc
        if identity == 'f3742da3-95afa203':
            # The dump's size=1 describes an unresolved inline value type, not
            # one byte per element. Its exact child schema is fixed-width.
            child = dump['f14e8d2b']
            if int(child['crc'], 16) != 0xad0cf490:
                raise ValueError('Unverified FoliageBAB.VALUE layout')
            size = 0
            for field in child['fields']:
                if field['array'] or field['type'] in ('String', 'Resource', 'Struct'):
                    raise ValueError('FoliageBAB.VALUE is no longer fixed-width')
                size = (size + field['align'] - 1) & ~(field['align'] - 1)
                size += field['size']
            alignment = max(f['align'] for f in child['fields'])
            fields[28] = [size, alignment, 1, 0]
        if identity in manifest['light_field_offsets']:
            record['lightFieldOffset'] = manifest['light_field_offsets'][identity]
        if identity in manifest['light_attenuation_offsets']:
            record['lightAttenuationOffset'] = manifest['light_attenuation_offsets'][identity]
        result[identity] = record
        known.add((key, crc))
    del dump
missing = observed - known
if missing:
    raise ValueError(f'No exact schema for {sorted(missing)}')
args.output.write_text(json.dumps(result, separators=(',', ':')), encoding='utf-8')
print(f'{len(result)} additional exact layouts; rerun full-corpus validation')
