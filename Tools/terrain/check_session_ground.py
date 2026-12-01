"""Checks a run_session.ps1 folder against the baked terrain (run with Tools/.venv).

  Tools/.venv/Scripts/python.exe Tools/terrain/check_session_ground.py Saved/Sessions/<run>

From the server's MGRS log line per player per second: feet position "ue" (Unreal frame) and the MGRS and
elevation the server computes for exactly that position ("mgrs_now", "elev_now"):
  G-1 players stand on the baked surface: the gap between the capsule's round bottom (radius 34 cm) and the
      nearest surface triangle (the Landscape's) lies between -1 cm and the floor distance the character keeps
      (2.4 cm) + 1 cm. Fixes the server marks "air" (falling, jumping) only must not be under the ground.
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


def closest_on_triangles(p, a, b, c):
    """Closest points on triangles (a, b, c) to points p, all [n, 3] (Ericson, Real-Time Collision Detection 5.1.5)."""
    ab, ac, ap = b - a, c - a, p - a
    d1, d2 = (ab * ap).sum(-1), (ac * ap).sum(-1)
    bp = p - b
    d3, d4 = (ab * bp).sum(-1), (ac * bp).sum(-1)
    cp = p - c
    d5, d6 = (ab * cp).sum(-1), (ac * cp).sum(-1)
    va = d3 * d6 - d5 * d4
    vb = d5 * d2 - d1 * d6
    vc = d1 * d4 - d3 * d2
    denom = va + vb + vc
    with np.errstate(divide="ignore", invalid="ignore"):
        v = vb / denom
        w = vc / denom
        out = a + ab * v[:, None] + ac * w[:, None]  # inside the face
        t_ab = d1 / (d1 - d3)
        t_ac = d2 / (d2 - d6)
        t_bc = (d4 - d3) / ((d4 - d3) + (d5 - d6))
    regions = [  # applied in order, so later (Ericson's earlier) tests take precedence
        ((va <= 0) & (d4 - d3 >= 0) & (d5 - d6 >= 0), b + (c - b) * t_bc[:, None]),
        ((vb <= 0) & (d2 >= 0) & (d6 <= 0), a + ac * t_ac[:, None]),
        ((d6 >= 0) & (d5 <= d6), c),
        ((vc <= 0) & (d1 >= 0) & (d3 <= 0), a + ab * t_ab[:, None]),
        ((d3 >= 0) & (d4 <= d3), b),
        ((d1 <= 0) & (d2 <= 0), a),
    ]
    for mask, q in regions:
        out = np.where(mask[:, None], q, out)
    return out


def capsule_clearance(Z, info, ue, radius):
    """Gap between the capsule's bottom hemisphere (feet at ue) and the surface triangles, in cm."""
    n = info["grid"]["verts"]
    sp = info["grid"]["spacing_cm"]
    x0, y0 = info["grid"]["first_vertex_cm"]
    centre = ue + np.array([0.0, 0.0, radius])
    i0 = np.floor((ue[:, 0] - x0) / sp).astype(int)
    j0 = np.floor((ue[:, 1] - y0) / sp).astype(int)
    best = np.full(len(ue), np.inf)

    def vert(i, j):
        i, j = np.clip(i, 0, n - 1), np.clip(j, 0, n - 1)
        return np.stack([x0 + i * sp, y0 + j * sp, Z[j, i]], -1)

    for dj in (-1, 0, 1):  # the cell and its neighbours: the grid (~10 m) is far wider than the capsule
        for di in (-1, 0, 1):
            i, j = i0 + di, j0 + dj
            a, b, c, d = vert(i, j), vert(i + 1, j), vert(i, j + 1), vert(i + 1, j + 1)
            for t in ((a, b, d), (a, d, c)):  # the Landscape's NW-SE split, as in surface_z
                q = closest_on_triangles(centre, *t)
                best = np.minimum(best, np.linalg.norm(centre - q, axis=-1))
    below = ue[:, 2] < surface_z(Z, info, ue[:, 0], ue[:, 1])[0] - radius  # centre under the ground: negative
    return np.where(below, -best, best) - radius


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
    gap = capsule_clearance(Z, info, ue, CAPSULE_RADIUS_CM)
    # "air" (logs from 2026-12-02 on): falling or jumping, e.g. briefly over a crest at walking speed.
    air = np.array([bool(r.get("air", 0)) for r in rows])
    off = (gap < -1.0) | (~air & (gap > FLOOR_GAP_CM + 1.0))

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
        "G1_capsule_gap_cm": {"on_ground": {"min": float(gap[~air].min()), "median": float(np.median(gap[~air])),
                                            "max": float(gap[~air].max())} if (~air).any() else None,
                              "allowed": [-1.0, FLOOR_GAP_CM + 1.0],
                              "in_air_fixes": int(air.sum()),
                              "in_air_max_cm": float(gap[air].max()) if air.any() else None,
                              "max_slope_deg": float(slope.max()), "outside_allowed": int(off.sum()),
                              "examples": [{"ue": rows[k]["ue"], "gap_cm": float(gap[k]), "feet_minus_surface_cm": float(dz[k]),
                                            "slope_deg": float(slope[k]), "air": bool(air[k])}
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
