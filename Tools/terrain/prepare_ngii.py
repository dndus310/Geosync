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
from dataclasses import dataclass
from typing import Callable, Optional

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
ZIP_EXT = ".zip"
VSIZIP = "/vsizip/"   # GDAL's prefix for a file inside a zip
CANDIDATES = tc.KOREAN_CRS_CANDIDATES
WGS84 = "EPSG:%d" % tc.EPSG_WGS84
NODATA = tc.NODATA
VRT_IDS = itertools.count()

DEFAULT_ORTHO_RES_M = 1.0
DEFAULT_MARGIN_M = 1000.0
WORK_DIR = "_work"
DEM_TIF, GEOID_TIF, ORTHO_TIF = "dem.tif", "geoid.tif", "ortho.tif"
PREPARE_JSON = "prepare.json"

DEM_FILL_BELOW_M = -1000.0      # sheets fill their edges with -9999 and the like, often without declaring it
ORTHO_NODATA = 0
GEOID_PAD_DEG = 0.25            # keep a few nodes of the coarse geoid grid around the region
COVERAGE_STEPS = 201            # the region is probed on a grid of this many points a side
GEOID_COVERAGE_STEPS = 41
GEOID_RANGE_M = (15.0, 40.0)    # N in Korea, metres
ELLIPSOIDAL_HINT_M = 5.0        # DEM minus stand-in within this of the geoid height: probably ellipsoidal heights
GRID_FIT_TOL = 1e-3             # x y z text: how far (in cells) a point may sit from the regular grid
TEXT_COLUMNS = 3
SKIP_REASON_CHARS = 200
# "lat lon N" text in any column order: the value ranges that tell the columns apart (Korea).
GEOID_TEXT_LAT_RANGE = (32, 40)
GEOID_TEXT_LON_RANGE = (120, 135)
BOUNDS_DENSIFY = 5              # points per edge when a sheet's box is taken to lon/lat
CUT_DENSIFY = 21                # and when the cut box is taken to the mosaic's CRS

GDAL_TYPES = {"uint8": "Byte", "int8": "Int8", "uint16": "UInt16", "int16": "Int16", "uint32": "UInt32",
              "int32": "Int32", "float32": "Float32", "float64": "Float64"}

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
            if ext == ZIP_EXT:
                with zipfile.ZipFile(path) as z:
                    for member in sorted(z.namelist()):
                        mext = os.path.splitext(member)[1].lower()
                        if mext in RASTER_EXT or mext in TEXT_EXT:
                            found.append((VSIZIP + path.replace("\\", "/") + "/" + member, mext, z, member))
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
        if len(vals) >= TEXT_COLUMNS:
            rows.append(vals[:TEXT_COLUMNS])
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
    if np.max(np.abs((x - ux[0]) / dx - ix)) > GRID_FIT_TOL or np.max(np.abs((uy[-1] - y) / dy - iy)) > GRID_FIT_TOL:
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
        w, s, e, n = transform_bounds(CRS.from_user_input(crs), CRS.from_epsg(tc.EPSG_WGS84), *bounds,
                                      densify_pts=BOUNDS_DENSIFY)
    except Exception:
        return False
    if not all(np.isfinite([w, s, e, n])):
        return False
    return w < box[2] and e > box[0] and s < box[3] and n > box[1]


def resolve_crs(ds_crs, bounds, forced, box, candidates=CANDIDATES):
    """(crs, note). ds_crs wins, then --*-crs, then the first candidate (Korean systems) that lands in the box."""
    if ds_crs is not None:
        return ds_crs.to_string(), "from file"
    if forced:
        return forced, "from option"
    fits = [c for c in candidates if overlaps(bounds, c, box)]
    if not fits:
        return None, "outside the region under every candidate CRS"
    note = "guessed" if len(fits) == 1 else "guessed, also fits " + ", ".join(fits[1:])
    return fits[0], note


# ---------------------------------------------------------------- one layer

class Source:
    def __init__(self, name, ds, crs, note):
        self.name, self.ds, self.crs, self.note = name, ds, crs, note


