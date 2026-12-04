"""Compare RE9 native graph snapshots against the BHVT and exact RSZ16 source records."""
import argparse
from collections import Counter
import json
from pathlib import Path
import struct

from motfsm_sections_oracle import bhvt_sections


class Cursor:
    def __init__(self, data, start, end):
        self.data, self.pos, self.end = data, start, end

    def take(self, fmt):
        size = struct.calcsize("<" + fmt)
        assert self.pos + size <= self.end
        result = struct.unpack_from("<" + fmt, self.data, self.pos)
        self.pos += size
        return result

    def word(self):
        return self.take("I")[0]

    def columns(self, width):
        n = self.word()
        return list(zip(*(self.take(f"{n}I") for _ in range(width))))

    def words(self):
        return list(self.take(f"{self.word()}I"))

    def states(self, entry):
        n = self.word()
        events = [self.words() for _ in range(n)]
        cols = [self.take(f"{n}I") for _ in range(3 if entry else 5)]
        for i, event in enumerate(events):
            edge = dict(condition=cols[1][i], events=event)
            if entry:
                edge["start"] = [cols[0][i], cols[2][i]]
            else:
                edge.update(target=[cols[0][i], cols[3][i]], mapId=cols[2][i], attributes=cols[4][i])
            yield edge


def wide(data, offset, end):
    cursor = Cursor(data, offset, end)
    while cursor.take("H")[0]:
        pass
    return data[offset:cursor.pos-2].decode("utf-16-le")


def check_rsz(data, start, limit, section, schema):
    def read(fmt, pos):
        return struct.unpack_from("<" + fmt, data, pos)
    magic, ver, objects, count, users, info, body, table = read("4I4Q",start)
    assert (magic,ver)==(0x5a5352,16) and list(read(f"{objects}I",start+48))==section["objects"]
    assert len(section["instances"])==count
    paths={}
    for i in range(users):
        ix,_,p=read("IIQ",start+table+16*i)
        paths[ix]=wide(data,start+p,limit).lstrip("@").lower()
    c=Cursor(data,start+body,limit)
    for i,inst in enumerate(section["instances"]):
        t,crc=read("II",start+info+8*i)
        declared=schema[f"{t:x}"]
        assert int(inst["crc"],16)==crc==int(declared["crc"],16) and int(inst["typeId"],16)==t
        assert inst["type"]==declared["name"] and c.pos==inst["offset"]
        if i in paths:
            assert inst["userdata"]==paths[i]
        else:
            for field in declared["fields"]:
                align,size,kind,arr=(field[k] for k in ("align","size","type","array"))
                a=4 if arr else align
                c.pos=(c.pos+a-1)//a*a
                n=c.word() if arr else 1
                if n:
                    c.pos=(c.pos+align-1)//align*align
                vals=[]
                for _ in range(n):
                    fmt={"Object":"I","UserData":"I","Bool":"?","F32":"f","S32":"i","U32":"I","U8":"B","S8":"b","S16":"h","U64":"Q","S64":"q"}.get(kind)
                    if fmt:
                        v=c.take(fmt)[0]
                        if kind in ("U64","S64"):
                            v=str(v)
                    elif kind in ("String","Resource"):
                        c.pos=(c.pos+3)//4*4
                        length=c.word()
                        raw=c.take(f"{2*length}s")[0]
                        v=raw.decode("utf-16-le").split("\0")[0]
                        if kind=="Resource":
                            v=v.lstrip("@").lower()
                    else:
                        v=c.take(f"{size}s")[0].hex()
                    vals.append(v)
                assert inst["fields"][field["name"]]==(vals if arr else vals[0]), (kind,field["name"],vals)
        assert c.pos==inst["end"]
    assert limit-c.pos<=15 and not any(data[c.pos:limit])


