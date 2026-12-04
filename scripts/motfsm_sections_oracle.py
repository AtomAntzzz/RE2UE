"""Decode DD2 MOTFSM45 auxiliary sections without evaluating their expressions.

Reference layout: REE-Lib 9fe1901968d6b2aff91c6ef34ac2a3b7af714cff,
BhvtFile.cs and UVarFile.cs. All offsets are declared offsets, never scans.
"""
import argparse
import collections
import json
import pathlib
import subprocess

from motion_metadata_oracle import Reader


class SectionReader(Reader):
    def __init__(self, data, minimum):
        super().__init__(data)
        self.minimum = minimum

    def read(self, fmt, offset):
        assert offset >= self.minimum, (offset, self.minimum)
        return super().read(fmt, offset)

    def raw(self, offset, size):
        assert offset >= self.minimum, (offset, self.minimum)
        return super().raw(offset, size)


def sections(data):
    source = Reader(data)
    assert source.read('II', 0) == (45, 0x3273666d)
    tree = source.read('Q', 16)
    length = source.read('I', source.read('Q', 48))
    return bhvt_sections(data[tree:tree + length])


def bhvt_sections(bhvt):
    assert bhvt[:4] == b'BHVT'
    length = len(bhvt)
    offsets = Reader(bhvt).read('18Q', 12)
    result = {}
    for index, name in ((14, 'userdataPaths'), (15, 'variable'), (16, 'baseVariable'), (17, 'referencePrefabGameObjects')):
        begin = offsets[index]
        end = min([length] + [o for o in offsets if o > begin])
        reader = SectionReader(bhvt[:end], begin)
        if index == 15:
            result[name] = reader.uvar(header_offset=begin)
            continue
        count = reader.read('I', begin)
        p = begin + 4
        rows = []
        if index == 14 and count:
            chars = reader.read('I', p)
            p += 4
            pool_end = p + chars * 2
            assert pool_end <= end
            for _ in range(count):
                type_name = reader.string(p)
                p += (len(type_name) + 1) * 2
                path = reader.string(p)
                p += (len(path) + 1) * 2
                assert p <= pool_end
                rows.append(dict(type=type_name, path=path.lower()))
            assert p == pool_end
        elif index == 16:
            headers = [reader.read('Q', p + i * 8) for i in range(count)]
            p += count * 8
            assert all(p <= h < end for h in headers)
            assert all(a < b for a, b in zip(headers, headers[1:]))
            first = headers[0] if headers else end
            assert first - p <= 15 and not any(bhvt[p:first])
            for i, header in enumerate(headers):
                limit = headers[i + 1] if i + 1 < len(headers) else end
                rows.append(SectionReader(bhvt[:limit], header).uvar(header_offset=header))
            result[name] = rows
            continue
        elif index == 17:
            for _ in range(count):
                guid = reader.raw(p, 16)
                size = reader.read('I', p + 16)
                p += 20
                values = [reader.read('i', p + i * 4) for i in range(size)]
                p += size * 4
                rows.append(dict(guid_bytes=guid, values=values))
        assert 0 <= end - p <= 15 and not any(bhvt[p:end]), (name, p, end)
        result[name] = rows
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--source', required=True, type=pathlib.Path)
    parser.add_argument('--output', required=True, type=pathlib.Path)
    args = parser.parse_args()
    paths = subprocess.check_output(['rg', '--files', str(args.source), '-g', '*.motfsm2.45'], text=True).splitlines()
    counts = collections.Counter()
    files = []
    for path in sorted(paths):
        path = pathlib.Path(path)
        decoded = sections(path.read_bytes())
        blocks = [decoded['variable']] + decoded['baseVariable']
        counts['uvar_blocks'] += len(blocks)
        counts['userdata_paths'] += len(decoded['userdataPaths'])
        counts['prefab_references'] += len(decoded['referencePrefabGameObjects'])
        for block in blocks:
            counts['variables'] += len(block['variables'])
            for variable in block['variables']:
                expression = variable['expression']
                if expression:
                    counts['expressions'] += 1
                    counts['nodes'] += len(expression['nodes'])
                    counts['connections'] += len(expression['connections'])
        files.append(dict(path=path.relative_to(args.source).as_posix(), decodedSections=decoded))
    report = dict(files=len(files), statistics=dict(counts), results=files)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding='utf-8')
    print(json.dumps(dict(files=len(files), statistics=dict(counts))))


if __name__ == '__main__':
    main()