def geoid_text_grid(rows, forced_crs, box):
    """lat lon N text as a lon/lat grid. Returns (data, transform, crs, note) like xyz_grid."""
    x, y, v = geoid_columns(rows)
    data, transform = grid_points(x, y, v)
    return data, transform, CRS.from_epsg(tc.EPSG_WGS84), "lon/lat text"


@dataclass(frozen=True)
class Layer:
    """One kind of input: its folder under the input folder (also its key in the report) and what differs."""
    name: str
    text_grid: Callable               # (rows, forced_crs, box) -> (data, transform, crs, note) for text files
    crs_without_one: Optional[str]    # files that carry no CRS are in this one; None: the option, or guessed


def open_sources(entries, work_dir, forced_crs, box, kind, report):
    """Opens every file of a layer, gives each a CRS, drops the ones outside the region."""
    layer = LAYERS[kind]
    sources = []
    for i, entry in enumerate(entries):
        path, ext, _, _ = entry
        name = path.split(VSIZIP)[-1]
        text_note = None
        try:
            if ext in TEXT_EXT:
                data, transform, ds_crs, text_note = layer.text_grid(read_text_rows(entry), forced_crs, box)
                tmp = os.path.join(work_dir, "%s_%03d.tif" % (kind, i))
                write_tif(tmp, data, transform, ds_crs, nodata=np.nan)
                ds = rasterio.open(tmp)
            else:
                ds = rasterio.open(path)
        except Exception as ex:  # not a raster we can read: say so and go on
            report["skipped"].append({"file": name, "why": str(ex)[:SKIP_REASON_CHARS]})
            continue
        default = layer.crs_without_one or forced_crs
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
    def within(c, lo_hi):
        return rows[:, c].min() >= lo_hi[0] and rows[:, c].max() <= lo_hi[1]

    lat = [c for c in cols if within(c, GEOID_TEXT_LAT_RANGE)]
    lon = [c for c in cols if within(c, GEOID_TEXT_LON_RANGE)]
    if len(lat) != 1 or len(lon) != 1:
        raise ValueError("cannot tell latitude and longitude columns apart")
    n = [c for c in cols if c not in (lat[0], lon[0])][0]
    return rows[:, lon[0]], rows[:, lat[0]], rows[:, n]


LAYERS = {
    "dem": Layer("dem", xyz_grid, None),
    "geoid": Layer("geoid", geoid_text_grid, WGS84),
    "ortho": Layer("ortho", xyz_grid, None),
}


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
    return GDAL_TYPES[dtype]


def mosaic(sources, box_lonlat, res, nbands, method, resampling, nodata, dtype, work_dir):
    """Merges the sources in the CRS of the first one, cut to the box and snapped to its pixel grid."""
    target = CRS.from_user_input(sources[0].crs)
    first = sources[0].ds
    res = res or min(min(abs(s.ds.res[0]), abs(s.ds.res[1])) for s in sources if CRS.from_user_input(s.crs) == target)
    w, s, e, n = transform_bounds(CRS.from_epsg(tc.EPSG_WGS84), target, *box_lonlat, densify_pts=CUT_DENSIFY)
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


def coverage(path, frame, half_m, steps=COVERAGE_STEPS):
    """Share of a steps x steps grid over the region that has data, and which edges are missing."""
    lat, lon = tc.region_grid_geodetic(frame, half_m, steps)
    v = tc.RasterSampler(path).sample(lon, lat).reshape(steps, steps)  # rows go south to north
    miss = np.isnan(v)
    edges = [name for name, m in (("south", miss[0]), ("north", miss[-1]), ("west", miss[:, 0]), ("east", miss[:, -1]))
             if m.any()]
    return float(1.0 - miss.mean()), edges, v


# ---------------------------------------------------------------- the three layers

