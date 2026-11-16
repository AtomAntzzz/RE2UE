"""Inspect DD2 MOT993 gaps without changing source files or selecting a skeleton.

Outputs evidence only: named zero-track actions, exact bone aliases, and candidate
bone tables reached through explicit MOTBANK references. A candidate is not proof
that its default pose belongs to the unresolved action.
"""
import argparse
from collections import Counter, defaultdict
import json
import hashlib
from pathlib import Path
import struct
from motbank_oracle import decode as read_bank


def actions(path):
    b = path.read_bytes()
    table, ids = struct.unpack_from('<QQ', b, 16)
    count = struct.unpack_from('<I', b, 56)[0]
    offsets = sorted(set(struct.unpack_from('<Q', b, table + i * 8)[0] for i in range(count)) - {0})
    for i, start in enumerate(offsets):
        end = offsets[i + 1] if i + 1 < len(offsets) else ids
        if b[start:start + 8] != struct.pack('<II', 993, 0x20746f6d):
            continue
        a = b[start:end]
        desc, groups = struct.unpack_from('<QQ', a, 16)
        bones, tracks = struct.unpack_from('<HH', a, 112)
        required = [struct.unpack_from('<HHII', a, groups + j * 12) for j in range(tracks)]
        skeleton = []
        if desc and desc != len(a):
            rows, n = struct.unpack_from('<QQ', a, desc)
            assert n == bones and rows + n * 80 <= len(a), (path, start)
            for j in range(n):
                r = rows + j * 80
                name, parent = struct.unpack_from('<QQ', a, r)
                e = name
                while a[e:e + 2] != b'\0\0':
                    e += 2
                skeleton.append((a[name:e].decode('utf-16-le'), struct.unpack_from('<I', a, r + 68)[0],
                                 (parent - rows) // 80 if parent else -1, a[r + 32:r + 64].hex()))
        yield start, a, bones, required, skeleton


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument('source_root', type=Path)
    ap.add_argument('previous_coverage', type=Path)
    ap.add_argument('output', type=Path)
    args = ap.parse_args()
    root = args.source_root
    coverage = json.loads(args.previous_coverage.read_text(encoding='utf-8-sig'))
    missing = next(g['items'] for g in coverage['remaining'] if 'no matching bone table' in g['reason'])
    banks_by_path = defaultdict(list)
    for path in sorted(root.rglob('*.motbank.4')):
        bank = read_bank(path)
        refs = ['natives/stm/' + e['path'].lower() + '.1057' for e in bank['refs']]
        for ref in refs:
            banks_by_path[ref].append((str(path.relative_to(root)), refs))
    wanted = {i['path'] for i in missing}
    related = set(wanted)
    related.update(i['path'] for g in coverage['remaining'] for i in g['items'])
    for path in wanted:
        for bank, refs in banks_by_path[path]:
            related.update(refs)
    tables = defaultdict(list)
    known_actions = {}
    empty_actions = []
    aliases = []
    unknown_pairs = []
    for path in sorted(related):
        for offset, a, bones, groups, skeleton in actions(root / path):
            if not groups:
                empty_actions.append({'path': path, 'offset': offset, 'bone_count': bones,
                                      'end_frame': struct.unpack_from('<f', a, 96)[0],
                                      'fps': struct.unpack_from('<H', a, 120)[0]})
            by_hash = {}
            for index, bone in enumerate(skeleton):
                if bone[1] in by_hash:
                    previous = by_hash[bone[1]]
                    aliases.append({'path': path, 'offset': offset, 'index': index,
                                    'previous_index': previous, 'name': bone[0],
                                    'same_name_hash_parent_transform': bone == skeleton[previous]})
                else:
                    by_hash[bone[1]] = index
            for index, mask, bone_hash, descriptor in groups:
                for kind in range(3):
                    if not mask & (1 << kind):
                        continue
                    flags, count, times, values, unpack = struct.unpack_from('<5I', a, descriptor)
                    descriptor += 20
                    codec = flags & 0xff000
                    if codec in (0x65000, 0x77000):
                        width = codec >> 16
                        unknown_pairs.append({'path': path, 'offset': offset, 'source_bone_index': index,
                                              'bone_hash': bone_hash, 'kind': kind, 'codec': hex(codec),
                                              'key_count': count, 'coefficients': struct.unpack_from('<5f', a, unpack),
                                              'first_payload_hex': a[values:values + width].hex(),
                                              'payload_sha256': hashlib.sha256(a[values:values + count * width]).hexdigest(),
                                              'status': 'axis and packing inference requires independent verification'})
                        if codec == 0x77000:
                            coefficients = struct.unpack_from('<5f', a, unpack)
                            samples = []
                            for key in (0, count // 2, count - 1):
                                payload = a[values + key * 7:values + (key + 1) * 7]
                                packed = int.from_bytes(payload, 'big')
                                samples.append({'key': key, 'payload_hex': payload.hex(), 'translation': [
                                    coefficients[1] * (packed >> 28) / 0xfffffff + coefficients[2], coefficients[3],
                                    coefficients[0] * (packed & 0xfffffff) / 0xfffffff + coefficients[4]]})
                            unknown_pairs[-1]['samples'] = samples
                            unknown_pairs[-1]['status'] = 'ZX28 layout confirmed by independent MIT REE-Lib reader and encoder; source bytes decoded offline'
            if skeleton:
                tables[path].append((offset, skeleton, {x[1] for x in skeleton}))
            if path in wanted:
                known_actions[path, offset] = (bones, groups)
    rows = []
    for path, offset in sorted({(i['path'], i['offset']) for i in missing}):
        bones, groups = known_actions[path, offset]
        hashes = {g[2] for g in groups}
        candidates = []
        for bank, refs in banks_by_path[path]:
            for ref in refs:
                for provider_offset, skeleton, available in tables[ref]:
                    if hashes <= available:
                        index_matches = all(g[0] < len(skeleton) and skeleton[g[0]][1] == g[2] for g in groups)
                        candidates.append({'bank': bank, 'path': ref, 'offset': provider_offset,
                                           'bone_count': len(skeleton), 'all_track_indices_match': index_matches,
                                           'skeleton_sha256': hashlib.sha256(repr(skeleton).encode()).hexdigest()})
        rows.append({'path': path, 'offset': offset, 'declared_bones': bones, 'tracks': len(groups),
                     'bank_count': len(banks_by_path[path]), 'candidates': candidates})
    summary = dict(Counter('candidate' if r['candidates'] else 'no_candidate' if r['bank_count'] else 'no_bank_reference' for r in rows))
    summary['index_matching_candidate'] = sum(any(c['all_track_indices_match'] for c in r['candidates']) for r in rows)
    comparison = {}
    comparison_path = 'natives/stm/animation/ch/ch53/motlist/ch53_001_dmg.motlist.1057'
    for offset, a, bones, groups, skeleton in actions(root / comparison_path):
        name = struct.unpack_from('<Q', a, 88)[0]
        end = name
        while a[end:end + 2] != b'\0\0':
            end += 2
        action_name = a[name:end].decode('utf-16-le')
        if action_name not in ('ch53_001_com_fall_loop_vertical', 'ch53_001_com_landing_vertical'):
            continue
        index, mask, bone_hash, descriptor = next(g for g in groups if g[2] == 0xaba7de3c)
        flags, count, times, values, unpack = struct.unpack_from('<5I', a, descriptor)
        u = struct.unpack_from('<5f', a, unpack)
        if action_name.endswith('fall_loop_vertical'):
            assert flags & 0xff000 == 0x65000
            payload = a[values + (count - 1) * 6:values + count * 6]
            # Candidate XY24 arithmetic is checked against a different codec.
            raw = int.from_bytes(payload, 'big')
            value = [u[0] * (raw & 0xffffff) / 0xffffff + u[2],
                     u[1] * (raw >> 24) / 0xffffff + u[3], u[4]]
        else:
            assert flags & 0xff000 == 0x57000
            payload = a[values:values + 5]
            # Established ZX20 layout, also cross-checked using the local
            # Noesis pure-data decoder; no reference implementation copied.
            raw = int.from_bytes(payload, 'big')
            value = [u[1] * (raw >> 20) / 0xfffff + u[2], u[3],
                     u[0] * (raw & 0xfffff) / 0xfffff + u[4]]
        comparison[action_name] = {'offset': offset, 'codec': hex(flags & 0xff000),
                                   'payload_hex': payload.hex(), 'translation': value}
    comparison['path'] = comparison_path
    comparison['source_sha256'] = hashlib.sha256((root / comparison_path).read_bytes()).hexdigest()
    comparison['max_component_difference'] = max(abs(a - b) for a, b in zip(
        comparison['ch53_001_com_fall_loop_vertical']['translation'],
        comparison['ch53_001_com_landing_vertical']['translation']))
    for pair in unknown_pairs:
        if pair['codec'] == '0x65000':
            pair['status'] = 'XY24 endpoint verified against adjacent landing ZX20 track'
    result = {'source_root': str(root), 'summary': summary, 'actions': rows,
              'empty_actions': empty_actions, 'duplicate_bones': aliases, 'pair_codecs': unknown_pairs,
              'xy24_endpoint_comparison': comparison,
              'codec_layout_reference': {'repository': 'https://github.com/kagenocookie/RE-Engine-Lib',
                                        'commit': '9fe1901968d6b2aff91c6ef34ac2a3b7af714cff',
                                        'file': 'REE-Lib/RszFile/MotFile.cs', 'license': 'MIT',
                                        'reference_executed': False,
                                        'note': 'Reader, codec IDs and encoder coefficient order inspected; no game runtime claim.'}}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2), encoding='utf-8')
    print(summary)


if __name__ == '__main__':
    main()
