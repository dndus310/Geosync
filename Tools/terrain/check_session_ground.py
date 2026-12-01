"""Checks a run_session.ps1 folder against the baked terrain (run with Tools/.venv).

  Tools/.venv/Scripts/python.exe Tools/terrain/check_session_ground.py Saved/Sessions/<run>

From the server's MGRS log line per player per second: feet position "ue" (Unreal frame) and the MGRS and
elevation the server computes for exactly that position ("mgrs_now", "elev_now"):
  G-1 players stand on the baked surface: feet Z - surface Z (surface = the Landscape's triangles) lies
      between -1 cm and the floor gap the character keeps on that slope: 2.4 cm + capsule radius
      * (1/cos(slope) - 1) + 1 cm (the capsule's round bottom touches a slope off-centre)
  G-2 the elevation equals h - GeoidUndulationM with h computed independently by pyproj (0.1 m steps, rounded)
  G-3 the MGRS text equals one computed independently with pyproj (UTM zone of the point, truncated)
  For information: elevation minus the raw DEM there. Players stand on the 10 m Landscape triangles, not
  on the 30 m DEM's bilinear surface, and the server uses one geoid value for the region, so this spreads
  by about a metre on rough surface-model ground; T-1 (verify_tiles.py) checks the grid against the DEM.
Writes ground.json into the folder.
"""

import glob
import json
import math
import os
import sys

import numpy as np
from pyproj import Transformer

import terrain_common as tc

BANDS = "CDEFGHJKLMNPQRSTUVWXX"
COLUMNS = ["STUVWXYZ", "ABCDEFGH", "JKLMNPQR"]
ROWS = "ABCDEFGHJKLMNPQRSTUV"


CAPSULE_RADIUS_CM = 34.0
FLOOR_GAP_CM = 2.4  # UCharacterMovementComponent::MAX_FLOOR_DIST


def surface_z(Z, info, x, y):
    n = info["grid"]["verts"]
    sp = info["grid"]["spacing_cm"]
    x0, y0 = info["grid"]["first_vertex_cm"]
    fi, fj = (x - x0) / sp, (y - y0) / sp
    i = np.clip(np.floor(fi).astype(int), 0, n - 2)
    j = np.clip(np.floor(fj).astype(int), 0, n - 2)
    u, v = fi - i, fj - j
    z00, z10, z01, z11 = Z[j, i], Z[j, i + 1], Z[j + 1, i], Z[j + 1, i + 1]
    up = u >= v
    z = np.where(up, z00 + u * (z10 - z00) + v * (z11 - z10), z00 + v * (z01 - z00) + u * (z11 - z01))
    # Gradient of that triangle (cm per cm), for the slope.
    gx = np.where(up, z10 - z00, z11 - z01) / sp
    gy = np.where(up, z11 - z10, z01 - z00) / sp
    return z, np.degrees(np.arctan(np.hypot(gx, gy)))


def mgrs_text(lat, lon):
    zone = int(math.floor((lon + 180) / 6)) % 60 + 1
    tr = Transformer.from_crs("EPSG:4326", "EPSG:%d" % (32600 + zone if lat >= 0 else 32700 + zone), always_xy=True)
    e, n = tr.transform(lon, lat)
    band = BANDS[int(math.floor(lat / 8 + 10))]
    col = COLUMNS[zone % 3][int(math.floor(e / 100000)) - 1]
    row = ROWS[(int(math.floor(n / 100000)) + (5 if zone % 2 == 0 else 0)) % 20]
    edge = min(e - math.floor(e), math.ceil(e) - e, n - math.floor(n), math.ceil(n) - n)
    return "%02d%s%s%s%05d%05d" % (zone, band, col, row, int(math.floor(e)) % 100000, int(math.floor(n)) % 100000), edge


def independent_geodetic(ue, s):
    """Unreal cm -> WGS84 with pyproj and a textbook ENU rotation (not terrain_common's frame code)."""
    to_ecef = Transformer.from_crs("EPSG:4979", "EPSG:4978", always_xy=True)
    to_geo = Transformer.from_crs("EPSG:4978", "EPSG:4979", always_xy=True)
    o = np.array(to_ecef.transform(s["lon"], s["lat"], s["h"]))
    p, l = np.radians(s["lat"]), np.radians(s["lon"])
    R = np.array([[-np.sin(l), np.cos(l), 0], [-np.sin(p) * np.cos(l), -np.sin(p) * np.sin(l), np.cos(p)],
                  [np.cos(p) * np.cos(l), np.cos(p) * np.sin(l), np.sin(p)]])
    enu = np.column_stack([ue[:, 0], -ue[:, 1], ue[:, 2]]) / 100.0
    x = o + enu @ R
    lon, lat, h = to_geo.transform(x[:, 0], x[:, 1], x[:, 2])
    return np.asarray(lat), np.asarray(lon), np.asarray(h)


