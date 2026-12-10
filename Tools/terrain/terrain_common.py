"""Shared helpers for the terrain pipeline (run with Tools/.venv, which has rasterio and pyproj).

Frame: the Unreal frame is Cesium's frame at the region origin (see Source/GeoMgrs):
  Unreal X = east, Y = south, Z = up, in cm, on the WGS84 local tangent plane at
  (OriginLatitude, OriginLongitude, OriginHeight) from Config/DefaultGame.ini.
"""

import json
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")))
import geosync_paths as gp  # noqa: E402

PROJECT_DIR = gp.PROJECT_DIR
TERRAIN_DIR = gp.TERRAIN_DIR
GAME_INI = gp.GAME_INI
SETTINGS_SECTION = gp.SETTINGS_SECTION

# Folders under Saved/Terrain and the files the pipeline passes along.
SRC_DIR = os.path.join(TERRAIN_DIR, "src")            # fetch_public.py: the stand-in DEM and geoid
BAKE_DIR = gp.project_path(*gp.BAKE_PARTS)            # bake_terrain.py
TILES_DIR = os.path.join(TERRAIN_DIR, "tiles")        # make_tiles.py
NGII_IN_DIR = os.path.join(TERRAIN_DIR, "ngii_in")    # NGII downloads, as they come
NGII_DIR = os.path.join(TERRAIN_DIR, "ngii")          # prepare_ngii.py
COPERNICUS_DEM = os.path.join(SRC_DIR, "copernicus_glo30.tif")
EGM2008_GEOID = os.path.join(SRC_DIR, "egm2008.tif")
ATTRIBUTION_TXT = "ATTRIBUTION.txt"

BAKE_JSON = gp.BAKE_JSON
SURFACE_FILE = gp.BAKE_SURFACE_FILE
HEIGHTMAP_FILE = gp.BAKE_HEIGHTMAP_FILE
LAT_FILE = gp.BAKE_LAT_FILE
LON_FILE = gp.BAKE_LON_FILE
TILESET_JSON = "tileset.json"
TILE_CONTENT_DIR = "tiles"         # the .glb files, next to tileset.json
VERIFY_JSON = "verify.json"

# A tile is TILE_QUADS x TILE_QUADS grid squares (TILE_QUADS + 1 vertices a side) at every level; it equals a
# Landscape section, so a bake that fits the Landscape (a multiple of 126 quads) also fits the tile quadtree.
TILE_QUADS = 63

# glTF binary container (the .glb header and its two chunks)
GLB_MAGIC = 0x46546C67
GLB_VERSION = 2
GLB_CHUNK_JSON = 0x4E4F534A
GLB_CHUNK_BIN = 0x004E4942

CM_PER_M = 100.0
EPSG_WGS84 = 4326            # lon/lat
EPSG_WGS84_3D = "EPSG:4979"  # lon/lat/ellipsoidal height
EPSG_WGS84_ECEF = "EPSG:4978"
NODATA = -32767.0            # in the DEM and geoid files the pipeline writes

# Korea, for files that carry no coordinate system: the systems NGII products come in, most likely first, and the
# lon/lat box a sheet must land in (west, south, east, north).
KOREAN_CRS_CANDIDATES = ("EPSG:5186", "EPSG:5179", "EPSG:5181", "EPSG:5174", "EPSG:5185", "EPSG:5187", "EPSG:5188",
                         "EPSG:32652", "EPSG:4326")
KOREA_LONLAT_BOX = (124.0, 33.0, 132.0, 39.6)

# WGS84 ellipsoid
A = 6378137.0
F = 1.0 / 298.257223563
E2 = F * (2.0 - F)
ECEF_TO_GEODETIC_ITERATIONS = 5


def stored_path(path):
    """A file path as bake.json keeps it: relative to the project (forward slashes) when the file is inside it,
    so the project folder can be moved or renamed; absolute otherwise."""
    full = os.path.abspath(path)
    try:
        rel = os.path.relpath(full, PROJECT_DIR)
    except ValueError:   # another drive
        return full
    return full if rel.startswith("..") else rel.replace("\\", "/")


