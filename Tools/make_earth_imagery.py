"""Cuts a whole-Earth picture into the tiles the area editor drapes over its globe.

    python -I Tools/make_earth_imagery.py <equirectangular.jpg|png|tif> [out_dir] [--source "name, licence"]

The input is one plate carree (equirectangular) image of the whole Earth, 2:1, west edge at -180 degrees and
north edge at +90 degrees, such as NASA Blue Marble Next Generation (public domain). The output folder
(default Content/Imagery/Earth, staged into packaged builds as-is) gets:

    imagery.json           tiling scheme, read by AGeoAreaEditorGameMode
    {z}/{x}/{y}.jpg        geographic tiles, 2 x 1 root tiles of 512 px, y = 0 at the north edge

Levels go up to the source's own resolution (no upscaling). Nothing is downloaded and nothing leaves the PC.
"""

import argparse
import json
import math
import shutil
import sys
from pathlib import Path

from PIL import Image

TILE = 512
ROOT_X, ROOT_Y = 2, 1


def main() -> int:
    here = Path(__file__).resolve().parent
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("source", type=Path)
    ap.add_argument("out", type=Path, nargs="?", default=here.parent / "Content" / "Imagery" / "Earth")
    ap.add_argument("--source", dest="label", default=None, help="name and licence of the picture, kept in imagery.json")
    ap.add_argument("--quality", type=int, default=88)
    args = ap.parse_args()

    Image.MAX_IMAGE_PIXELS = None  # whole-Earth pictures are large on purpose
    img = Image.open(args.source).convert("RGB")
    w, h = img.size
    if abs(w - 2 * h) > 2:
        print(f"error: {args.source} is {w} x {h}; a whole-Earth plate carree picture is 2:1", file=sys.stderr)
        return 2
    max_level = max(0, int(math.floor(math.log2(w / (ROOT_X * TILE)))))

    out = args.out
    if out.exists():
        for child in out.iterdir():
            if child.is_dir() and child.name.isdigit():
                shutil.rmtree(child)
    out.mkdir(parents=True, exist_ok=True)

    count = 0
    for z in range(max_level + 1):
        nx, ny = ROOT_X << z, ROOT_Y << z
        level = img.resize((nx * TILE, ny * TILE), Image.LANCZOS) if (nx * TILE, ny * TILE) != (w, h) else img
        for x in range(nx):
            col = out / str(z) / str(x)
            col.mkdir(parents=True, exist_ok=True)
            for y in range(ny):
                tile = level.crop((x * TILE, y * TILE, (x + 1) * TILE, (y + 1) * TILE))
                tile.save(col / f"{y}.jpg", quality=args.quality, optimize=True)
                count += 1
        print(f"level {z}: {nx} x {ny} tiles")

    info = {
        "format": "jpg",
        "tileSize": TILE,
        "rootTilesX": ROOT_X,
        "rootTilesY": ROOT_Y,
        "maxLevel": max_level,
        "yOrigin": "north",
        "sourceSize": [w, h],
        "source": args.label or args.source.name,
    }
    (out / "imagery.json").write_text(json.dumps(info, indent=2) + "\n", encoding="utf-8")
    size = sum(p.stat().st_size for p in out.rglob("*.jpg"))
    print(f"{count} tiles, {size / 1e6:.1f} MB, levels 0-{max_level} -> {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
