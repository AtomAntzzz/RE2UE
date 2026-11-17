import argparse
import json
import struct
from pathlib import Path

parser = argparse.ArgumentParser(description='Independent MDF field oracle for declared three-game samples')
parser.add_argument('manifest', type=Path)
parser.add_argument('output', type=Path)
args = parser.parse_args()
manifest = json.loads(args.manifest.read_text(encoding='utf-8'))
for row in manifest['samples']:
    if row['type'] != 'mdf2':
        continue
    data = Path(row['path']).read_bytes()
    count = struct.unpack_from('<H', data, 6)[0]
    # Layouts established by independent byte inspection; no RE2UE import.
    stride, count_shift, pointer_shift = {'OnimushaWOTS': (104, 4, 4), 'PRAGMATA': (108, 0, 8), 'MHW': (100, 0, 0)}[row['game']]
    def scalar(fmt, offset):
        return struct.unpack_from('<' + fmt, data, offset)[0]
    def string(at):
        end = at
        while data[end:end+2] != b'\0\0':
            end += 2
            if end >= len(data):
                raise ValueError('unterminated UTF16')
        return data[at:end].decode('utf-16-le')
    materials = []
    for i in range(count):
        h = 16 + i * stride
        material = {'name': string(scalar('Q', h)), 'master': string(scalar('Q', h+84+pointer_shift)), 'flags': scalar('I',h+40+count_shift), 'textures': {}, 'parameters': {}}
        table = scalar('Q', h+60+pointer_shift)
        for j in range(scalar('I', h+20+count_shift)):
            p = table + j * 32
            material['textures'][string(scalar('Q',p))] = string(scalar('Q',p+16)).replace('\\','/').replace('@','')
        table = scalar('Q',h+52+pointer_shift)
        values = scalar('Q',h+76+pointer_shift)
        for j in range(scalar('I',h+16)):
            p = table+j*24
            # MDF >= 13 stores a uint16 count followed by separate uint16 flags.
            material['parameters'][string(scalar('Q',p))] = list(struct.unpack_from('<'+str(scalar('H',p+20))+'f',data,values+scalar('I',p+16)))
        materials.append(material)
    row['materials'] = materials
args.output.write_text(json.dumps({'samples': [r for r in manifest['samples'] if r['type'] == 'mdf2']}, indent=2), encoding='utf-8')
print(f'Wrote independent MDF fields: {args.output}')
