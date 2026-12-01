"""Turns NGII downloads, as they come, into the three inputs of the terrain pipeline.

  Tools/.venv/Scripts/python.exe Tools/terrain/prepare_ngii.py [--dem-crs EPSG:5186] [--ortho-res 1.0]

Put the downloaded files (zips are fine, they are read without extracting) under Saved/Terrain/ngii_in:

  dem/    NGII DEM sheets: .img, .tif, .asc, or x y z text (.txt/.xyz/.csv)
  ortho/  orthophoto sheets: .tif with .tfw world files (optional)
  geoid/  KNGeoid grid: GeoTIFF, .isg, .gtx, or "lat lon N" text (optional; EGM2008 is used without it)

Writes Saved/Terrain/ngii/: dem.tif, ortho.tif, geoid.tif (each cut to the region plus a margin) and
prepare.json, then prints the bake and tile commands. Sheets outside the region are skipped.

Files without a coordinate system (a .tfw has none, an .img may have none): the CRS is taken from
--dem-crs/--ortho-crs, or else found by trying the Korean systems (EPSG:5186, 5179, 5181, 5174, 5185,
5187, 5188, UTM 52N, lon/lat) and keeping the first one that puts the sheet inside the region. When
more than one fits (5181 and 5174 differ by only a few hundred metres) the report says so; pass the
CRS from the data's documentation then.

Nothing is uploaded anywhere: the NGII-derived files stay on this PC.
"""

import argparse
import itertools
import os
import zipfile

import numpy as np
import rasterio
from rasterio.crs import CRS
from rasterio.enums import Resampling
from rasterio.merge import merge
from rasterio.transform import Affine
from rasterio.vrt import WarpedVRT
from rasterio.warp import transform_bounds

import terrain_common as tc

RASTER_EXT = {".img", ".tif", ".tiff", ".asc", ".dem", ".bil", ".gtx", ".isg", ".grd", ".gri", ".byn"}
TEXT_EXT = {".txt", ".xyz", ".csv", ".dat"}
CANDIDATES = ["EPSG:5186", "EPSG:5179", "EPSG:5181", "EPSG:5174", "EPSG:5185", "EPSG:5187", "EPSG:5188",
              "EPSG:32652", "EPSG:4326"]
NODATA = -32767.0
VRT_IDS = itertools.count()

ATTRIBUTION = """Terrain and imagery: National Geographic Information Institute (국토지리정보원), via the
NGII map platform (map.ngii.go.kr). Check each dataset's terms (공공누리 type) before distributing tiles.
Files derived from these sources are served only from servers in Korea (no overseas services such as Cesium ion).
"""


# ---------------------------------------------------------------- finding files

def find_inputs(folder):
    """Paths GDAL can open: plain files and members of zip files (as /vsizip/)."""
    found = []
    if not os.path.isdir(folder):
        return found
    for root, _, files in os.walk(folder):
        for name in sorted(files):
            path = os.path.join(root, name)
            ext = os.path.splitext(name)[1].lower()
            if ext == ".zip":
                with zipfile.ZipFile(path) as z:
                    for member in sorted(z.namelist()):
                        mext = os.path.splitext(member)[1].lower()
                        if mext in RASTER_EXT or mext in TEXT_EXT:
                            found.append(("/vsizip/" + path.replace("\\", "/") + "/" + member, mext, z, member))
            elif ext in RASTER_EXT or ext in TEXT_EXT:
                found.append((path, ext, None, None))
    return found


def read_text_rows(entry):
    """Numeric rows of a text file (header and blank lines are skipped). Returns an [n, k] array."""
    path, _, z, member = entry
    if z is not None:
        with zipfile.ZipFile(z.filename) as zz:
            raw = zz.read(member).decode("utf-8", errors="replace")
    else:
        with open(path, encoding="utf-8", errors="replace") as f:
            raw = f.read()
    rows = []
    for line in raw.splitlines():
        parts = line.replace(",", " ").replace(";", " ").split()
        try:
            vals = [float(p) for p in parts]
        except ValueError:
            continue
        if len(vals) >= 3:
            rows.append(vals[:3])
    if not rows:
        raise ValueError("no numeric x y z rows")
    return np.array(rows)