def source_path(stored):
    """The file a path kept by stored_path names: a relative one is under the project."""
    return stored if os.path.isabs(stored) else os.path.join(PROJECT_DIR, stored)


def read_settings():
    sec = gp.read_settings_section(GAME_INI)
    lat, lon, h = gp.read_origin(sec)
    return {
        "lat": lat,
        "lon": lon,
        "h": h,
        "half_m": float(sec[gp.KEY_REGION_HALF_SIZE_M]),
        "geoid_m": float(sec.get(gp.KEY_GEOID_UNDULATION_M, "0")),
    }


def write_settings(values):
    """Rewrites key=value lines in the GeoSyncSettings section, keeping comments and order."""
    with open(GAME_INI, encoding="utf-8") as f:
        lines = f.read().splitlines()
    in_sec, done = False, set()
    for i, line in enumerate(lines):
        s = line.strip()
        if s.startswith("["):
            in_sec = s == "[" + SETTINGS_SECTION + "]"
            continue
        if in_sec and "=" in s and not s.startswith(";"):
            key = s.split("=", 1)[0].strip()
            if key in values:
                lines[i] = "%s=%s" % (key, values[key])
                done.add(key)
    missing = set(values) - done
    if missing:
        raise RuntimeError("keys not found in %s: %s" % (GAME_INI, sorted(missing)))
    with open(GAME_INI, "w", encoding="utf-8", newline="\n") as f:
        f.write("\n".join(lines) + "\n")


def geodetic_to_ecef(lat_deg, lon_deg, h):
    lat, lon = np.radians(lat_deg), np.radians(lon_deg)
    sl, cl = np.sin(lat), np.cos(lat)
    n = A / np.sqrt(1.0 - E2 * sl * sl)
    return np.stack([(n + h) * cl * np.cos(lon), (n + h) * cl * np.sin(lon), (n * (1.0 - E2) + h) * sl], axis=-1)


def ecef_to_geodetic(p):
    """Bowring start plus Newton refinement; well below a micrometre for terrain heights."""
    x, y, z = p[..., 0], p[..., 1], p[..., 2]
    lon = np.arctan2(y, x)
    r = np.hypot(x, y)
    lat = np.arctan2(z, r * (1.0 - E2))
    for _ in range(ECEF_TO_GEODETIC_ITERATIONS):
        sl = np.sin(lat)
        n = A / np.sqrt(1.0 - E2 * sl * sl)
        h = r / np.cos(lat) - n
        lat = np.arctan2(z, r * (1.0 - E2 * n / (n + h)))
    sl = np.sin(lat)
    n = A / np.sqrt(1.0 - E2 * sl * sl)
    h = r / np.cos(lat) - n
    return np.degrees(lat), np.degrees(lon), h


class Frame:
    """WGS84 local tangent plane at the origin, with the Unreal axis convention."""

    def __init__(self, lat, lon, h):
        self.lat, self.lon, self.h = lat, lon, h
        self.o = geodetic_to_ecef(lat, lon, h)
        p, l = math.radians(lat), math.radians(lon)
        # Rows: east, north, up unit vectors in ECEF.
        self.r = np.array([
            [-math.sin(l), math.cos(l), 0.0],
            [-math.sin(p) * math.cos(l), -math.sin(p) * math.sin(l), math.cos(p)],
            [math.cos(p) * math.cos(l), math.cos(p) * math.sin(l), math.sin(p)],
        ])

    def enu_to_ecef(self, enu):
        return self.o + enu @ self.r

    def ecef_to_enu(self, p):
        return (p - self.o) @ self.r.T

    def unreal_to_ecef(self, ue_cm):
        e = ue_cm[..., 0] / CM_PER_M
        n = -ue_cm[..., 1] / CM_PER_M
        u = ue_cm[..., 2] / CM_PER_M
        return self.enu_to_ecef(np.stack([e, n, u], axis=-1))

    def ecef_to_unreal(self, p):
        enu = self.ecef_to_enu(p)
        return np.stack([enu[..., 0] * CM_PER_M, -enu[..., 1] * CM_PER_M, enu[..., 2] * CM_PER_M], axis=-1)

    def unreal_to_geodetic(self, ue_cm):
        return ecef_to_geodetic(self.unreal_to_ecef(ue_cm))

    def geodetic_to_unreal(self, lat, lon, h):
        return self.ecef_to_unreal(geodetic_to_ecef(lat, lon, h))


