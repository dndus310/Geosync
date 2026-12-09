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
import math
import sys
from pathlib import Path

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parent))  # `python -I` leaves the script's folder off the path
import geosync_paths as gp  # noqa: E402
import imagery_tiles as tiles  # noqa: E402

DEFAULT_OUT = Path(gp.project_path(*gp.EARTH_IMAGERY_PARTS))
DEFAULT_QUALITY = 88
FORMAT = tiles.JPEG
TILE = tiles.TILE_SIZE
ROOT_X, ROOT_Y = 2, 1          # plate carree: the whole Earth is two square tiles side by side
ASPECT = ROOT_X // ROOT_Y      # width / height of the picture
ASPECT_TOLERANCE_PX = 2

EXIT_OK = 0
EXIT_NOT_WHOLE_EARTH = 2


class NotWholeEarth(ValueError):
    pass


def parse_args(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("source", type=Path)
    ap.add_argument("out", type=Path, nargs="?", default=DEFAULT_OUT)
    ap.add_argument("--source", dest="label", default=None, help="name and licence of the picture, kept in imagery.json")
    ap.add_argument("--quality", type=int, default=DEFAULT_QUALITY)
    return ap.parse_args(argv)


def load_whole_earth(path: Path):
    """The picture as RGB. Raises NotWholeEarth when it is not 2:1."""
    Image.MAX_IMAGE_PIXELS = None  # whole-Earth pictures are large on purpose
    img = Image.open(path).convert("RGB")
    w, h = img.size
    if abs(w - ASPECT * h) > ASPECT_TOLERANCE_PX:
        raise NotWholeEarth(f"{path} is {w} x {h}; a whole-Earth plate carree picture is 2:1")
    return img


def max_level_for(width_px: int) -> int:
    """The finest level that does not upscale a picture this wide."""
    return max(0, int(math.floor(math.log2(width_px / (ROOT_X * TILE)))))


def level_image(img, z):
    """The picture at the size of level z."""
    nx, ny = tiles.tiles_across(ROOT_X, ROOT_Y, z)
    size = (nx * TILE, ny * TILE)
    return img.resize(size, Image.LANCZOS) if size != img.size else img


def write_level(img, out: Path, z, quality) -> int:
    """Cuts level z into tiles. Returns how many were written."""
    nx, ny = tiles.tiles_across(ROOT_X, ROOT_Y, z)
    level = level_image(img, z)
    for x in range(nx):
        for y in range(ny):
            tile = level.crop((x * TILE, y * TILE, (x + 1) * TILE, (y + 1) * TILE))
            tiles.save_tile(tile, out, FORMAT, z, x, y, quality)
    return nx * ny


def manifest(img, max_level, source) -> dict:
    w, h = img.size
    return {
        tiles.KEY_FORMAT: FORMAT.extension,
        tiles.KEY_TILE_SIZE: TILE,
        tiles.KEY_ROOT_TILES_X: ROOT_X,
        tiles.KEY_ROOT_TILES_Y: ROOT_Y,
        tiles.KEY_MAX_LEVEL: max_level,
        tiles.KEY_Y_ORIGIN: tiles.Y_ORIGIN_NORTH,
        tiles.KEY_SOURCE_SIZE: [w, h],
        tiles.KEY_SOURCE: source,
    }


def main(argv=None) -> int:
    args = parse_args(argv)
    try:
        img = load_whole_earth(args.source)
    except NotWholeEarth as ex:
        print(f"error: {ex}", file=sys.stderr)
        return EXIT_NOT_WHOLE_EARTH
    max_level = max_level_for(img.size[0])

    out = args.out
    tiles.clear_levels(out)
    count = 0
    for z in range(max_level + 1):
        count += write_level(img, out, z, args.quality)
        print("level %d: %d x %d tiles" % ((z,) + tiles.tiles_across(ROOT_X, ROOT_Y, z)))

    tiles.write_manifest(out, manifest(img, max_level, args.label or args.source.name))
    size = tiles.tiles_bytes(out, FORMAT)
    print(f"{count} tiles, {size / 1e6:.1f} MB, levels 0-{max_level} -> {out}")
    return EXIT_OK


if __name__ == "__main__":
    sys.exit(main())