def grid_points(x, y, v):
    """Regular grid from scattered cell-centre points. Returns (array, transform); NaN where no point."""
    ux, uy = np.unique(x), np.unique(y)
    dx = np.min(np.diff(ux)) if len(ux) > 1 else 1.0
    dy = np.min(np.diff(uy)) if len(uy) > 1 else 1.0
    ix = np.rint((x - ux[0]) / dx).astype(np.int64)
    iy = np.rint((uy[-1] - y) / dy).astype(np.int64)
    if np.max(np.abs((x - ux[0]) / dx - ix)) > 1e-3 or np.max(np.abs((uy[-1] - y) / dy - iy)) > 1e-3:
        raise ValueError("points are not on a regular grid")
    out = np.full((iy.max() + 1, ix.max() + 1), np.nan, dtype=np.float32)
    out[iy, ix] = v
    return out, Affine.translation(ux[0] - dx / 2, uy[-1] + dy / 2) * Affine.scale(dx, -dy)


def write_tif(path, data, transform, crs, nodata=None, dtype=None):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    data = data if data.ndim == 3 else data[None]
    with rasterio.open(path, "w", driver="GTiff", width=data.shape[2], height=data.shape[1], count=data.shape[0],
                       dtype=dtype or data.dtype, crs=crs, transform=transform, nodata=nodata, compress="deflate",
                       tiled=True, BIGTIFF="IF_SAFER") as out:
        out.write(data)


# ---------------------------------------------------------------- coordinate systems

def overlaps(bounds, crs, box):
    try:
        w, s, e, n = transform_bounds(CRS.from_user_input(crs), CRS.from_epsg(4326), *bounds, densify_pts=5)
    except Exception:
        return False
    if not all(np.isfinite([w, s, e, n])):
        return False
    return w < box[2] and e > box[0] and s < box[3] and n > box[1]


def resolve_crs(ds_crs, bounds, forced, box):
    """(crs, note). ds_crs wins, then --*-crs, then the first Korean candidate that lands in the region."""
    if ds_crs is not None:
        return ds_crs.to_string(), "from file"
    if forced:
        return forced, "from option"
    fits = [c for c in CANDIDATES if overlaps(bounds, c, box)]
    if not fits:
        return None, "outside the region under every candidate CRS"
    note = "guessed" if len(fits) == 1 else "guessed, also fits " + ", ".join(fits[1:])
    return fits[0], note


# ---------------------------------------------------------------- one layer

class Source:
    def __init__(self, name, ds, crs, note):
        self.name, self.ds, self.crs, self.note = name, ds, crs, note


def open_sources(entries, work_dir, forced_crs, box, kind, report):
    """Opens every file of a layer, gives each a CRS, drops the ones outside the region."""
    sources = []
    for i, entry in enumerate(entries):
        path, ext, _, _ = entry
        name = path.split("/vsizip/")[-1]
        text_note = None
        try:
            if ext in TEXT_EXT:
                rows = read_text_rows(entry)
                if kind == "geoid":
                    x, y, v = geoid_columns(rows)
                    data, transform = grid_points(x, y, v)
                    ds_crs = CRS.from_epsg(4326)
                    text_note = "lon/lat text"
                else:
                    data, transform, ds_crs, text_note = xyz_grid(rows, forced_crs, box)
                tmp = os.path.join(work_dir, "%s_%03d.tif" % (kind, i))
                write_tif(tmp, data, transform, ds_crs, nodata=np.nan)
                ds = rasterio.open(tmp)
            else:
                ds = rasterio.open(path)
        except Exception as ex:  # not a raster we can read: say so and go on
            report["skipped"].append({"file": name, "why": str(ex)[:200]})
            continue
        default = "EPSG:4326" if kind == "geoid" else forced_crs
        crs, note = resolve_crs(ds.crs, tuple(ds.bounds), default, box)
        note = text_note or note
        if crs is None or not overlaps(tuple(ds.bounds), crs, box):
            report["skipped"].append({"file": name, "why": note if crs is None else "outside the region"})
            ds.close()
            continue
        sources.append(Source(name, ds, crs, note))
        report["used"].append({"file": name, "crs": crs, "crs_note": note, "res": list(ds.res),
                               "size": [ds.width, ds.height], "bands": ds.count, "dtype": ds.dtypes[0],
                               "nodata": ds.nodata})
    return sources