def check(row, schema):
    data = Path(row["path"]).read_bytes()
    graph = json.loads(Path(row["snapshot"]).read_bytes())
    def read(fmt, pos):
        return struct.unpack_from("<" + fmt, data, pos)
    tree, end = 0, len(data)
    if row["type"] == "motfsm2":
        tree, maps, records = read("3Q", 16)
        end = tree + read("I", read("Q", 48)[0])[0]
        for name, start, count, width in zip(("transitionMap", "transitionDataWords"), (maps, records), read("II", 56), (2, 10)):
            assert graph[name] == [list(read(f"{width}I", start + i*4*width)) for i in range(count)]
    offsets = [tree+x for x in read("18Q", tree+12)]
    c = Cursor(data, offsets[0], offsets[1])
    assert c.word() == len(graph["nodes"])
    for node in graph["nodes"]:
        low, high, idx, pl, ph = c.take("5I")
        assert node["id"] == [low, high] and node["parent"] == [pl, ph]
        assert node["name"] == wide(data, offsets[12]+4+idx*2, offsets[13])
        assert node["children"] == [list(r) for r in c.columns(3)]
        assert node["selector"] == c.take("i")[0] and node["selectorCallers"] == c.words()
        assert node["selectorCondition"] == c.word() and node["actions"] == [list(r) for r in c.columns(2)]
        priority, attr, flags = c.take("iHH")
        assert (node["priority"], node["attributes"], node["workFlags"]) == (priority, attr, flags)
        if attr & 32:
            assert c.take("II") == (node["nameHash"], node["fullNameHash"]) and c.words() == node["tags"]
            assert c.take("BB") == (node["branch"],node["end"])
        assert list(c.states(False)) == node["states"] and list(c.states(True)) == node["transitions"]
        assert node["allStates"] == ([] if attr & 4 else [list(r) for r in c.columns(5)])
        ref, = c.take("i")
        assert ref == node["referenceTreeIndex"]
        if attr & 4:
            assert node["referenceTree"] == wide(data, offsets[13]+8+ref*2,offsets[14]).lstrip("@").lower()
    assert c.words() == graph["actionObjectTable"] and c.words() == graph["staticActionObjectTable"]
    for name, section in graph["sections"].items():
        start = tree + graph["bhvtHeader"][name]
        limit = min([end] + [x for x in offsets if x > start])
        check_rsz(data, start, limit, section, schema)
    c=Cursor(data,offsets[13],offsets[14])
    count=c.word()
    paths=[]
    if count:
        length=c.word()
        paths=c.take(f"{length*2}s")[0].decode("utf-16-le").split("\0")[:-1]
    assert len(paths)==count and paths==graph["resourcePathPool"]
    for node in graph["nodes"]:
        assert len(node["actions"]) == len(node["actionReferences"])
        for action, ref in zip(node["actions"], node["actionReferences"]):
            section = graph["sections"][ref["section"]]
            assert section["objects"][ref["objectIndex"]] == ref["instanceIndex"]
            assert section["instances"][ref["instanceIndex"]]["fields"]["ID"] == action[0]
    aux=bhvt_sections(data[tree:end])
    assert aux==graph["decodedSections"]
    for name,raw in graph["uninterpretedSections"].items():
        pos=tree+graph["bhvtHeader"][name]
        stop=min([end]+[x for x in offsets if x>pos])
        assert data[pos:stop].hex()==raw["data"]


def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ("manifest","dump","output"):
        p.add_argument(key,type=Path)
    args=p.parse_args()
    schema=json.loads(args.dump.read_bytes())
    results=[]
    for row in json.loads(args.manifest.read_bytes())["files"]:
        if "reject" in row:
            continue
        try:
            check(row,schema)
            error=None
        except (AssertionError,KeyError,ValueError,struct.error) as ex:
            import traceback
            error=traceback.format_exc(limit=2)
        results.append(dict(path=row["path"],error=error))
    for row in json.loads(args.manifest.read_bytes()).get("externalUsers", []):
        try:
            data = Path(row["path"]).read_bytes()
            graph = json.loads(Path(row["snapshot"]).read_bytes())
            offset = struct.unpack_from("<Q", data, 32)[0]
            check_rsz(data, offset, len(data), graph, schema)
            count, = struct.unpack_from("<I", data, 4)
            table, = struct.unpack_from("<Q", data, 16)
            paths = [wide(data, struct.unpack_from("<Q", data, table+8*i)[0], offset) for i in range(count)]
            assert paths == graph["resourcePathPool"]
            error = None
        except (AssertionError, KeyError, ValueError, struct.error) as ex:
            import traceback
            error = traceback.format_exc(limit=2)
        results.append(dict(path=row["path"],error=error))
    args.output.write_text(json.dumps(results,indent=1),encoding="utf8")
    print(Counter("failed" if r["error"] else "passed" for r in results))
    if any(r["error"] for r in results):
        raise SystemExit(1)


if __name__=="__main__":
    main()
