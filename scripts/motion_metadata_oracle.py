"""Independent RE4/DD2 UVAR3 and JMAP19/29 structural oracle; does not evaluate motion rules.

Layout evidence: REE-Lib UVarFile.cs / JmapFile.cs, MIT, copyright 2025
shadowcookie. All offsets and array extents are checked against actual bytes.
"""
import argparse
import json
import pathlib
import struct
import subprocess


class Reader:
    def __init__(self, data):
        self.data = data

    def read(self, fmt, offset):
        size = struct.calcsize('<' + fmt)
        assert 0 <= offset <= len(self.data) - size, (offset, size)
        values = struct.unpack_from('<' + fmt, self.data, offset)
        return values[0] if len(values) == 1 else values

    def raw(self, offset, size):
        assert 0 <= offset <= len(self.data) - size
        return self.data[offset:offset + size].hex()

    def string(self, offset, wide=True):
        chars = []
        while True:
            c = self.read('H' if wide else 'B', offset)
            if not c:
                return ''.join(chars)
            chars.append(chr(c))
            offset += 2 if wide else 1

    def uvar(self, base=0, header_offset=0):
        ver, magic, strings, data, embeds, hashes, name_hash, count, embed_count = self.read('IIQQQQIhh', base + header_offset)
        assert ver == 3 and magic == 0x72617675 and count >= 0 and embed_count >= 0
        result = dict(format='uvar', version=ver, runtime_evaluated=False, name=self.string(base + strings) if strings else '', name_hash=name_hash, variables=[], embedded=[])
        for i in range(count):
            p = base + data + 48 * i
            name, value, expression, bits, nh = self.read('QQQII', p + 16)
            kind, flags = bits & 0xffffff, bits >> 24
            var = dict(guid_bytes=self.raw(p, 16), name=self.string(base + name) if name else '', type=kind, flags=flags, name_hash=nh, value=None, expression=None)
            if value and kind == 15:
                assert not (flags & 0x40)
                var['value'] = self.string(base + value)
            elif value and kind != 16:
                fmt = {2: 'B', 7: 'i', 8: 'I', 11: 'f'}[kind]
                if flags & 0x40:
                    assert kind in (7, 8, 11)
                    var['value'] = list(self.read(fmt * 3, base + value))
                else:
                    var['value'] = self.read(fmt, base + value)
                    if kind == 2:
                        var['value'] = bool(var['value'])
            if expression:
                p = base + expression
                nodes, links, nc, lc, output = self.read('QQhhh', p)
                assert nc >= 0 and lc >= 0
                ex = dict(output_node_id=output, nodes=[], connections=[], reserved_bytes=self.raw(p + 22, 10))
                for j in range(nc):
                    p = base + nodes + j * 32
                    name, params, reserved, node_id, pc, tail = self.read('QQQhhI', p)
                    assert pc >= 0
                    node = dict(name=self.string(base + name, False), node_id=node_id, reserved_bytes=self.raw(p + 16, 8) + self.raw(p + 28, 4), parameters=[])
                    p = base + params
                    for _ in range(pc):
                        nh, typ = self.read('Ii', p)
                        if typ == 20:
                            ptr = base + self.read('Q', p + 8)
                            val = self.raw(ptr, 16)
                            end = ptr + 16
                        else:
                            val = self.read({6: 'I', 7: 'i', 10: 'f'}[typ], p + 8)
                            end = p + 12
                        aligned = base + ((end - base + 15) & ~15)
                        node['parameters'].append(dict(name_hash=nh, type=typ, value=val, padding_bytes=self.raw(end, aligned - end)))
                        p = aligned
                    ex['nodes'].append(node)
                for j in range(lc):
                    a, b, c, d = self.read('hhhh', base + links + j * 8)
                    ex['connections'].append(dict(target_id=a, input_slot=b, source_id=c, output_slot=d))
                var['expression'] = ex
            result['variables'].append(var)
        for i in range(embed_count):
            offset = self.read('Q', base + embeds + i * 8)
            assert offset >= 48
            result['embedded'].append(self.uvar(base + offset))
        result['hash_table'] = []
        if count:
            guid, indices, names, name_indices = self.read('QQQQ', base + hashes)
            for i in range(count):
                gi, ni = self.read('I', base + indices + 4*i), self.read('I', base + name_indices + 4*i)
                assert gi < count and ni < count
                result['hash_table'].append(dict(guid_bytes=self.raw(base + guid + i*16, 16), guid_index=gi, name_hash=self.read('I', base + names + 4*i), name_index=ni))
        return result

    def jmap(self):
        version, magic = self.read('II', 0)
        assert version in (19, 29) and magic == 0x70616d6a
        if version == 19:
            masks, expressions, extra, ik, sym, skeleton = self.read('6Q', 16)
            symmetry = (sym,)
            flags, count, ik_count = self.read('IHB', 64)
            reserved = self.raw(8, 8) + self.raw(71, 1)
        else:
            masks, expressions, extra, unknown, ik, sym, sym2 = self.read('7Q', 16)
            symmetry = (sym, sym2)
            skeleton = self.read('Q', 104)
            flags, count, ik_count = self.read('IHB', 112)
            reserved = self.raw(8, 8) + self.raw(40, 8) + self.raw(72, 32) + self.raw(119, 1)
        result = dict(format='jmap', version=version, runtime_evaluated=False, attributes=flags, reserved_bytes=reserved, mask_groups=[], joint_expressions=[], extra_joints=[], ik=[], symmetry=[], skeleton_mask=[])
        for i in range(count):
            p = masks + i*32
            hashes, values, weights, group, n = self.read('QQQIH', p)
            row = dict(group_id=group, reserved_bytes=self.raw(p+30, 2), joints=[])
            for j in range(n):
                row['joints'].append(dict(joint_hash=self.read('I', hashes+j*4), mask=self.read('B', values+j), weight=self.read('f', weights+j*4) if weights else None))
            result['mask_groups'].append(row)
        types, lod, offsets, n = self.read('QQQi', expressions)
        assert n == 0, 'No populated expression layout validated in DD2 corpus'
        result['expression_reserved_bytes'] = self.raw(expressions+28, 4)
        if extra:
            items, n = self.read('Qi', extra)
            assert n >= 0
            for i in range(n):
                p = items+i*40
                parent, joint, ph, jh, sh, flags = self.read('QQIIII', p)
                result['extra_joints'].append(dict(parent_name=self.string(parent), joint_name=self.string(joint), parent_hash=ph, joint_hash=jh, symmetry_hash=sh, flags=flags, unknown_bytes=self.raw(p+32, 8)))
        for i in range(ik_count):
            a,b,c,d,e,f = self.read('IIBBBB', ik+i*12)
            result['ik'].append(dict(ik_joint_hash=a, fk_joint_hash=b, type=c, descendant_level=d, direction=e, upvector=f))
        for p in symmetry:
            if not p:
                result['symmetry'].append(None)
                continue
            hashes, maps, n = self.read('QQi', p)
            assert n >= 0
            row = dict(default_flags=list(self.read('BBBB', p+20)), joints=[])
            for i in range(n):
                stride = 2 if version == 19 else 3
                fields = self.read('B' * stride, maps+i*stride)
                joint = dict(joint_hash=self.read('I', hashes+i*4), position_flags=fields[0], rotation_flags=fields[1])
                if stride == 3:
                    joint['unknown_attribute'] = fields[2]
                row['joints'].append(joint)
            result['symmetry'].append(row)
        if skeleton:
            hashes, n = self.read('Qi', skeleton)
            assert n >= 0
            result['skeleton_mask'] = [self.read('I', hashes+i*4) for i in range(n)]
        return result


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--source', required=True)
    parser.add_argument('--output', required=True)
    args = parser.parse_args()
    paths = subprocess.check_output(['rg', '--files', args.source, '-g', '*.uvar.3', '-g', '*.jmap.19', '-g', '*.jmap.29'], text=True).splitlines()
    rows = []
    for path in sorted(paths):
        p = pathlib.Path(path)
        reader = Reader(p.read_bytes())
        rows.append(dict(path=p.relative_to(args.source).as_posix(), data=reader.uvar() if p.name.endswith('.uvar.3') else reader.jmap()))
    out = pathlib.Path(args.output)
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps(rows, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(dict(files=len(rows), uvar=sum(r['data']['format']=='uvar' for r in rows), jmap=sum(r['data']['format']=='jmap' for r in rows))))


if __name__ == '__main__':
    main()