def frame_from_settings(settings=None):
    s = settings or read_settings()
    return Frame(s["lat"], s["lon"], s["h"])


REGION_BOUNDS_STEPS = 9  # points per side: the box of a square on the tangent plane bulges between its corners


def region_bounds_deg(frame, half_m, margin_m=0.0):
    """Lon/lat box that contains the square region (plus margin) at ground level."""
    k = half_m + margin_m
    corners = []
    for e in np.linspace(-k, k, REGION_BOUNDS_STEPS):
        for n in np.linspace(-k, k, REGION_BOUNDS_STEPS):
            corners.append([e * CM_PER_M, -n * CM_PER_M, 0.0])
    lat, lon, _ = frame.unreal_to_geodetic(np.array(corners))
    return float(lon.min()), float(lat.min()), float(lon.max()), float(lat.max())


class RasterSampler:
    """Bilinear sampling of a single-band raster (any CRS) at WGS84 lon/lat. NaN where no data."""

    def __init__(self, path, band=1):
        import rasterio
        from pyproj import CRS, Transformer

        with rasterio.open(path) as ds:
            self.data = ds.read(band).astype(np.float64)
            if ds.nodata is not None:
                self.data[self.data == ds.nodata] = np.nan
            self.inv = ~ds.transform
            self.crs = ds.crs
            self.path = path
            self.res = ds.res
            self.units = ds.units[band - 1] if ds.units else None
        self.to_src = Transformer.from_crs(CRS.from_epsg(EPSG_WGS84), CRS.from_user_input(self.crs.to_wkt()), always_xy=True)

    def sample(self, lon, lat):
        x, y = self.to_src.transform(lon, lat)
        col, row = self.inv * (np.asarray(x), np.asarray(y))
        # GDAL convention: pixel (r, c) covers [c, c+1); its value sits at the centre (c + 0.5).
        c = col - 0.5
        r = row - 0.5
        c0 = np.floor(c).astype(np.int64)
        r0 = np.floor(r).astype(np.int64)
        fc = c - c0
        fr = r - r0
        h, w = self.data.shape
        ok = (c0 >= 0) & (r0 >= 0) & (c0 + 1 < w) & (r0 + 1 < h)
        c0c = np.clip(c0, 0, w - 2)
        r0c = np.clip(r0, 0, h - 2)
        d = self.data
        v = (d[r0c, c0c] * (1 - fc) * (1 - fr) + d[r0c, c0c + 1] * fc * (1 - fr)
             + d[r0c + 1, c0c] * (1 - fc) * fr + d[r0c + 1, c0c + 1] * fc * fr)
        return np.where(ok, v, np.nan)


def region_grid_geodetic(frame, half_m, steps):
    """(lat, lon) of a steps x steps grid over the square region at Unreal Z = 0, rows south to north."""
    k = np.linspace(-half_m, half_m, steps)
    e, n = np.meshgrid(k, k)
    lat, lon, _ = frame.unreal_to_geodetic(np.stack([e.ravel() * CM_PER_M, -n.ravel() * CM_PER_M, np.zeros(e.size)], -1))
    return lat, lon


def load_bake_info(bake_dir):
    return load_json(os.path.join(bake_dir, BAKE_JSON))


def load_bake_surface(bake_dir, info, dtype=np.float64):
    """The baked Unreal Z (cm) per grid vertex as [row, col], rows going south."""
    n = info["grid"]["verts"]
    return np.fromfile(os.path.join(bake_dir, SURFACE_FILE), dtype=np.float32).astype(dtype).reshape(n, n)


def load_bake_lat_lon(bake_dir, info):
    n = info["grid"]["verts"]
    return (np.fromfile(os.path.join(bake_dir, LAT_FILE)).reshape(n, n),
            np.fromfile(os.path.join(bake_dir, LON_FILE)).reshape(n, n))


def save_json(path, obj):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        json.dump(obj, f, indent=1, ensure_ascii=False)


def load_json(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)
