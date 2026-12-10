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

DEFAULT_TOL_M = 0.01           # T-1
GRID_TOL_CM = 0.1              # T-2
FRAME_TOL_M = 0.001            # T-4
REGION_EPS_RAD = 1e-12         # T-3: slack on a region's edges
REGION_EPS_M = 1e-6            #      and on its heights
TILE_GRID_VERTS = (tc.TILE_QUADS + 1) ** 2   # a tile's own vertices come first, its skirt after them

FRAME_POINTS = 100             # T-4: random points in the Unreal frame (cm)
FRAME_SEED = 7
FRAME_XY_RANGE_CM = (-5e5, 5e5)
FRAME_Z_RANGE_CM = (-5e3, 4e4)
M_PER_DEG_LAT = 111000         # rough, only to put T-4's angle differences in metres
M_PER_DEG_LON = 88000          # at Korea's latitude

GLB_HEADER = "<III"            # magic, version, length
GLB_CHUNK_HEADER = "<II"       # length, type
GLB_HEADER_BYTES = struct.calcsize(GLB_HEADER)
GLB_CHUNK_HEADER_BYTES = struct.calcsize(GLB_CHUNK_HEADER)


def read_glb(path):
    with open(path, "rb") as f:
        data = f.read()
    magic, _, _ = struct.unpack_from(GLB_HEADER, data, 0)
    assert magic == tc.GLB_MAGIC, path
    jlen, _ = struct.unpack_from(GLB_CHUNK_HEADER, data, GLB_HEADER_BYTES)
    json_at = GLB_HEADER_BYTES + GLB_CHUNK_HEADER_BYTES
    gltf = json.loads(data[json_at:json_at + jlen])
    blen, _ = struct.unpack_from(GLB_CHUNK_HEADER, data, json_at + jlen)
    bin_at = json_at + jlen + GLB_CHUNK_HEADER_BYTES
    binary = data[bin_at:bin_at + blen]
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


class IndependentFrame:
    """The ENU frame at the origin from pyproj and a textbook rotation (not terrain_common's frame code)."""

    def __init__(self, origin):
        self.to_geo = Transformer.from_crs(tc.EPSG_WGS84_ECEF, tc.EPSG_WGS84_3D, always_xy=True)
        to_ecef = Transformer.from_crs(tc.EPSG_WGS84_3D, tc.EPSG_WGS84_ECEF, always_xy=True)
        ox, oy, oz = to_ecef.transform(origin["lon"], origin["lat"], origin["h"])
        self.o = np.array([ox, oy, oz])
        p, l = np.radians(origin["lat"]), np.radians(origin["lon"])
        self.R = np.array([[-np.sin(l), np.cos(l), 0], [-np.sin(p) * np.cos(l), -np.sin(p) * np.sin(l), np.cos(p)],
                           [np.cos(p) * np.cos(l), np.cos(p) * np.sin(l), np.sin(p)]])

    def ecef_to_unreal(self, ecef):
        enu = (ecef - self.o) @ self.R.T
        return np.stack([enu[:, 0] * 100, -enu[:, 1] * 100, enu[:, 2] * 100], -1)

    def unreal_to_ecef(self, ue):
        enu = np.column_stack([ue[:, 0] / 100, -ue[:, 1] / 100, ue[:, 2] / 100])
        return self.o + enu @ self.R


def geoid_source(info):
    """N (m) for arrays of lon/lat as bake.json describes it: a raster, a constant, or none."""
    gsrc = info["sources"]["geoid"]
    const_n = float(gsrc.split()[1]) if gsrc.startswith("constant") else 0.0
    is_file = not gsrc.startswith("constant") and gsrc != "none"
    geoid = tc.RasterSampler(tc.source_path(gsrc)) if is_file and os.path.exists(tc.source_path(gsrc)) else None
    return lambda lon, lat: geoid.sample(lon, lat) if geoid else np.full_like(np.asarray(lon), const_n)


