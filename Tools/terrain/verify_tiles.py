"""Independent check of the tileset: reads every .glb back, converts its vertices to WGS84 with pyproj
(not with terrain_common's frame code) and compares them with the DEM + geoid and with the baked grid.

  Tools/.venv/Scripts/python.exe Tools/terrain/verify_tiles.py

Checks
  T-1 leaf tiles: every non-skirt vertex lies on the DEM surface (h = H_dem + N) within --tol-m
  T-2 leaf tiles: vertices are the baked grid vertices (Unreal frame via pyproj + the same origin) within 1 mm
  T-3 tileset: every child region is inside its parent region; leaves have geometric error 0
  T-4 frame: terrain_common's ENU code agrees with pyproj EPSG:4979 -> 4978 at 100 points within 1 mm
Writes Saved/Terrain/tiles/verify.json.
"""

import argparse
import json
import os
import struct

import numpy as np
from pyproj import Transformer

import terrain_common as tc


def read_glb(path):
    with open(path, "rb") as f:
        data = f.read()
    magic, _, _ = struct.unpack_from("<III", data, 0)
    assert magic == 0x46546C67, path
    jlen, _ = struct.unpack_from("<II", data, 12)
    gltf = json.loads(data[20:20 + jlen])
    blen, _ = struct.unpack_from("<II", data, 20 + jlen)
    binary = data[28 + jlen:28 + jlen + blen]
    acc = gltf["accessors"][0]
    view = gltf["bufferViews"][acc["bufferView"]]
    pos = np.frombuffer(binary, dtype="<f4", count=acc["count"] * 3, offset=view["byteOffset"]).reshape(-1, 3).astype(np.float64)
    t = np.array(gltf["nodes"][0]["translation"])
    g = pos + t  # glTF Y-up
    return np.stack([g[:, 0], -g[:, 2], g[:, 1]], -1)  # back to Z-up ECEF


def walk(node, parent=None, out=None):
    out = [] if out is None else out
    out.append((node, parent))
    for c in node.get("children", []):
        walk(c, node, out)
    return out


def main():
    src = os.path.join(tc.TERRAIN_DIR, "src")
    ap = argparse.ArgumentParser()
    ap.add_argument("--tiles", default=os.path.join(tc.TERRAIN_DIR, "tiles"))
    ap.add_argument("--bake", default=os.path.join(tc.TERRAIN_DIR, "bake"))
    ap.add_argument("--tol-m", type=float, default=0.01)
    args = ap.parse_args()

    info = tc.load_json(os.path.join(args.bake, "bake.json"))
    tileset = tc.load_json(os.path.join(args.tiles, "tileset.json"))
    n = info["grid"]["verts"]
    Z = np.fromfile(os.path.join(args.bake, "surface_cm.f32"), dtype=np.float32).reshape(n, n)
    dem = tc.RasterSampler(info["sources"]["dem"])
    gsrc = info["sources"]["geoid"]
    geoid = tc.RasterSampler(gsrc) if os.path.exists(gsrc) else None
    const_n = float(gsrc.split()[1]) if gsrc.startswith("constant") else 0.0
    to_geo = Transformer.from_crs("EPSG:4978", "EPSG:4979", always_xy=True)
    to_ecef = Transformer.from_crs("EPSG:4979", "EPSG:4978", always_xy=True)
    o = info["origin"]

    # Independent ENU frame from pyproj's origin and a textbook rotation.
    ox, oy, oz = to_ecef.transform(o["lon"], o["lat"], o["h"])
    p, l = np.radians(o["lat"]), np.radians(o["lon"])
    R = np.array([[-np.sin(l), np.cos(l), 0], [-np.sin(p) * np.cos(l), -np.sin(p) * np.sin(l), np.cos(p)],
                  [np.cos(p) * np.cos(l), np.cos(p) * np.sin(l), np.sin(p)]])

    nodes = walk(tileset["root"])
    leaves = [nd for nd, _ in nodes if "children" not in nd]
    m = 64
    worst_dem, worst_grid, count = 0.0, 0.0, 0
    sp = info["grid"]["spacing_cm"]
    x0, y0 = info["grid"]["first_vertex_cm"]
    for nd in leaves:
        ecef = read_glb(os.path.join(args.tiles, nd["content"]["uri"]))[:m * m]
        lon, lat, h = to_geo.transform(ecef[:, 0], ecef[:, 1], ecef[:, 2])
        H = dem.sample(lon, lat)
        N = geoid.sample(lon, lat) if geoid else np.full_like(H, const_n)
        worst_dem = max(worst_dem, float(np.max(np.abs(h - (H + N)))))
        enu = (ecef - np.array([ox, oy, oz])) @ R.T
        ue = np.stack([enu[:, 0] * 100, -enu[:, 1] * 100, enu[:, 2] * 100], -1)
        i = np.rint((ue[:, 0] - x0) / sp).astype(int)
        j = np.rint((ue[:, 1] - y0) / sp).astype(int)
        dxy = np.hypot(ue[:, 0] - (x0 + i * sp), ue[:, 1] - (y0 + j * sp))
        dz = np.abs(ue[:, 2] - Z[j, i])
        worst_grid = max(worst_grid, float(np.max(dxy)), float(np.max(dz)))
        count += len(ecef)

    bad_nesting = 0
    for nd, parent in nodes:
        if parent is None:
            continue
        a, b = nd["boundingVolume"]["region"], parent["boundingVolume"]["region"]
        eps = 1e-12
        if a[0] < b[0] - eps or a[1] < b[1] - eps or a[2] > b[2] + eps or a[3] > b[3] + eps or a[4] < b[4] - 1e-6 or a[5] > b[5] + 1e-6:
            bad_nesting += 1
    leaf_err = max(nd["geometricError"] for nd in leaves)

    rng = np.random.default_rng(7)
    pts = np.column_stack([rng.uniform(-5e5, 5e5, 100), rng.uniform(-5e5, 5e5, 100), rng.uniform(-5e3, 4e4, 100)])
    frame = tc.Frame(o["lat"], o["lon"], o["h"])
    mine = frame.unreal_to_ecef(pts)
    enu = np.column_stack([pts[:, 0] / 100, -pts[:, 1] / 100, pts[:, 2] / 100])
    ref = np.array([ox, oy, oz]) + enu @ R
    lat_m, lon_m, h_m = tc.ecef_to_geodetic(mine)
    lon_r, lat_r, h_r = to_geo.transform(ref[:, 0], ref[:, 1], ref[:, 2])
    frame_err = max(float(np.max(np.linalg.norm(mine - ref, axis=1))),
                    float(np.max(np.abs(h_m - h_r))),
                    float(np.max(np.abs(lat_m - lat_r))) * 111000, float(np.max(np.abs(lon_m - lon_r))) * 88000)

    result = {
        "tiles": len(nodes), "leaves": len(leaves), "leaf_vertices_checked": count,
        "T1_max_dem_diff_m": worst_dem, "T1_pass": worst_dem <= args.tol_m,
        "T2_max_grid_diff_cm": worst_grid, "T2_pass": worst_grid <= 0.1,
        "T3_bad_nesting": bad_nesting, "T3_leaf_geometric_error": leaf_err, "T3_pass": bad_nesting == 0 and leaf_err == 0,
        "T4_max_frame_diff_m": frame_err, "T4_pass": frame_err <= 0.001,
    }
    result["pass"] = all(v for k, v in result.items() if k.endswith("_pass"))
    tc.save_json(os.path.join(args.tiles, "verify.json"), result)
    print(json.dumps(result, indent=1))


if __name__ == "__main__":
    main()