@dataclass
class Job:
    """What every layer needs: where to read and write, the region, and the report being filled."""
    inp: str
    out: str
    work: str
    frame: tc.Frame
    half_m: float
    geoid_m: float
    region: tuple    # lon/lat box of the region
    box: tuple       # the same plus the margin: what the outputs are cut to
    report: dict

    def sources(self, kind, forced_crs):
        rep = self.report[kind] = {"used": [], "skipped": []}
        return open_sources(find_inputs(os.path.join(self.inp, kind)), self.work, forced_crs, self.region, kind, rep), rep

    def difference_from(self, values, reference_path, steps):
        """values (the region grid of `steps` a side) minus a reference raster at the same points."""
        lat, lon = tc.region_grid_geodetic(self.frame, self.half_m, steps)
        return values.ravel() - tc.RasterSampler(reference_path).sample(lon, lat)


def close_all(sources):
    for s in sources:
        s.ds.close()


def prepare_dem(job: Job, forced_crs):
    """Required. Returns the path of dem.tif."""
    sources, rep = job.sources("dem", forced_crs)
    if not sources:
        raise SystemExit("no DEM sheet inside the region under %s (see the skipped list in %s)"
                         % (os.path.join(job.inp, "dem"), os.path.join(job.out, PREPARE_JSON)))
    # "max" ignores masked cells and lets a real height win over an unmasked fill value (-9999) at sheet edges.
    data, transform, crs = mosaic(sources, job.box, None, 1, "max", Resampling.bilinear, NODATA, "float32", job.work)
    dem = data[0]
    dem[(dem <= DEM_FILL_BELOW_M) | ~np.isfinite(dem)] = NODATA
    dem_path = os.path.join(job.out, DEM_TIF)
    write_tif(dem_path, dem, transform, crs, nodata=NODATA)
    cov, edges, h = coverage(dem_path, job.frame, job.half_m)
    rep.update({"file": dem_path, "crs": crs.to_string(), "res_m": abs(transform.a), "size": list(dem.shape[::-1]),
                "region_coverage": cov, "missing_edges": edges,
                "height_m": [float(np.nanmin(h)), float(np.nanmax(h))] if cov > 0 else None})
    if cov > 0 and os.path.exists(tc.COPERNICUS_DEM):
        d = job.difference_from(h, tc.COPERNICUS_DEM, COVERAGE_STEPS)
        med = float(np.nanmedian(d))
        rep["minus_copernicus_m"] = {"median": med, "p05": float(np.nanpercentile(d, 5)),
                                     "p95": float(np.nanpercentile(d, 95))}
        if abs(med - job.geoid_m) < ELLIPSOIDAL_HINT_M:
            rep["warning"] = ("heights sit about %.1f m above the stand-in, close to the geoid height: they look "
                              "ellipsoidal. Bake with --dem-ellipsoidal if the data says so." % med)
    close_all(sources)
    return dem_path


def prepare_geoid(job: Job):
    """Optional. Returns the path of geoid.tif, or None without a geoid grid."""
    sources, rep = job.sources("geoid", None)
    if not sources:
        return None
    pad = GEOID_PAD_DEG
    box = job.box
    gbox = (box[0] - pad, box[1] - pad, box[2] + pad, box[3] + pad)
    data, transform, crs = mosaic(sources[:1], gbox, None, 1, "first", Resampling.bilinear, NODATA, "float32", job.work)
    g = data[0]
    g[g == NODATA] = np.nan
    geoid_path = os.path.join(job.out, GEOID_TIF)
    write_tif(geoid_path, g, transform, crs, nodata=np.nan)
    gcov, gedges, gv = coverage(geoid_path, job.frame, job.half_m, GEOID_COVERAGE_STEPS)
    rep.update({"file": geoid_path, "region_coverage": gcov, "missing_edges": gedges,
                "n_m": [float(np.nanmin(gv)), float(np.nanmax(gv))] if gcov > 0 else None})
    if gcov > 0 and not (GEOID_RANGE_M[0] < np.nanmin(gv) and np.nanmax(gv) < GEOID_RANGE_M[1]):
        rep["warning"] = "geoid heights outside 15-40 m: not a Korean geoid in metres?"
    if gcov > 0 and os.path.exists(tc.EGM2008_GEOID):
        d = job.difference_from(gv, tc.EGM2008_GEOID, GEOID_COVERAGE_STEPS)
        rep["minus_egm2008_m"] = [float(np.nanmin(d)), float(np.nanmax(d))]
    close_all(sources)
    return geoid_path