def xyz_grid(rows, forced_crs, box):
    """x y z text. Korean surveying writes northing first sometimes: both column orders are tried."""
    for swap in (False, True):
        x, y = (rows[:, 1], rows[:, 0]) if swap else (rows[:, 0], rows[:, 1])
        b = (x.min(), y.min(), x.max(), y.max())
        crs, note = resolve_crs(None, b, forced_crs, box)
        if crs is not None and overlaps(b, crs, box):
            data, transform = grid_points(x, y, rows[:, 2])
            return data, transform, CRS.from_user_input(crs), note + (", northing first" if swap else "")
    data, transform = grid_points(rows[:, 0], rows[:, 1], rows[:, 2])
    return data, transform, None, None


def geoid_columns(rows):
    """lat, lon, N in any column order: Korea is 33-39 N, 124-132 E, N is 15-40 m."""
    cols = list(range(rows.shape[1]))
    lat = [c for c in cols if rows[:, c].min() >= 32 and rows[:, c].max() <= 40]
    lon = [c for c in cols if rows[:, c].min() >= 120 and rows[:, c].max() <= 135]
    if len(lat) != 1 or len(lon) != 1:
        raise ValueError("cannot tell latitude and longitude columns apart")
    n = [c for c in cols if c not in (lat[0], lon[0])][0]
    return rows[:, lon[0]], rows[:, lat[0]], rows[:, n]


def with_crs(ds, crs, vrt_path):
    """The same pixels with a CRS attached, as a small VRT file (no copy, no resampling)."""
    from xml.sax.saxutils import escape
    t = ds.transform
    bands = []
    for b in range(1, ds.count + 1):
        nd = "<NoDataValue>%r</NoDataValue>" % ds.nodata if ds.nodata is not None else ""
        bands.append(
            '<VRTRasterBand dataType="%s" band="%d">%s<SimpleSource><SourceFilename relativeToVRT="0">%s'
            "</SourceFilename><SourceBand>%d</SourceBand></SimpleSource></VRTRasterBand>"
            % (gdal_type(ds.dtypes[b - 1]), b, nd, escape(ds.name), b))
    xml = ('<VRTDataset rasterXSize="%d" rasterYSize="%d"><SRS>%s</SRS><GeoTransform>%r, %r, %r, %r, %r, %r'
           "</GeoTransform>%s</VRTDataset>"
           % (ds.width, ds.height, escape(crs.to_wkt()), t.c, t.a, t.b, t.f, t.d, t.e, "".join(bands)))
    with open(vrt_path, "w", encoding="utf-8") as f:
        f.write(xml)
    return rasterio.open(vrt_path)


def gdal_type(dtype):
    return {"uint8": "Byte", "int8": "Int8", "uint16": "UInt16", "int16": "Int16", "uint32": "UInt32",
            "int32": "Int32", "float32": "Float32", "float64": "Float64"}[dtype]


def mosaic(sources, box_lonlat, res, nbands, method, resampling, nodata, dtype, work_dir):
    """Merges the sources in the CRS of the first one, cut to the box and snapped to its pixel grid."""
    target = CRS.from_user_input(sources[0].crs)
    first = sources[0].ds
    res = res or min(min(abs(s.ds.res[0]), abs(s.ds.res[1])) for s in sources if CRS.from_user_input(s.crs) == target)
    w, s, e, n = transform_bounds(CRS.from_epsg(4326), target, *box_lonlat, densify_pts=21)
    # Snap outward to the first source's grid so sheets that share that grid are copied value for value.
    ox, oy = first.transform.c, first.transform.f
    w = ox + np.floor((w - ox) / res) * res
    e = ox + np.ceil((e - ox) / res) * res
    n = oy - np.floor((oy - n) / res) * res
    s = oy - np.ceil((oy - s) / res) * res
    readers = []
    for i, src in enumerate(sources):
        ds = src.ds if src.ds.crs is not None else with_crs(
            src.ds, CRS.from_user_input(src.crs), os.path.join(work_dir, "crs_%d_%04d.vrt" % (next(VRT_IDS), i)))
        readers.append(ds if ds.crs == target else WarpedVRT(ds, crs=target, resampling=resampling))
    data, transform = merge(readers, bounds=(w, s, e, n), res=res, indexes=list(range(1, nbands + 1)),
                            method=method, resampling=resampling, nodata=nodata, dtype=dtype)
    return data, transform, target


