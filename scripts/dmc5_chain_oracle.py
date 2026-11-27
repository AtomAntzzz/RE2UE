"""Generate independent DMC5 CHAIN.21 expectations for RE2UE.Formats.ChainSourceOracle."""

import argparse
import contextlib
import io
import json
from pathlib import Path
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source_root", type=Path, help="Extracted DMC5 build 24901913 root")
    parser.add_argument("chain_editor", type=Path, help="NSACloud/RE-Chain-Editor checkout (54ed5d4)")
    parser.add_argument("output", type=Path)
    args = parser.parse_args()

    sys.path.insert(0, str(args.chain_editor.resolve()))
    from modules.file_re_chain import ChainFile

    files = []
    for path in sorted(args.source_root.rglob("*.chain.21")):
        chain = ChainFile()
        with path.open("rb") as source, contextlib.redirect_stdout(io.StringIO()):
            chain.read(source)
        files.append({
            "path": path.resolve().as_posix(),
            "settings": chain.ChainSettingsList,
            "groups": chain.ChainGroupList,
            "collisions": chain.ChainCollisionList,
            "links": chain.ChainLinkList,
        })

    if len(files) != 199:
        raise ValueError(f"Expected 199 CHAIN.21 files for this build, found {len(files)}")
    with args.output.open("w", encoding="utf-8") as output:
        json.dump({"game": "DMC5", "files": files, "failures": []}, output, default=vars)


if __name__ == "__main__":
    main()
