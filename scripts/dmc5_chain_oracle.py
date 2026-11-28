"""Generate independent DMC5 CHAIN.21 or RE4 CHAIN.53 expectations for RE2UE.Formats.ChainSourceOracle."""

import argparse
import contextlib
import io
import json
from pathlib import Path
import sys


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source_root", type=Path, help="Root of the extracted game files")
    parser.add_argument("chain_editor", type=Path, help="NSACloud/RE-Chain-Editor checkout (54ed5d4)")
    parser.add_argument("output", type=Path)
    parser.add_argument("--game", choices=("DMC5", "RE4"), default="DMC5")
    args = parser.parse_args()
    version, expected_count = (21, 199) if args.game == "DMC5" else (53, 177)

    sys.path.insert(0, str(args.chain_editor.resolve()))
    from modules.file_re_chain import ChainFile

    files = []
    for path in sorted(args.source_root.rglob(f"*.chain.{version}")):
        chain = ChainFile()
        with path.open("rb") as source, contextlib.redirect_stdout(io.StringIO()):
            chain.read(source)
        if chain.Header.version != version:
            raise ValueError(f"{path}: expected internal CHAIN version {version}")
        files.append({
            "path": path.resolve().as_posix(),
            "settings": chain.ChainSettingsList,
            "groups": chain.ChainGroupList,
            "collisions": chain.ChainCollisionList,
            "links": chain.ChainLinkList,
        })

    if len(files) != expected_count:
        raise ValueError(f"Expected {expected_count} CHAIN.{version} files for this build, found {len(files)}")
    with args.output.open("w", encoding="utf-8") as output:
        json.dump({"game": args.game, "files": files, "failures": []}, output, default=vars)


if __name__ == "__main__":
    main()