def check_leaves(leaves, tiles_dir, info, Z, ind):
    """T-1 and T-2. Returns (worst DEM difference m, worst grid difference cm, vertices checked)."""
    dem = tc.RasterSampler(tc.source_path(info["sources"]["dem"]))
    geoid_at = geoid_source(info)
    worst_dem, worst_grid, count = 0.0, 0.0, 0
    sp = info["grid"]["spacing_cm"]
    x0, y0 = info["grid"]["first_vertex_cm"]
    for nd in leaves:
        ecef = read_glb(os.path.join(tiles_dir, nd["content"]["uri"]))[:TILE_GRID_VERTS]
        lon, lat, h = ind.to_geo.transform(ecef[:, 0], ecef[:, 1], ecef[:, 2])
        H = dem.sample(lon, lat)
        N = geoid_at(lon, lat)
        worst_dem = max(worst_dem, float(np.max(np.abs(h - (H + N)))))
        ue = ind.ecef_to_unreal(ecef)
        i = np.rint((ue[:, 0] - x0) / sp).astype(int)
        j = np.rint((ue[:, 1] - y0) / sp).astype(int)
        dxy = np.hypot(ue[:, 0] - (x0 + i * sp), ue[:, 1] - (y0 + j * sp))
        dz = np.abs(ue[:, 2] - Z[j, i])
        worst_grid = max(worst_grid, float(np.max(dxy)), float(np.max(dz)))
        count += len(ecef)
    return worst_dem, worst_grid, count


def count_bad_nesting(nodes):
    """T-3: children whose region sticks out of their parent's."""
    bad = 0
    for nd, parent in nodes:
        if parent is None:
            continue
        a, b = nd["boundingVolume"]["region"], parent["boundingVolume"]["region"]
        eps = REGION_EPS_RAD
        if (a[0] < b[0] - eps or a[1] < b[1] - eps or a[2] > b[2] + eps or a[3] > b[3] + eps
                or a[4] < b[4] - REGION_EPS_M or a[5] > b[5] + REGION_EPS_M):
            bad += 1
    return bad


def frame_difference_m(origin, ind):
    """T-4: terrain_common's frame against the independent one, at random points."""
    rng = np.random.default_rng(FRAME_SEED)
    pts = np.column_stack([rng.uniform(*FRAME_XY_RANGE_CM, FRAME_POINTS), rng.uniform(*FRAME_XY_RANGE_CM, FRAME_POINTS),
                           rng.uniform(*FRAME_Z_RANGE_CM, FRAME_POINTS)])
    frame = tc.Frame(origin["lat"], origin["lon"], origin["h"])
    mine = frame.unreal_to_ecef(pts)
    ref = ind.unreal_to_ecef(pts)
    lat_m, lon_m, h_m = tc.ecef_to_geodetic(mine)
    lon_r, lat_r, h_r = ind.to_geo.transform(ref[:, 0], ref[:, 1], ref[:, 2])
    return max(float(np.max(np.linalg.norm(mine - ref, axis=1))),
               float(np.max(np.abs(h_m - h_r))),
               float(np.max(np.abs(lat_m - lat_r))) * M_PER_DEG_LAT, float(np.max(np.abs(lon_m - lon_r))) * M_PER_DEG_LON)


def verify(tiles_dir, bake_dir, tol_m):
    info = tc.load_bake_info(bake_dir)
    tileset = tc.load_json(os.path.join(tiles_dir, tc.TILESET_JSON))
    Z = tc.load_bake_surface(bake_dir, info, np.float32)
    ind = IndependentFrame(info["origin"])

    nodes = walk(tileset["root"])
    leaves = [nd for nd, _ in nodes if "children" not in nd]
    worst_dem, worst_grid, count = check_leaves(leaves, tiles_dir, info, Z, ind)
    bad_nesting = count_bad_nesting(nodes)
    leaf_err = max(nd["geometricError"] for nd in leaves)
    frame_err = frame_difference_m(info["origin"], ind)

    result = {
        "tiles": len(nodes), "leaves": len(leaves), "leaf_vertices_checked": count,
        "T1_max_dem_diff_m": worst_dem, "T1_pass": worst_dem <= tol_m,
        "T2_max_grid_diff_cm": worst_grid, "T2_pass": worst_grid <= GRID_TOL_CM,
        "T3_bad_nesting": bad_nesting, "T3_leaf_geometric_error": leaf_err, "T3_pass": bad_nesting == 0 and leaf_err == 0,
        "T4_max_frame_diff_m": frame_err, "T4_pass": frame_err <= FRAME_TOL_M,
    }
    result["pass"] = all(v for k, v in result.items() if k.endswith("_pass"))
    return result


def parse_args(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("--tiles", default=tc.TILES_DIR)
    ap.add_argument("--bake", default=tc.BAKE_DIR)
    ap.add_argument("--tol-m", type=float, default=DEFAULT_TOL_M)
    return ap.parse_args(argv)


def main(argv=None):
    args = parse_args(argv)
    result = verify(args.tiles, args.bake, args.tol_m)
    tc.save_json(os.path.join(args.tiles, tc.VERIFY_JSON), result)
    print(json.dumps(result, indent=1))


if __name__ == "__main__":
    main()
