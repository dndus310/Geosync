"""The imagery layer folder that make_earth_imagery.py and make_detail_imagery.py write and the area editor reads
(GeoGlobeImagery.cpp): imagery.json plus {z}/{x}/{y}.<format> geographic tiles, y = 0 at the north edge.

Needs Pillow only where a tile is saved. The manifest keys are the contract with the game: do not rename them.
"""

import json
import shutil
from dataclasses import dataclass, field
from pathlib import Path

TILE_SIZE = 512
MANIFEST_NAME = "imagery.json"
MANIFEST_INDENT = 2
Y_ORIGIN_NORTH = "north"

# imagery.json keys
KEY_FORMAT = "format"
KEY_TILE_SIZE = "tileSize"
KEY_ROOT_TILES_X = "rootTilesX"
KEY_ROOT_TILES_Y = "rootTilesY"
KEY_MAX_LEVEL = "maxLevel"
KEY_Y_ORIGIN = "yOrigin"
KEY_SOURCE = "source"
KEY_SOURCE_SIZE = "sourceSize"     # whole-Earth layer: pixels of the picture it was cut from
KEY_RECTANGLE = "rectangle"        # partial layer: [west, south, east, north] in degrees
KEY_RESOLUTION_M = "resolutionM"   # partial layer: metres per pixel at the finest level


@dataclass(frozen=True)
class TileFormat:
    """How one kind of tile file is written. `extension` is also the "format" in imagery.json."""
    extension: str
    pil_format: str
    save_options: dict = field(default_factory=dict)  # besides quality

    def save(self, image, path, quality):
        image.save(path, self.pil_format, quality=quality, **self.save_options)


JPEG = TileFormat("jpg", "JPEG", {"optimize": True})   # opaque layers
WEBP = TileFormat("webp", "WEBP", {"method": 4})       # layers with transparency


def tiles_across(root_x, root_y, level):
    """(columns, rows) of a level."""
    return root_x << level, root_y << level


def tile_count(root_x, root_y, max_level):
    return sum((root_x << z) * (root_y << z) for z in range(max_level + 1))


def tile_path(out: Path, fmt: TileFormat, z, x, y) -> Path:
    return out / str(z) / str(x) / f"{y}.{fmt.extension}"


def save_tile(image, out: Path, fmt: TileFormat, z, x, y, quality):
    path = tile_path(out, fmt, z, x, y)
    path.parent.mkdir(parents=True, exist_ok=True)
    fmt.save(image, path, quality)


def clear_levels(out: Path):
    """Removes the level folders of an earlier run (0, 1, ...) and leaves anything else in the folder."""
    if out.exists():
        for child in out.iterdir():
            if child.is_dir() and child.name.isdigit():
                shutil.rmtree(child)
    out.mkdir(parents=True, exist_ok=True)


def write_manifest(out: Path, info: dict):
    (out / MANIFEST_NAME).write_text(json.dumps(info, indent=MANIFEST_INDENT) + "\n", encoding="utf-8")


def tiles_bytes(out: Path, fmt: TileFormat) -> int:
    return sum(p.stat().st_size for p in out.rglob("*." + fmt.extension))