def prepare_ortho(job: Job, forced_crs, res_m):
    """Optional. Returns the path of ortho.tif, or None without orthophoto sheets."""
    sources, rep = job.sources("ortho", forced_crs)
    if not sources:
        return None
    nb = 3 if sources[0].ds.count >= 3 else 1
    dtype = sources[0].ds.dtypes[0]
    data, transform, crs = mosaic(sources, job.box, res_m, nb, "first", Resampling.average, ORTHO_NODATA, dtype, job.work)
    if nb == 1:
        data = np.repeat(data, 3, axis=0)
    ortho_path = os.path.join(job.out, ORTHO_TIF)
    write_tif(ortho_path, data, transform, crs, nodata=ORTHO_NODATA)
    ocov, oedges, _ = coverage(ortho_path, job.frame, job.half_m)
    rep.update({"file": ortho_path, "crs": crs.to_string(), "res_m": abs(transform.a),
                "size": [data.shape[2], data.shape[1]], "region_coverage": ocov, "missing_edges": oedges})
    close_all(sources)
    return ortho_path


# ---------------------------------------------------------------- report

def print_report(report):
    for layer in LAYERS:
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


def print_next_steps(outputs):
    py = r"Tools\.venv\Scripts\python.exe"
    geoid_arg = " --geoid " + outputs["geoid"] if "geoid" in outputs else ""
    print("\nnext:")
    print("  %s Tools\\terrain\\bake_terrain.py --dem %s%s --quads 2016 --set-origin-height" % (py, outputs["dem"], geoid_arg))
    print("  %s Tools\\terrain\\make_tiles.py%s --tex 512" % (py, " --ortho " + outputs["ortho"] if "ortho" in outputs else ""))
    print("  %s Tools\\terrain\\verify_tiles.py" % py)


# ---------------------------------------------------------------- main

def parse_args(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--in", dest="inp", default=tc.NGII_IN_DIR)
    ap.add_argument("--out", default=tc.NGII_DIR)
    ap.add_argument("--dem-crs", help="CRS of DEM files that carry none (default: guessed)")
    ap.add_argument("--ortho-crs", help="CRS of orthophoto files that carry none (default: guessed)")
    ap.add_argument("--ortho-res", type=float, default=DEFAULT_ORTHO_RES_M,
                    help="orthophoto output pixel size in m (default 1.0; tiles use about 0.6-1.2 m per texel)")
    ap.add_argument("--margin-m", type=float, default=DEFAULT_MARGIN_M, help="extra ground around the region (default 1000 m)")
    return ap.parse_args(argv)


def main(argv=None):
    args = parse_args(argv)
    settings = tc.read_settings()
    frame = tc.frame_from_settings(settings)
    region = tc.region_bounds_deg(frame, settings["half_m"])
    box = tc.region_bounds_deg(frame, settings["half_m"], args.margin_m)
    work = os.path.join(args.out, WORK_DIR)
    os.makedirs(work, exist_ok=True)
    report = {"input": args.inp, "region_lonlat": region, "cut_lonlat": box}
    job = Job(args.inp, args.out, work, frame, settings["half_m"], settings["geoid_m"], region, box, report)

    outputs = {"dem": prepare_dem(job, args.dem_crs)}
    geoid_path = prepare_geoid(job)
    if geoid_path:
        outputs["geoid"] = geoid_path
    ortho_path = prepare_ortho(job, args.ortho_crs, args.ortho_res)
    if ortho_path:
        outputs["ortho"] = ortho_path

    with open(os.path.join(args.out, tc.ATTRIBUTION_TXT), "w", encoding="utf-8") as f:
        f.write(ATTRIBUTION)
    report["outputs"] = outputs
    tc.save_json(os.path.join(args.out, PREPARE_JSON), report)

    print_report(report)
    if report["dem"]["region_coverage"] < 1.0:
        raise SystemExit("the DEM does not cover the whole region: download the missing sheets (%s)"
                         % "/".join(report["dem"]["missing_edges"]))
    print_next_steps(outputs)


if __name__ == "__main__":
    main()
