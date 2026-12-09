"""Cuts georeferenced pictures of part of Korea (NGII orthophotos, for example) into a sharp imagery layer that
the area editor drapes over its Earth picture.

    Tools/.venv/Scripts/python.exe -I Tools/make_detail_imagery.py <folder|file|zip> [...] [--out Content/Imagery/Korea]
        [--crs EPSG:5186] [--res-m 2] [--source "name, licence"] [--max-tiles 60000]

Input: any rasters GDAL reads (GeoTIFF, .tif + .tfw world file, .img, ...), also inside .zip files, as the
NGII map platform (map.ngii.go.kr) hands them out. A file without a coordinate system gets --crs, or else the
first Korean system (EPSG:5186, 5179, 5181, ...) that puts it in Korea, as Tools/terrain/prepare_ngii.py does.

Output (default Content/Imagery/Korea, staged into packaged builds as-is):

    imagery.json        tiling scheme and the covered rectangle, read by AGeoAreaEditorGameMode
    {z}/{x}/{y}.webp    geographic tiles of 512 px over the inputs' own rectangle, y = 0 at the north edge,
                        transparent where there is no picture (the Earth picture shows through)

Levels go down to --res-m metres per pixel (default: the inputs' own resolution, not finer than 1 m). Nothing is
uploaded: the game reads the tiles from disk. NGII data stays on this PC (see ATTRIBUTION in prepare_ngii.py).
"""

import argparse
import math
import os
import shutil
import sys
import zipfile
from dataclasses import dataclass
from pathlib import Path

import numpy as np
import rasterio
from PIL import Image
from rasterio.crs import CRS
from rasterio.enums import Resampling
from rasterio.vrt import WarpedVRT
from rasterio.windows import Window, from_bounds

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE / "terrain"))
sys.path.insert(0, str(HERE))  # `python -I` leaves the script's folder off the path
import geosync_paths as gp  # noqa: E402
import imagery_tiles as tiles  # noqa: E402
import prepare_ngii as ngii  # noqa: E402  (find_inputs, resolve_crs, with_crs)
import terrain_common as tc  # noqa: E402

DEFAULT_OUT = Path(gp.project_path(*gp.KOREA_IMAGERY_PARTS))
DEFAULT_MAX_TILES = 60000
DEFAULT_QUALITY = 85
FORMAT = tiles.WEBP
TILE = tiles.TILE_SIZE
KOREA_BOX = tc.KOREA_LONLAT_BOX  # lon/lat box used to guess a missing CRS
WGS84 = CRS.from_epsg(tc.EPSG_WGS84)

WORK_SUFFIX = ".work"
M_PER_DEG_LAT = 110574.0      # for the layer's size on the ground
M_PER_DEG_EQUATOR = 111320.0  # for the pixel size of an input in degrees
MARGIN_FRACTION = 0.02        # transparent margin, of the rectangle's width and height, on every side
MIN_RES_M = 1.0               # the default finest level is not finer than this
STRETCH_PERCENTILE = 99.5     # 16-bit inputs: this percentile becomes white
RGBA_BANDS = 4
ALPHA_BAND_COUNTS = (2, 4)    # inputs with this many bands carry their own alpha

EXIT_OK = 0
EXIT_NO_RASTER = 2
EXIT_TOO_MANY_TILES = 3


def parse_args(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inputs", nargs="+")
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT)
    ap.add_argument("--crs", default=None, help="coordinate system of inputs that carry none (e.g. EPSG:5186)")
    ap.add_argument("--res-m", type=float, default=None, help="finest metres per pixel (default: the inputs', at least 1)")
    ap.add_argument("--source", dest="label", default=None, help="name and licence, kept in imagery.json")
    ap.add_argument("--max-tiles", type=int, default=DEFAULT_MAX_TILES, help="stop before writing more tiles than this")
    ap.add_argument("--quality", type=int, default=DEFAULT_QUALITY)
    return ap.parse_args(argv)


# ---------------------------------------------------------------- inputs

def list_entries(paths):
    """(path GDAL can open, extension, ...) for folders, zip files and single files, as prepare_ngii lists them."""
    entries = []
    for p in paths:
        if os.path.isdir(p):
            entries += ngii.find_inputs(p)
        elif p.lower().endswith(ngii.ZIP_EXT):
            with zipfile.ZipFile(p) as z:
                for member in sorted(z.namelist()):
                    ext = os.path.splitext(member)[1].lower()
                    entries.append((ngii.VSIZIP + os.path.abspath(p).replace("\\", "/") + "/" + member, ext, None, None))
        else:
            entries.append((p, os.path.splitext(p)[1].lower(), None, None))
    return entries


