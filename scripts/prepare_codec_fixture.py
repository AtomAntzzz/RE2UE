"""开发验收：从已盘点的固定样本截取 BC7 mip，不参与正式 TEX 解析。"""
import json
import struct
from pathlib import Path

repo = Path(__file__).resolve().parents[1]
evidence = repo / 'docs/superpowers/plans/evidence/2026-10-29'
record = json.loads((evidence / 'material-dependencies.json').read_text(encoding='utf-8'))[0]
texture = record['materials'][0]['textures'][1]
root = Path(json.loads((repo / 'scripts/Test.local.json').read_text(encoding='utf-8'))['source_root'])
source = root / 'natives/stm' / (texture['logical_path'] + '.760230703')
data = source.read_bytes()
assert struct.unpack_from('<I', data, 16)[0] == 98
assert struct.unpack_from('<HH', data, 8) == (512, 1024)
offset, pitch, size = struct.unpack_from('<QII', data, 40)
assert pitch == 512 // 4 * 16 and size == pitch * (1024 // 4)
assert offset + size <= len(data)
out = repo / 'Saved/Fixtures'
out.mkdir(parents=True, exist_ok=True)
(out / 'sample.bc7').write_bytes(data[offset:offset+size])
(out / 'codec-fixture.json').write_text(json.dumps({'source': str(source), 'offset': offset, 'length': size, 'pitch': pitch, 'width': 512, 'height': 1024}, indent=2), encoding='utf-8')
print('BC7 fixture:', offset, size)
