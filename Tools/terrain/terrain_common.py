"""Shared helpers for the terrain pipeline (run with Tools/.venv, which has rasterio and pyproj).

Frame: the Unreal frame is Cesium's frame at the region origin (see Source/GeoMgrs):
  Unreal X = east, Y = south, Z = up, in cm, on the WGS84 local tangent plane at
  (OriginLatitude, OriginLongitude, OriginHeight) from Config/DefaultGame.ini.
"""

import configparser
import json
import math
import os

import numpy as np

PROJECT_DIR = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
TERRAIN_DIR = os.path.join(PROJECT_DIR, "Saved", "Terrain")
GAME_INI = os.path.join(PROJECT_DIR, "Config", "DefaultGame.ini")
SETTINGS_SECTION = "/Script/GeoSync50.GeoSyncSettings"

A = 6378137.0
F = 1.0 / 298.257223563
E2 = F * (2.0 - F)


def read_settings():
    cfg = configparser.ConfigParser(strict=False, interpolation=None)
    cfg.optionxform = str
    cfg.read(GAME_INI, encoding="utf-8-sig")
    sec = cfg[SETTINGS_SECTION]
    return {
        "lat": float(sec["OriginLatitude"]),
        "lon": float(sec["OriginLongitude"]),
        "h": float(sec["OriginHeight"]),
        "half_m": float(sec["RegionHalfSizeM"]),
        "geoid_m": float(sec.get("GeoidUndulationM", "0")),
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
    for _ in range(5):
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
        e = ue_cm[..., 0] / 100.0
        n = -ue_cm[..., 1] / 100.0
        u = ue_cm[..., 2] / 100.0
        return self.enu_to_ecef(np.stack([e, n, u], axis=-1))

    def ecef_to_unreal(self, p):
        enu = self.ecef_to_enu(p)
        return np.stack([enu[..., 0] * 100.0, -enu[..., 1] * 100.0, enu[..., 2] * 100.0], axis=-1)

    def unreal_to_geodetic(self, ue_cm):
        return ecef_to_geodetic(self.unreal_to_ecef(ue_cm))

    def geodetic_to_unreal(self, lat, lon, h):
        return self.ecef_to_unreal(geodetic_to_ecef(lat, lon, h))


def frame_from_settings(settings=None):
    s = settings or read_settings()
    return Frame(s["lat"], s["lon"], s["h"])


def region_bounds_deg(frame, half_m, margin_m=0.0):
    """Lon/lat box that contains the square region (plus margin) at ground level."""
    k = half_m + margin_m
    corners = []
    for e in np.linspace(-k, k, 9):
        for n in np.linspace(-k, k, 9):
            corners.append([e * 100.0, -n * 100.0, 0.0])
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
        self.to_src = Transformer.from_crs(CRS.from_epsg(4326), CRS.from_user_input(self.crs.to_wkt()), always_xy=True)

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


def save_json(path, obj):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "w", encoding="utf-8") as f:
        json.dump(obj, f, indent=1, ensure_ascii=False)


def load_json(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)
