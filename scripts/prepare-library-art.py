"""Rebuild the two installer PNGs per game from the recorded official images.

Requires Pillow. Downloads are cached under Saved/OfficialLibraryArt/originals.
Run from any directory: python scripts/prepare-library-art.py
Rebuild only detail images: python scripts/prepare-library-art.py --role Screenshot
"""
import argparse
import hashlib
import json
from pathlib import Path
from urllib.parse import quote, urlsplit, urlunsplit
from urllib.request import Request, urlopen

from PIL import Image


root = Path(__file__).resolve().parents[1]
output = root / "Resources/Libraries"
cache = root / "Saved/OfficialLibraryArt/originals"
cache.mkdir(parents=True, exist_ok=True)
manifest = json.loads((output / "sources.json").read_text(encoding="utf-8"))
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--role", choices=("Thumbnail", "Screenshot"))
args = parser.parse_args()

for game, source in manifest["games"].items():
    for role in ((args.role,) if args.role else ("Thumbnail", "Screenshot")):
        spec = source[role]
        # Include the source hash so changing artwork does not reuse an older download.
        original = cache / f"{game}_{role}_{spec['sha256']}.jpg"
        if not original.exists():
            url = urlsplit(spec["url"])
            encoded = urlunsplit((url.scheme, url.netloc, quote(url.path), url.query, url.fragment))
            with urlopen(Request(encoded, headers={"User-Agent": "Mozilla/5.0"}), timeout=30) as response:
                original.write_bytes(response.read())
        digest = hashlib.sha256(original.read_bytes()).hexdigest()
        if digest != spec["sha256"]:
            raise ValueError(f"Official source changed: {game} {role}; review before recropping")
        with Image.open(original) as image:
            left, top, right, bottom = spec["crop"]
            if not (0 <= left < right <= image.width and 0 <= top < bottom <= image.height):
                raise ValueError(f"Crop outside source image: {game} {role}")
            image = image.convert("RGB").crop(spec["crop"])
            if image.size != tuple(spec["size"]):
                image = image.resize(spec["size"], Image.Resampling.LANCZOS)
            image.save(output / f"{game}_{role}.png", optimize=True)
        print(f"{game}_{role}.png")
