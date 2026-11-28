"""Independent RE4 MTRE19 / DD2 MTRE22 structural survey; never evaluates motion trees."""
import argparse
import collections
import json
import struct
from pathlib import Path


def parse_tree(data):
    def unpack(fmt, at):
        return struct.unpack_from('<' + fmt, data, at)

    def string(at, wide=True):
        step = 2 if wide else 1
        end = at
        while data[end:end + step] != bytes(step):
            if end + step > len(data):
                raise ValueError('unterminated string')
            end += step
        return data[at:end].decode('utf-16le' if wide else 'ascii'), end + step

    version, magic = unpack('II', 0)
    assert version in (19, 22) and magic == 0x6572746d
    reserved, uvar, resource, node_at, link_at, name_at, indices, remaps = unpack('8Q', 8)
    node_count, link_count, unknown1, unknown2, basic, expanded, tail = unpack('6HI', 72)
    name = string(name_at)[0]
    nodes = []
    type_at = node_at + node_count * 48
    for i in range(node_count):
        pos = node_at + i * 48
        np, tags, tag_data, params, full_hash, type_hash, name_hash, nt, nc, kind, flags = unpack('4Q3I4B', pos)
        typename, type_at = string(type_at, False)
        parameters = []
        for j in range(nc):
            at = params + j * 16
            typ, key, bits = unpack('IIQ', at)
            item = {'type': typ, 'hash': key, 'raw': f'{bits:016x}'}
            if typ == 0:
                item['value'] = bits != 0
            elif typ == 5:
                item['value'] = unpack('i', at + 8)[0]
            elif typ == 6:
                item['value'] = bits & 0xffffffff
            elif typ == 9:
                item['value'] = unpack('f', at + 8)[0]
            elif typ == 12:
                item['value'] = string(bits)[0]
            elif typ == 13:
                assert bits + key <= len(data)
                item['value'] = data[bits:bits + key].hex()
            else:
                raise ValueError(f'unknown param type {typ}')
            parameters.append(item)
        nodes.append({'name': string(np)[0], 'typeName': typename, 'fullTypeHash': full_hash,
                      'typeHash': type_hash, 'nameHash': name_hash, 'nodeType': kind, 'flags': flags,
                      'tags': [string(unpack('Q', tags + j * 8)[0])[0] for j in range(nt)],
                      'tagValues': [unpack('I', tag_data + j * 4)[0] for j in range(nt)],
                      'parameters': parameters})
    links = []
    for i in range(link_count):
        a, ap, b, bp, kind, pad, guid_a, guid_b = unpack('4i2I2Q', link_at + i * 40)
        assert 0 <= a < node_count and 0 <= b < node_count
        links.append({'inputNode': a, 'inputPin': ap, 'outputNode': b, 'outputPin': bp, 'type': kind,
                      'reserved': pad,
                      'inputGuid': data[guid_a:guid_a + 16].hex() if guid_a else '',
                      'outputGuid': data[guid_b:guid_b + 16].hex() if guid_b else ''})
    index_pairs = []
    if indices:
        assert remaps >= indices and (remaps - indices) % 4 == 0
        index_pairs = [list(unpack('hh', at)) for at in range(indices, remaps, 4)]
    motion_pairs = []
    if remaps:
        assert name_at >= remaps and (name_at - remaps) % 8 == 0
        motion_pairs = [list(unpack('ii', at)) for at in range(remaps, name_at, 8)]
    return {'version': version, 'name': name, 'evaluated': False,
            'userVariables': string(uvar)[0] if uvar else '', 'resource': string(resource)[0] if resource else '',
            'reserved': f'{reserved:016x}', 'unknownCount1': unknown1, 'unknownCount2': unknown2,
            'basicMotionCount': basic, 'expandedMotionCount': expanded, 'headerTail': tail,
            'indices': index_pairs, 'motionRemaps': motion_pairs, 'nodes': nodes, 'links': links}


def survey(root):
    rows = []
    for path in sorted(path for path in root.rglob('*.motlist.*') if path.suffix in ('.663', '.1057')):
        data = path.read_bytes()
        pointers, ids = struct.unpack_from('<QQ', data, 16)
        count = struct.unpack_from('<I', data, 48 if path.suffix == '.663' else 56)[0]
        slots = [struct.unpack_from('<Q', data, pointers + i * 8)[0] for i in range(count)]
        starts = sorted(set(slots) - {0})
        ends = dict(zip(starts, starts[1:] + [ids]))
        for i, start in enumerate(slots):
            if not start or data[start + 4:start + 8] != b'mtre':
                continue
            tree = parse_tree(data[start:ends[start]])
            tree.update(slotIndex=i, motionId=struct.unpack_from('<I', data, ids + i * 72 + 8)[0])
            rows.append({'source': str(path).replace('\\', '/'), 'offset': start, 'tree': tree})
    return rows


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('root', type=Path)
    parser.add_argument('output', type=Path)
    args = parser.parse_args()
    rows = survey(args.root)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(rows, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps({'slots': len(rows), 'unique': len({(r['source'], r['offset']) for r in rows}),
                      'nodes': sum(len(r['tree']['nodes']) for r in rows),
                      'types': dict(collections.Counter(p['type'] for r in rows for n in r['tree']['nodes'] for p in n['parameters']))}))