def open_inputs(paths, forced_crs, work_dir):
    """Every usable raster as a lon/lat view with alpha: {"vrt", "bounds" (w, s, e, n), "res_m", "bands"}."""
    sources = []
    for i, (path, ext, _, _) in enumerate(list_entries(paths)):
        if ext not in ngii.RASTER_EXT:
            continue
        try:
            ds = rasterio.open(path)
        except Exception as ex:
            print(f"skip {path}: {str(ex)[:120]}")
            continue
        crs, note = ngii.resolve_crs(ds.crs, tuple(ds.bounds), forced_crs, KOREA_BOX)
        if crs is None:
            print(f"skip {path}: {note}")
            ds.close()
            continue
        if ds.crs is None:
            ds = ngii.with_crs(ds, CRS.from_user_input(crs), os.path.join(work_dir, f"src_{i:04d}.vrt"))
        vrt = WarpedVRT(ds, crs=WGS84, resampling=Resampling.bilinear, add_alpha=ds.count not in ALPHA_BAND_COUNTS)
        w, s, e, n = vrt.bounds
        res_m = abs(ds.res[0]) * (M_PER_DEG_EQUATOR if ds.crs.is_geographic else 1.0)
        print(f"use  {path.split(ngii.VSIZIP)[-1]}  crs {crs} ({note}), {ds.width} x {ds.height}, {res_m:.2f} m/px")
        sources.append({"vrt": vrt, "bounds": (w, s, e, n), "res_m": res_m, "bands": ds.count})
    return sources


def to_rgb8(rgb, alpha):
    """8-bit colour and alpha; 16-bit orthophotos are stretched."""
    if rgb.dtype == np.uint8:
        return rgb, alpha
    hi = np.percentile(rgb[:, alpha > 0], STRETCH_PERCENTILE) if (alpha > 0).any() else 1
    rgb = np.clip(rgb.astype(np.float64) * 255.0 / max(hi, 1), 0, 255).astype(np.uint8)
    return rgb, (alpha > 0).astype(np.uint8) * 255


def read_tile(sources, w, s, e, n):
    """RGBA uint8 array of one tile (512 x 512), composited in input order."""
    out = np.zeros((TILE, TILE, RGBA_BANDS), np.uint8)
    for src in sources:
        bw, bs, be, bn = src["bounds"]
        if be <= w or bw >= e or bn <= s or bs >= n:
            continue
        vrt = src["vrt"]
        # The part of the tile this input covers (a warped input cannot be read past its edges).
        iw, is_, ie, in_ = max(w, bw), max(s, bs), min(e, be), min(n, bn)
        px0, px1 = round((iw - w) / (e - w) * TILE), round((ie - w) / (e - w) * TILE)
        py0, py1 = round((n - in_) / (n - s) * TILE), round((n - is_) / (n - s) * TILE)
        if px1 <= px0 or py1 <= py0:
            continue
        win = from_bounds(iw, is_, ie, in_, transform=vrt.transform).intersection(Window(0, 0, vrt.width, vrt.height))
        data = vrt.read(window=win, out_shape=(vrt.count, py1 - py0, px1 - px0), resampling=Resampling.bilinear)
        rgb = data[:3] if vrt.count >= RGBA_BANDS else np.repeat(data[:1], 3, axis=0)
        rgb, alpha = to_rgb8(rgb, data[-1])
        part = out[py0:py1, px0:px1]
        take = alpha > 0
        part[take, :3] = np.moveaxis(rgb, 0, -1)[take]
        part[take, 3] = alpha.astype(np.uint8)[take]
    return out


# ---------------------------------------------------------------- the layer

@dataclass(frozen=True)
class LayerPlan:
    """The rectangle (degrees, margin included) and the tile pyramid over it."""
    w: float
    s: float
    e: float
    n: float
    width_m: float
    height_m: float
    root_x: int
    root_y: int
    res_m: float
    max_level: int

    @property
    def total(self):
        return tiles.tile_count(self.root_x, self.root_y, self.max_level)

    def describe(self):
        return (f"rectangle W {self.w:.5f} S {self.s:.5f} E {self.e:.5f} N {self.n:.5f} "
                f"({self.width_m / 1000:.1f} x {self.height_m / 1000:.1f} km), "
                f"root {self.root_x} x {self.root_y}, levels 0-{self.max_level} ({self.res_m:.2f} m/px), {self.total} tiles")


