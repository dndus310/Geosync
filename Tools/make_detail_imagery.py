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
import json
import math
import os
import shutil
import sys
import zipfile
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
import prepare_ngii as ngii  # noqa: E402  (find_inputs, resolve_crs, with_crs)

TILE = 512
KOREA_BOX = (124.0, 33.0, 132.0, 39.6)  # lon/lat box used to guess a missing CRS
WGS84 = CRS.from_epsg(4326)
M_PER_DEG_LAT = 110574.0


def open_inputs(paths, forced_crs, work_dir):
    entries = []
    for p in paths:
        if os.path.isdir(p):
            entries += ngii.find_inputs(p)
        elif p.lower().endswith(".zip"):
            with zipfile.ZipFile(p) as z:
                for member in sorted(z.namelist()):
                    ext = os.path.splitext(member)[1].lower()
                    entries.append(("/vsizip/" + os.path.abspath(p).replace("\\", "/") + "/" + member, ext, None, None))
        else:
            entries.append((p, os.path.splitext(p)[1].lower(), None, None))
    sources = []
    for i, (path, ext, _, _) in enumerate(entries):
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
        vrt = WarpedVRT(ds, crs=WGS84, resampling=Resampling.bilinear, add_alpha=ds.count not in (2, 4))
        w, s, e, n = vrt.bounds
        res_m = abs(ds.res[0]) * (111320.0 if ds.crs.is_geographic else 1.0)
        print(f"use  {path.split('/vsizip/')[-1]}  crs {crs} ({note}), {ds.width} x {ds.height}, {res_m:.2f} m/px")
        sources.append({"vrt": vrt, "bounds": (w, s, e, n), "res_m": res_m, "bands": ds.count})
    return sources


def read_tile(sources, w, s, e, n):
    """RGBA uint8 array of one tile (512 x 512), composited in input order."""
    out = np.zeros((TILE, TILE, 4), np.uint8)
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
        rgb = data[:3] if vrt.count >= 4 else np.repeat(data[:1], 3, axis=0)
        alpha = data[-1]
        if rgb.dtype != np.uint8:  # 16-bit orthophotos: stretch to 8 bits
            hi = np.percentile(rgb[:, alpha > 0], 99.5) if (alpha > 0).any() else 1
            rgb = np.clip(rgb.astype(np.float64) * 255.0 / max(hi, 1), 0, 255).astype(np.uint8)
            alpha = (alpha > 0).astype(np.uint8) * 255
        part = out[py0:py1, px0:px1]
        take = alpha > 0
        part[take, :3] = np.moveaxis(rgb, 0, -1)[take]
        part[take, 3] = alpha.astype(np.uint8)[take]
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("inputs", nargs="+")
    ap.add_argument("--out", type=Path, default=HERE.parent / "Content" / "Imagery" / "Korea")
    ap.add_argument("--crs", default=None, help="coordinate system of inputs that carry none (e.g. EPSG:5186)")
    ap.add_argument("--res-m", type=float, default=None, help="finest metres per pixel (default: the inputs', at least 1)")
    ap.add_argument("--source", dest="label", default=None, help="name and licence, kept in imagery.json")
    ap.add_argument("--max-tiles", type=int, default=60000, help="stop before writing more tiles than this")
    ap.add_argument("--quality", type=int, default=85)
    args = ap.parse_args()

    work = args.out.parent / (args.out.name + ".work")
    work.mkdir(parents=True, exist_ok=True)
    sources = open_inputs(args.inputs, args.crs, str(work))
    if not sources:
        print("error: no usable raster in the inputs", file=sys.stderr)
        return 2

    w = min(s["bounds"][0] for s in sources)
    s_ = min(s["bounds"][1] for s in sources)
    e = max(s["bounds"][2] for s in sources)
    n = max(s["bounds"][3] for s in sources)
    # A transparent margin (2 % a side, several pixels even at level 0): Cesium stretches a layer's outermost
    # pixels over the rest of the globe tile it lies on, so they must be see-through.
    mx, my = (e - w) * 0.02, (n - s_) * 0.02
    w, s_, e, n = w - mx, s_ - my, e + mx, n + my
    lat0 = math.radians((s_ + n) / 2)
    width_m = (e - w) * M_PER_DEG_LAT * math.cos(lat0)
    height_m = (n - s_) * M_PER_DEG_LAT
    root_x = max(1, round(width_m / height_m)) if width_m >= height_m else 1
    root_y = max(1, round(height_m / width_m)) if height_m > width_m else 1
    res_m = args.res_m or max(1.0, min(src["res_m"] for src in sources))
    max_level = max(0, math.ceil(math.log2(width_m / (root_x * TILE * res_m))))
    total = sum((root_x << z) * (root_y << z) for z in range(max_level + 1))
    print(f"rectangle W {w:.5f} S {s_:.5f} E {e:.5f} N {n:.5f} ({width_m / 1000:.1f} x {height_m / 1000:.1f} km), "
          f"root {root_x} x {root_y}, levels 0-{max_level} ({res_m:.2f} m/px), {total} tiles")
    if total > args.max_tiles:
        print(f"error: {total} tiles is more than --max-tiles {args.max_tiles}; raise it or use a coarser --res-m",
              file=sys.stderr)
        return 3

    out = args.out
    if out.exists():
        for child in out.iterdir():
            if child.is_dir() and child.name.isdigit():
                shutil.rmtree(child)
    out.mkdir(parents=True, exist_ok=True)

    def tile_path(z, x, y):
        return out / str(z) / str(x) / f"{y}.webp"

    def save(img, z, x, y):
        p = tile_path(z, x, y)
        p.parent.mkdir(parents=True, exist_ok=True)
        img.save(p, "WEBP", quality=args.quality, method=4)

    # Finest level from the inputs, then each coarser level from its four children.
    z = max_level
    nx, ny = root_x << z, root_y << z
    dx, dy = (e - w) / nx, (n - s_) / ny
    for x in range(nx):
        for y in range(ny):
            tn = n - y * dy
            save(Image.fromarray(read_tile(sources, w + x * dx, tn - dy, w + (x + 1) * dx, tn), "RGBA"), z, x, y)
        print(f"\rlevel {z}: column {x + 1}/{nx}", end="")
    print()
    for z in range(max_level - 1, -1, -1):
        nx, ny = root_x << z, root_y << z
        for x in range(nx):
            for y in range(ny):
                big = Image.new("RGBA", (TILE * 2, TILE * 2))
                for cx in (0, 1):
                    for cy in (0, 1):
                        with Image.open(tile_path(z + 1, 2 * x + cx, 2 * y + cy)) as child:
                            big.paste(child.convert("RGBA"), (cx * TILE, cy * TILE))
                save(big.resize((TILE, TILE), Image.LANCZOS), z, x, y)
        print(f"level {z}: {nx} x {ny} tiles")

    info = {
        "format": "webp",
        "tileSize": TILE,
        "rootTilesX": root_x,
        "rootTilesY": root_y,
        "maxLevel": max_level,
        "rectangle": [w, s_, e, n],
        "yOrigin": "north",
        "resolutionM": res_m,
        "source": args.label or ", ".join(Path(p).name for p in args.inputs),
    }
    (out / "imagery.json").write_text(json.dumps(info, indent=2) + "\n", encoding="utf-8")
    shutil.rmtree(work, ignore_errors=True)
    size = sum(p.stat().st_size for p in out.rglob("*.webp"))
    print(f"{total} tiles, {size / 1e6:.1f} MB -> {out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