def coverage(path, frame, half_m, steps=201):
    """Share of a steps x steps grid over the region that has data, and which edges are missing."""
    k = np.linspace(-half_m, half_m, steps)
    e, nn = np.meshgrid(k, k)
    ue = np.stack([e.ravel() * 100.0, -nn.ravel() * 100.0, np.zeros(e.size)], -1)
    lat, lon, _ = frame.unreal_to_geodetic(ue)
    v = tc.RasterSampler(path).sample(lon, lat).reshape(steps, steps)  # rows go south to north
    miss = np.isnan(v)
    edges = [name for name, m in (("south", miss[0]), ("north", miss[-1]), ("west", miss[:, 0]), ("east", miss[:, -1]))
             if m.any()]
    return float(1.0 - miss.mean()), edges, v


# ---------------------------------------------------------------- main

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--in", dest="inp", default=os.path.join(tc.TERRAIN_DIR, "ngii_in"))
    ap.add_argument("--out", default=os.path.join(tc.TERRAIN_DIR, "ngii"))
    ap.add_argument("--dem-crs", help="CRS of DEM files that carry none (default: guessed)")
    ap.add_argument("--ortho-crs", help="CRS of orthophoto files that carry none (default: guessed)")
    ap.add_argument("--ortho-res", type=float, default=1.0,
                    help="orthophoto output pixel size in m (default 1.0; tiles use about 0.6-1.2 m per texel)")
    ap.add_argument("--margin-m", type=float, default=1000.0, help="extra ground around the region (default 1000 m)")
    args = ap.parse_args()

    settings = tc.read_settings()
    frame = tc.frame_from_settings(settings)
    region = tc.region_bounds_deg(frame, settings["half_m"])
    box = tc.region_bounds_deg(frame, settings["half_m"], args.margin_m)
    work = os.path.join(args.out, "_work")
    os.makedirs(work, exist_ok=True)
    report = {"input": args.inp, "region_lonlat": region, "cut_lonlat": box}
    outputs = {}

    # DEM (required)
    rep = report["dem"] = {"used": [], "skipped": []}
    dem_src = open_sources(find_inputs(os.path.join(args.inp, "dem")), work, args.dem_crs, region, "dem", rep)
    if not dem_src:
        raise SystemExit("no DEM sheet inside the region under %s (see the skipped list in %s)"
                         % (os.path.join(args.inp, "dem"), os.path.join(args.out, "prepare.json")))
    # "max" ignores masked cells and lets a real height win over an unmasked fill value (-9999) at sheet edges.
    data, transform, crs = mosaic(dem_src, box, None, 1, "max", Resampling.bilinear, NODATA, "float32", work)
    dem = data[0]
    dem[(dem <= -1000.0) | ~np.isfinite(dem)] = NODATA
    dem_path = os.path.join(args.out, "dem.tif")
    write_tif(dem_path, dem, transform, crs, nodata=NODATA)
    cov, edges, h = coverage(dem_path, frame, settings["half_m"])
    rep.update({"file": dem_path, "crs": crs.to_string(), "res_m": abs(transform.a), "size": list(dem.shape[::-1]),
                "region_coverage": cov, "missing_edges": edges,
                "height_m": [float(np.nanmin(h)), float(np.nanmax(h))] if cov > 0 else None})
    stand_in = os.path.join(tc.TERRAIN_DIR, "src", "copernicus_glo30.tif")
    if cov > 0 and os.path.exists(stand_in):
        k = np.linspace(-settings["half_m"], settings["half_m"], 201)
        e, nn = np.meshgrid(k, k)
        lat, lon, _ = frame.unreal_to_geodetic(np.stack([e.ravel() * 100, -nn.ravel() * 100, np.zeros(e.size)], -1))
        d = h.ravel() - tc.RasterSampler(stand_in).sample(lon, lat)
        med = float(np.nanmedian(d))
        rep["minus_copernicus_m"] = {"median": med, "p05": float(np.nanpercentile(d, 5)),
                                     "p95": float(np.nanpercentile(d, 95))}
        if abs(med - settings["geoid_m"]) < 5.0:
            rep["warning"] = ("heights sit about %.1f m above the stand-in, close to the geoid height: they look "
                              "ellipsoidal. Bake with --dem-ellipsoidal if the data says so." % med)
    outputs["dem"] = dem_path
    for s in dem_src:
        s.ds.close()

    # Geoid (optional)
    rep = report["geoid"] = {"used": [], "skipped": []}
    geo_src = open_sources(find_inputs(os.path.join(args.inp, "geoid")), work, None, region, "geoid", rep)
    if geo_src:
        pad = 0.25
        gbox = (box[0] - pad, box[1] - pad, box[2] + pad, box[3] + pad)
        data, transform, crs = mosaic(geo_src[:1], gbox, None, 1, "first", Resampling.bilinear, NODATA, "float32", work)
        g = data[0]
        g[g == NODATA] = np.nan
        geoid_path = os.path.join(args.out, "geoid.tif")
        write_tif(geoid_path, g, transform, crs, nodata=np.nan)
        gcov, gedges, gv = coverage(geoid_path, frame, settings["half_m"], 41)
        rep.update({"file": geoid_path, "region_coverage": gcov, "missing_edges": gedges,
                    "n_m": [float(np.nanmin(gv)), float(np.nanmax(gv))] if gcov > 0 else None})
        if gcov > 0 and not (15.0 < np.nanmin(gv) and np.nanmax(gv) < 40.0):
            rep["warning"] = "geoid heights outside 15-40 m: not a Korean geoid in metres?"
        egm = os.path.join(tc.TERRAIN_DIR, "src", "egm2008.tif")
        if gcov > 0 and os.path.exists(egm):
            k = np.linspace(-settings["half_m"], settings["half_m"], 41)
            e, nn = np.meshgrid(k, k)
            lat, lon, _ = frame.unreal_to_geodetic(np.stack([e.ravel() * 100, -nn.ravel() * 100, np.zeros(e.size)], -1))
            d = gv.ravel() - tc.RasterSampler(egm).sample(lon, lat)
            rep["minus_egm2008_m"] = [float(np.nanmin(d)), float(np.nanmax(d))]
        outputs["geoid"] = geoid_path
        for s in geo_src:
            s.ds.close()

    # Orthophoto (optional)
    rep = report["ortho"] = {"used": [], "skipped": []}
    or_src = open_sources(find_inputs(os.path.join(args.inp, "ortho")), work, args.ortho_crs, region, "ortho", rep)
    if or_src:
        nb = 3 if or_src[0].ds.count >= 3 else 1
        dtype = or_src[0].ds.dtypes[0]
        data, transform, crs = mosaic(or_src, box, args.ortho_res, nb, "first", Resampling.average, 0, dtype, work)
        if nb == 1:
            data = np.repeat(data, 3, axis=0)
        ortho_path = os.path.join(args.out, "ortho.tif")
        write_tif(ortho_path, data, transform, crs, nodata=0)
        ocov, oedges, _ = coverage(ortho_path, frame, settings["half_m"])
        rep.update({"file": ortho_path, "crs": crs.to_string(), "res_m": abs(transform.a),
                    "size": [data.shape[2], data.shape[1]], "region_coverage": ocov, "missing_edges": oedges})
        outputs["ortho"] = ortho_path
        for s in or_src:
            s.ds.close()

    with open(os.path.join(args.out, "ATTRIBUTION.txt"), "w", encoding="utf-8") as f:
        f.write(ATTRIBUTION)
    report["outputs"] = outputs
    tc.save_json(os.path.join(args.out, "prepare.json"), report)

    for layer in ("dem", "geoid", "ortho"):
        r = report[layer]
        print("%-5s used %d, skipped %d" % (layer, len(r["used"]), len(r["skipped"])), end="")
        if "file" in r:
            print(" -> %s, region coverage %.1f%%%s" % (r["file"], 100 * r["region_coverage"],
                  ", missing " + "/".join(r["missing_edges"]) if r["missing_edges"] else ""), end="")
        print()
        for u in r["used"]:
            if u["crs_note"] != "from file":
                print("      %s: CRS %s (%s)" % (u["file"], u["crs"], u["crs_note"]))
        if "warning" in r:
            print("      WARNING:", r["warning"])
    if report["dem"]["region_coverage"] < 1.0:
        raise SystemExit("the DEM does not cover the whole region: download the missing sheets (%s)"
                         % "/".join(report["dem"]["missing_edges"]))

    py = r"Tools\.venv\Scripts\python.exe"
    geoid_arg = " --geoid " + outputs["geoid"] if "geoid" in outputs else ""
    print("\nnext:")
    print("  %s Tools\\terrain\\bake_terrain.py --dem %s%s --quads 2016 --set-origin-height" % (py, outputs["dem"], geoid_arg))
    print("  %s Tools\\terrain\\make_tiles.py%s --tex 512" % (py, " --ortho " + outputs["ortho"] if "ortho" in outputs else ""))
    print("  %s Tools\\terrain\\verify_tiles.py" % py)


if __name__ == "__main__":
    main()