def plan_layer(sources, res_m_option) -> LayerPlan:
    w = min(s["bounds"][0] for s in sources)
    s_ = min(s["bounds"][1] for s in sources)
    e = max(s["bounds"][2] for s in sources)
    n = max(s["bounds"][3] for s in sources)
    # A transparent margin (2 % a side, several pixels even at level 0): Cesium stretches a layer's outermost
    # pixels over the rest of the globe tile it lies on, so they must be see-through.
    mx, my = (e - w) * MARGIN_FRACTION, (n - s_) * MARGIN_FRACTION
    w, s_, e, n = w - mx, s_ - my, e + mx, n + my
    lat0 = math.radians((s_ + n) / 2)
    width_m = (e - w) * M_PER_DEG_LAT * math.cos(lat0)
    height_m = (n - s_) * M_PER_DEG_LAT
    root_x = max(1, round(width_m / height_m)) if width_m >= height_m else 1
    root_y = max(1, round(height_m / width_m)) if height_m > width_m else 1
    res_m = res_m_option or max(MIN_RES_M, min(src["res_m"] for src in sources))
    max_level = max(0, math.ceil(math.log2(width_m / (root_x * TILE * res_m))))
    return LayerPlan(w, s_, e, n, width_m, height_m, root_x, root_y, res_m, max_level)


def write_finest_level(sources, plan: LayerPlan, out: Path, quality):
    """The finest level, straight from the inputs."""
    z = plan.max_level
    nx, ny = tiles.tiles_across(plan.root_x, plan.root_y, z)
    dx, dy = (plan.e - plan.w) / nx, (plan.n - plan.s) / ny
    for x in range(nx):
        for y in range(ny):
            tn = plan.n - y * dy
            rgba = read_tile(sources, plan.w + x * dx, tn - dy, plan.w + (x + 1) * dx, tn)
            tiles.save_tile(Image.fromarray(rgba, "RGBA"), out, FORMAT, z, x, y, quality)
        print(f"\rlevel {z}: column {x + 1}/{nx}", end="")
    print()


def write_coarser_levels(plan: LayerPlan, out: Path, quality):
    """Each coarser level from its four children."""
    for z in range(plan.max_level - 1, -1, -1):
        nx, ny = tiles.tiles_across(plan.root_x, plan.root_y, z)
        for x in range(nx):
            for y in range(ny):
                big = Image.new("RGBA", (TILE * 2, TILE * 2))
                for cx in (0, 1):
                    for cy in (0, 1):
                        with Image.open(tiles.tile_path(out, FORMAT, z + 1, 2 * x + cx, 2 * y + cy)) as child:
                            big.paste(child.convert("RGBA"), (cx * TILE, cy * TILE))
                tiles.save_tile(big.resize((TILE, TILE), Image.LANCZOS), out, FORMAT, z, x, y, quality)
        print(f"level {z}: {nx} x {ny} tiles")


def manifest(plan: LayerPlan, source) -> dict:
    return {
        tiles.KEY_FORMAT: FORMAT.extension,
        tiles.KEY_TILE_SIZE: TILE,
        tiles.KEY_ROOT_TILES_X: plan.root_x,
        tiles.KEY_ROOT_TILES_Y: plan.root_y,
        tiles.KEY_MAX_LEVEL: plan.max_level,
        tiles.KEY_RECTANGLE: [plan.w, plan.s, plan.e, plan.n],
        tiles.KEY_Y_ORIGIN: tiles.Y_ORIGIN_NORTH,
        tiles.KEY_RESOLUTION_M: plan.res_m,
        tiles.KEY_SOURCE: source,
    }


def main(argv=None) -> int:
    args = parse_args(argv)
    work = args.out.parent / (args.out.name + WORK_SUFFIX)
    work.mkdir(parents=True, exist_ok=True)
    sources = open_inputs(args.inputs, args.crs, str(work))
    if not sources:
        print("error: no usable raster in the inputs", file=sys.stderr)
        return EXIT_NO_RASTER

    plan = plan_layer(sources, args.res_m)
    print(plan.describe())
    if plan.total > args.max_tiles:
        print(f"error: {plan.total} tiles is more than --max-tiles {args.max_tiles}; raise it or use a coarser --res-m",
              file=sys.stderr)
        return EXIT_TOO_MANY_TILES

    out = args.out
    tiles.clear_levels(out)
    write_finest_level(sources, plan, out, args.quality)
    write_coarser_levels(plan, out, args.quality)
    tiles.write_manifest(out, manifest(plan, args.label or ", ".join(Path(p).name for p in args.inputs)))
    shutil.rmtree(work, ignore_errors=True)
    size = tiles.tiles_bytes(out, FORMAT)
    print(f"{plan.total} tiles, {size / 1e6:.1f} MB -> {out}")
    return EXIT_OK


if __name__ == "__main__":
    sys.exit(main())