def main(run):
    bake_dir = os.path.join(tc.TERRAIN_DIR, "bake")
    info = tc.load_json(os.path.join(bake_dir, "bake.json"))
    n = info["grid"]["verts"]
    Z = np.fromfile(os.path.join(bake_dir, "surface_cm.f32"), dtype=np.float32).astype(np.float64).reshape(n, n)
    rows = []
    for path in glob.glob(os.path.join(run, "mgrs-server-*.jsonl")):
        with open(path, encoding="utf-8") as f:
            rows += [json.loads(l) for l in f if l.strip()]
    if not rows:
        raise SystemExit("no server MGRS log in " + run)

    settings = tc.read_settings()
    ue = np.array([r["ue"] for r in rows], dtype=np.float64)
    surf, slope = surface_z(Z, info, ue[:, 0], ue[:, 1])
    dz = ue[:, 2] - surf
    gap_max = FLOOR_GAP_CM + CAPSULE_RADIUS_CM * (1.0 / np.cos(np.radians(slope)) - 1.0) + 1.0
    off = (dz < -1.0) | (dz > gap_max)

    lat, lon, h = independent_geodetic(ue, settings)
    elev = np.array([r["elev_now"] for r in rows])
    d_elev = elev - (h - settings["geoid_m"])
    H_dem = tc.RasterSampler(info["sources"]["dem"]).sample(lon, lat)

    # The log rounds positions to 0.1 cm, so a point within ~1.5 mm of a 1 m line can land in the
    # neighbouring square here while the server (unrounded) is right. Those are counted apart.
    mismatched, at_line = [], []
    for r, la, lo in zip(rows, lat, lon):
        ref, edge = mgrs_text(float(la), float(lo))
        if ref != r["mgrs_now"]:
            item = {"name": r["name"], "now": r["now"], "server": r["mgrs_now"], "pyproj": ref, "to_line_mm": edge * 1000}
            (at_line if edge < 0.0015 else mismatched).append(item)

    result = {
        "fixes": len(rows), "players": len({r["id"] for r in rows}),
        "G1_feet_minus_surface_cm": {"min": float(dz.min()), "median": float(np.median(dz)), "max": float(dz.max()),
                                     "max_slope_deg": float(slope.max()), "outside_allowed": int(off.sum()),
                                     "examples": [{"ue": rows[k]["ue"], "dz_cm": float(dz[k]), "slope_deg": float(slope[k])}
                                                  for k in np.flatnonzero(off)[:5]]},
        "G1_pass": not off.any(),
        # 0.05 m: the fix rounds elevation to 0.1 m; + 1 mm: the log rounds positions to 0.1 cm.
        "G2_elev_minus_pyproj_m": {"min": float(d_elev.min()), "max": float(d_elev.max()), "allowed": 0.051},
        "G2_pass": float(np.max(np.abs(d_elev))) <= 0.051,
        "info_elev_minus_raw_dem_m": {"min": float((elev - H_dem).min()), "median": float(np.median(elev - H_dem)),
                                      "max": float((elev - H_dem).max())},
        "G3_mgrs_mismatches": len(mismatched), "G3_examples": mismatched[:5],
        "G3_on_a_1m_line_within_log_rounding": len(at_line), "G3_line_examples": at_line[:3],
        "G3_pass": not mismatched,
        "extent_m": {"x": [float(ue[:, 0].min() / 100), float(ue[:, 0].max() / 100)],
                     "y": [float(ue[:, 1].min() / 100), float(ue[:, 1].max() / 100)],
                     "elev": [float(elev.min()), float(elev.max())]},
    }
    result["pass"] = result["G1_pass"] and result["G2_pass"] and result["G3_pass"]
    tc.save_json(os.path.join(run, "ground.json"), result)
    print(json.dumps(result, indent=1, ensure_ascii=False))


if __name__ == "__main__":
    main(sys.argv[1])
