"""Checks prepare_ngii.py on NGII-like files made from the stand-in data, then runs the whole pipeline on them.

  Tools/.venv/Scripts/python.exe Tools/terrain/test_prepare_ngii.py [--work Saved/Terrain/sim_ngii] [--keep]

The simulated download (made from Copernicus + EGM2008, so it needs fetch_public.py first):
  dem/   four 5 m sheets in EPSG:5186 that overlap by two cells: a GeoTIFF with a CRS, an .img without one
         (zipped, with -9999 fill and no nodata on its inner edges), northing-first "Y X Z" text, an .asc
         without a CRS; plus a sheet near Busan that must be skipped.
  ortho/ two 4 m RGB sheets as .tif + .tfw without a CRS, one of them zipped.
  geoid/ the EGM2008 nodes as "lat lon N" text with a Korean header line.

P-1 DEM mosaic equals the simulated grid, P-2 orthophoto mosaic equals it, P-3 geoid equals EGM2008 at
its nodes, P-4 CRS of the files without one found as EPSG:5186, P-5 the Busan sheet skipped. Then
bake_terrain (2016 quads), make_tiles (--ortho) and verify_tiles run on the prepared files, into the
work folder (the real bake, tiles and DefaultGame.ini are not touched).
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
import zipfile

import numpy as np
import rasterio
from rasterio.crs import CRS
from rasterio.transform import Affine
from rasterio.warp import Resampling, reproject, transform_bounds

import terrain_common as tc

HERE = os.path.dirname(os.path.abspath(__file__))
CRS5186 = CRS.from_epsg(5186)

DEFAULT_WORK = os.path.join(tc.TERRAIN_DIR, "sim_ngii")
RESULT_JSON = os.path.join(tc.TERRAIN_DIR, "prepare_ngii_test.json")
SIM_MARGIN_M = 1500.0     # the simulated sheets reach this far past the region
SIM_SNAP_M = 20           # their outer edge sits on a multiple of this (both pixel sizes divide it)
DEM_RES_M = 5.0
ORTHO_RES_M = 4.0
SHEET_OVERLAP = 2         # cells shared by neighbouring DEM sheets
ORTHO_OVERLAP = 3
SHEET_FILL = -9999.0      # undeclared fill on the .img sheet's inner edges
BUSAN_5186 = (385000, 190000)   # a sheet far outside the region
DEM_TOL_M = 1e-4          # P-1, P-3
EXPECTED_GUESSED = 5      # P-4: files without a CRS (three DEM sheets, two orthophoto sheets)
BAKE_QUADS = 2016
TILE_TEX_PX = 512


def write(path, data, transform, crs, driver="GTiff", nodata=None, **opts):
    data = data if data.ndim == 3 else data[None]
    with rasterio.open(path, "w", driver=driver, width=data.shape[2], height=data.shape[1], count=data.shape[0],
                       dtype=data.dtype, crs=crs, transform=transform, nodata=nodata, **opts) as out:
        out.write(data)


def run(args):
    print(">", " ".join(os.path.basename(a) if a.endswith(".py") else a for a in args[1:]))
    r = subprocess.run(args, capture_output=True, text=True)
    print(r.stdout.strip())
    if r.returncode != 0:
        print(r.stderr.strip())
        raise SystemExit("failed: %s" % " ".join(args))
    return r.stdout


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--work", default=DEFAULT_WORK)
    ap.add_argument("--keep", action="store_true", help="keep the work folder (default: removed after a pass)")
    args = ap.parse_args()
    work = args.work
    if os.path.isdir(work):
        shutil.rmtree(work)
    inp = os.path.join(work, "in")
    for d in ("dem", "ortho", "geoid"):
        os.makedirs(os.path.join(inp, d))

    settings = tc.read_settings()
    frame = tc.frame_from_settings(settings)
    box = tc.region_bounds_deg(frame, settings["half_m"], SIM_MARGIN_M)
    w, s, e, n = transform_bounds(CRS.from_epsg(tc.EPSG_WGS84), CRS5186, *box, densify_pts=21)
    k = SIM_SNAP_M
    w, s, e, n = np.floor(w / k) * k, np.floor(s / k) * k, np.ceil(e / k) * k, np.ceil(n / k) * k

    # Simulated 5 m DEM in EPSG:5186
    res = DEM_RES_M
    W, H = int((e - w) / res), int((n - s) / res)
    T = Affine.translation(w, n) * Affine.scale(res, -res)
    dem = np.zeros((H, W), np.float32)
    with rasterio.open(tc.COPERNICUS_DEM) as src:
        reproject(rasterio.band(src, 1), dem, dst_transform=T, dst_crs=CRS5186, resampling=Resampling.bilinear)
    dem = np.round(dem, 2)  # the text sheet is written with 2 decimals
    cx, cy = W // 2, H // 2
    lap = SHEET_OVERLAP
    sheets = {  # rows, cols with a 2-cell overlap
        "nw": (slice(0, cy + lap), slice(0, cx + lap)), "ne": (slice(0, cy + lap), slice(cx, W)),
        "sw": (slice(cy, H), slice(0, cx + lap)), "se": (slice(cy, H), slice(cx, W)),
    }

    def sheet_transform(rs, cs):
        return T * Affine.translation(cs.start, rs.start)

    rs, cs = sheets["nw"]
    write(os.path.join(inp, "dem", "35603001.tif"), dem[rs, cs], sheet_transform(rs, cs), CRS5186)
    rs, cs = sheets["ne"]
    ne = dem[rs, cs].copy()
    ne[:, :lap] = SHEET_FILL   # fill on the west overlap, no nodata declared
    ne[-lap:, :] = SHEET_FILL  # and on the south overlap
    img = os.path.join(work, "35603002.img")
    write(img, ne, sheet_transform(rs, cs), None, driver="HFA")
    with zipfile.ZipFile(os.path.join(inp, "dem", "35603002.zip"), "w") as z:
        for f in os.listdir(work):
            if f.startswith("35603002"):
                z.write(os.path.join(work, f), f)
    rs, cs = sheets["sw"]
    tr = sheet_transform(rs, cs)
    rows, cols = np.mgrid[0:rs.stop - rs.start, 0:cs.stop - cs.start]
    xs, ys = tr * (cols + 0.5, rows + 0.5)
    with open(os.path.join(inp, "dem", "35603003.txt"), "w", encoding="utf-8") as f:
        f.write("Y X Z\n")
        for y, x, z in zip(ys.ravel(), xs.ravel(), dem[rs, cs].ravel()):
            f.write("%.2f %.2f %.2f\n" % (y, x, z))
    rs, cs = sheets["se"]
    write(os.path.join(inp, "dem", "35603004.asc"), dem[rs, cs], sheet_transform(rs, cs), None, driver="AAIGrid")
    busan = Affine.translation(*BUSAN_5186) * Affine.scale(res, -res)  # 5186 coordinates near Busan
    write(os.path.join(inp, "dem", "busan.tif"), np.full((100, 100), 10, np.float32), busan, CRS5186)

    # Simulated 4 m orthophoto: a coordinate pattern, so any shift or flip shows up
    ores = ORTHO_RES_M
    OW, OH = int((e - w) / ores), int((n - s) / ores)
    OT = Affine.translation(w, n) * Affine.scale(ores, -ores)
    r, c = np.mgrid[0:OH, 0:OW]
    ortho = np.stack([(c * 7) % 251 + 1, (r * 5) % 251 + 1, ((r + c) * 3) % 251 + 1]).astype(np.uint8)
    half = OW // 2
    write(os.path.join(inp, "ortho", "376021.tif"), ortho[:, :, :half + ORTHO_OVERLAP], OT, None, TFW="YES")
    tmp = os.path.join(work, "o2")
    os.makedirs(tmp)
    write(os.path.join(tmp, "376022.tif"), ortho[:, :, half:], OT * Affine.translation(half, 0), None, TFW="YES")
    with zipfile.ZipFile(os.path.join(inp, "ortho", "376022.zip"), "w") as z:
        for f in os.listdir(tmp):
            z.write(os.path.join(tmp, f), f)

    # Geoid as "lat lon N" text
    with rasterio.open(tc.EGM2008_GEOID) as g:
        gd = g.read(1)
        gt = g.transform
    gr, gc = np.mgrid[0:gd.shape[0], 0:gd.shape[1]]
    glon, glat = gt * (gc + 0.5, gr + 0.5)
    with open(os.path.join(inp, "geoid", "KNGeoid_sim.txt"), "w", encoding="utf-8") as f:
        f.write("위도 경도 지오이드고(m)\n")
        for la, lo, v in zip(glat.ravel(), glon.ravel(), gd.ravel()):
            f.write("%.10f %.10f %.4f\n" % (la, lo, v))

    out = os.path.join(work, "prepared")
    py = sys.executable
    run([py, os.path.join(HERE, "prepare_ngii.py"), "--in", inp, "--out", out, "--ortho-res", str(ores)])
    rep = tc.load_json(os.path.join(out, "prepare.json"))  # prepare_ngii.PREPARE_JSON
    results = {}

    # P-1: DEM mosaic vs the simulated grid on the same cells
    with rasterio.open(os.path.join(out, "dem.tif")) as d:
        got = d.read(1)
        col0 = int(round((d.transform.c - w) / res))
        row0 = int(round((n - d.transform.f) / res))
        aligned = abs((d.transform.c - w) / res - col0) < 1e-9 and abs((n - d.transform.f) / res - row0) < 1e-9
        ref = dem[row0:row0 + got.shape[0], col0:col0 + got.shape[1]]
        diff = float(np.max(np.abs(got - ref))) if aligned and ref.shape == got.shape else float("inf")
    results["P-1"] = {"ok": diff <= DEM_TOL_M and rep["dem"]["region_coverage"] == 1.0, "max_diff_m": diff,
                      "aligned": bool(aligned), "coverage": rep["dem"]["region_coverage"]}

    # P-2: orthophoto mosaic vs the simulated image
    with rasterio.open(os.path.join(out, "ortho.tif")) as o:
        got = o.read()
        col0 = int(round((o.transform.c - w) / ores))
        row0 = int(round((n - o.transform.f) / ores))
        ref = ortho[:, row0:row0 + got.shape[1], col0:col0 + got.shape[2]]
        odiff = int(np.max(np.abs(got.astype(int) - ref.astype(int)))) if ref.shape == got.shape else 999
    results["P-2"] = {"ok": odiff == 0 and rep["ortho"]["region_coverage"] == 1.0, "max_diff": odiff}

    # P-3: geoid at the EGM2008 nodes inside the prepared window
    gs = tc.RasterSampler(os.path.join(out, "geoid.tif"))
    v = gs.sample(glon.ravel(), glat.ravel())
    m = np.isfinite(v)
    gdiff = float(np.max(np.abs(v[m] - gd.ravel()[m])))
    results["P-3"] = {"ok": gdiff < DEM_TOL_M and m.sum() > 0 and rep["geoid"]["region_coverage"] == 1.0,
                      "max_diff_m": gdiff, "nodes": int(m.sum())}

    # P-4 / P-5: coordinate systems and skipping
    used = {u["file"].replace("\\", "/").split("/")[-1]: u for k in ("dem", "ortho") for u in rep[k]["used"]}
    guessed = {f: u["crs"] for f, u in used.items() if u["crs_note"] != "from file"}
    notes = {f: u["crs_note"] for f, u in used.items()}
    results["P-4"] = {"ok": len(guessed) == EXPECTED_GUESSED and all(c == "EPSG:5186" for c in guessed.values())
                      and "northing first" in notes.get("35603003.txt", ""), "guessed": guessed}
    skipped = [x["file"].replace("\\", "/").split("/")[-1] for x in rep["dem"]["skipped"]]
    results["P-5"] = {"ok": skipped == ["busan.tif"] and len(rep["dem"]["used"]) == 4, "skipped": skipped}

    # Whole pipeline on the prepared files, into the work folder
    bake = os.path.join(work, "bake")
    tiles = os.path.join(work, "tiles")
    run([py, os.path.join(HERE, "bake_terrain.py"), "--dem", os.path.join(out, "dem.tif"),
         "--geoid", os.path.join(out, "geoid.tif"), "--quads", str(BAKE_QUADS), "--out", bake])
    run([py, os.path.join(HERE, "make_tiles.py"), "--bake", bake, "--ortho", os.path.join(out, "ortho.tif"),
         "--tex", str(TILE_TEX_PX), "--out", tiles])
    vout = run([py, os.path.join(HERE, "verify_tiles.py"), "--tiles", tiles, "--bake", bake])
    results["pipeline"] = {"ok": "\"pass\": true" in vout}

    ok = all(r["ok"] for r in results.values())
    tc.save_json(RESULT_JSON, results)
    for k, r in results.items():
        print("%-8s %s  %s" % (k, "PASS" if r["ok"] else "FAIL", json.dumps({x: y for x, y in r.items() if x != "ok"},
                                                                              ensure_ascii=False)))
    print("prepare_ngii test", "PASS" if ok else "FAIL")
    if ok and not args.keep:
        shutil.rmtree(work)
    sys.exit(0 if ok else 1)


if __name__ == "__main__":
    main()
