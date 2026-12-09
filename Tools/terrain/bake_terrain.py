"""Bakes the ground surface of the play region in the Unreal frame. Server and clients share it.

  Tools/.venv/Scripts/python.exe Tools/terrain/bake_terrain.py [--dem DEM] [--geoid GRID | --geoid-const N]
                                                              [--quads 1008] [--set-origin-height]

Input  DEM in any CRS GDAL reads (NGII 5 m DEM in EPSG:5186, Copernicus in EPSG:4326, ...), heights above
       the geoid unless --dem-ellipsoidal. Geoid undulation N as a raster (KNGeoid24, EGM2008) or a constant.
Output Saved/Terrain/bake/
       surface_cm.f32   float32 (quads+1)^2, Unreal Z (cm) of the ground at each grid vertex, row 0 = north
       heightmap.r16    the same as uint16 for the Landscape importer (Z = LocZ + (v - 32768) * ScaleZ / 128)
       lat.f64, lon.f64 WGS84 position of each vertex (for textures and checks)
       bake.json        grid, landscape transform, sources, statistics

Grid: vertex (row j, col i) is at Unreal X = -half + i * spacing, Y = -half + j * spacing (cm, Y = south).
Its Z is where the WGS84 ground surface crosses that vertical line of the local tangent frame, so
Earth curvature (about 2 m at 5 km) is baked in and the surface matches Cesium's placement exactly.
"""

import argparse
import datetime
import os
from dataclasses import dataclass

import numpy as np

import terrain_common as tc
import geosync_paths as gp

LANDSCAPE_QUADS_PER_SECTION = tc.TILE_QUADS
LANDSCAPE_SECTIONS_PER_COMPONENT = 2
LANDSCAPE_QUADS_PER_COMPONENT = LANDSCAPE_QUADS_PER_SECTION * LANDSCAPE_SECTIONS_PER_COMPONENT

DEFAULT_QUADS = 1008
SURFACE_ITERATIONS = 4        # fixed-point steps; the residual is printed for each
ORIGIN_GEOID_GRID_STEPS = 21  # --set-origin-height: the region mean of N is taken over this many points a side

# Landscape height encoding: Z = LocZ + (v - 32768) * ScaleZ / 128 (cm), v a uint16.
HEIGHT_MID = 32768.0
HEIGHT_MAX = 65535.0
HEIGHT_STEPS_PER_SCALE = 128.0
HEIGHT_PAD_CM = 100.0   # room above and below the surface
MIN_SCALE_Z = 1.0


def parse_args(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dem", default=tc.COPERNICUS_DEM)
    ap.add_argument("--dem-ellipsoidal", action="store_true", help="DEM heights are already WGS84 ellipsoidal")
    ap.add_argument("--geoid", default=tc.EGM2008_GEOID, help="geoid undulation raster (m)")
    ap.add_argument("--geoid-const", type=float, default=None, help="use this constant N (m) instead of a grid")
    ap.add_argument("--quads", type=int, default=DEFAULT_QUADS, help="grid quads per side, a multiple of 126 (1008: ~10 m, 2016: ~5 m)")
    ap.add_argument("--set-origin-height", action="store_true",
                    help="write OriginHeight (ground at the origin) and GeoidUndulationM (region mean) to DefaultGame.ini first")
    ap.add_argument("--out", default=tc.BAKE_DIR)
    args = ap.parse_args(argv)
    if args.quads % LANDSCAPE_QUADS_PER_COMPONENT:
        ap.error("--quads must be a multiple of %d (Landscape components)" % LANDSCAPE_QUADS_PER_COMPONENT)
    return args


def make_geoid(args):
    """N (m) at lon/lat arrays, from the option that applies: none (ellipsoidal DEM), a constant, or a grid."""
    if args.dem_ellipsoidal:
        return lambda lon, lat: np.zeros_like(np.asarray(lon, dtype=float))
    if args.geoid_const is not None:
        return lambda lon, lat: np.full_like(np.asarray(lon, dtype=float), args.geoid_const)
    return tc.RasterSampler(args.geoid).sample


def origin_height_and_mean_geoid(settings, dem, geoid_at):
    """(ellipsoidal height of the ground at the origin, mean N over the region)."""
    o_lon, o_lat = np.array([settings["lon"]]), np.array([settings["lat"]])
    h0 = float(dem.sample(o_lon, o_lat)[0] + geoid_at(o_lon, o_lat)[0])
    # Mean N over the region, for the server's elevation H = h - N (a constant is good to a few cm here).
    tmp = tc.frame_from_settings(settings)
    k = np.linspace(-1, 1, ORIGIN_GEOID_GRID_STEPS)
    ue = np.stack(np.meshgrid(k, k), -1).reshape(-1, 2) * settings["half_m"] * 100
    g_lat, g_lon, _ = tmp.unreal_to_geodetic(np.column_stack([ue, np.zeros(len(ue))]))
    return h0, float(np.nanmean(geoid_at(g_lon, g_lat)))


@dataclass
class Surface:
    Z: np.ndarray      # Unreal Z (cm) per vertex
    lat: np.ndarray
    lon: np.ndarray
    H: np.ndarray      # orthometric height (m) per vertex
    N: np.ndarray      # geoid undulation (m) per vertex
    spacing_cm: float
    half_cm: float
    horizontal_residual_cm: float


def solve_surface(frame, dem, geoid_at, half_m, quads, log=print) -> Surface:
    """The ground point on each vertical line of the tangent frame, by fixed-point iteration."""
    half_cm = half_m * tc.CM_PER_M
    n = quads + 1
    spacing_cm = 2.0 * half_cm / quads
    axis = -half_cm + np.arange(n) * spacing_cm
    X, Y = np.meshgrid(axis, axis)  # [row j, col i]: X varies along columns (east), Y along rows (south)
    Z = np.zeros_like(X)
    for it in range(SURFACE_ITERATIONS):
        lat, lon, _ = frame.unreal_to_geodetic(np.stack([X, Y, Z], -1))
        H = dem.sample(lon, lat)
        N = geoid_at(lon, lat)
        if np.isnan(H).any() or np.isnan(N).any():
            raise SystemExit("DEM or geoid has no data for %d vertices: the inputs must cover the region" % int(np.isnan(H + N).sum()))
        P = frame.geodetic_to_unreal(lat, lon, H + N)
        horiz = float(np.max(np.hypot(P[..., 0] - X, P[..., 1] - Y)))
        Z = P[..., 2]
        log("iteration %d: horizontal residual %.4f cm" % (it, horiz))
    lat, lon, _ = frame.unreal_to_geodetic(np.stack([X, Y, Z], -1))
    return Surface(Z, lat, lon, dem.sample(lon, lat), geoid_at(lon, lat), spacing_cm, half_cm, horiz)


@dataclass
class Heightmap:
    values: np.ndarray   # uint16
    scale_z: float
    loc_z: float
    quantization_max_error_cm: float


def encode_heightmap(Z) -> Heightmap:
    zmin, zmax = float(Z.min()), float(Z.max())
    scale_z = max((zmax - zmin + 2 * HEIGHT_PAD_CM) * HEIGHT_STEPS_PER_SCALE / HEIGHT_MAX, MIN_SCALE_Z)
    loc_z = (zmin + zmax) / 2.0
    v = np.clip(np.round(HEIGHT_MID + (Z - loc_z) * HEIGHT_STEPS_PER_SCALE / scale_z), 0, HEIGHT_MAX).astype(np.uint16)
    quant_err = float(np.max(np.abs(loc_z + (v.astype(np.float64) - HEIGHT_MID) * scale_z / HEIGHT_STEPS_PER_SCALE - Z)))
    return Heightmap(v, scale_z, loc_z, quant_err)


def bake_info(args, settings, dem, surface: Surface, heightmap: Heightmap) -> dict:
    Z, H, N = surface.Z, surface.H, surface.N
    n = args.quads + 1
    o_idx = n // 2
    half_cm, spacing_cm = surface.half_cm, surface.spacing_cm
    return {
        "created": datetime.datetime.now().isoformat(timespec="seconds"),
        "origin": {"lat": settings["lat"], "lon": settings["lon"], "h": settings["h"]},
        "geoid_undulation_setting_m": settings["geoid_m"],
        "half_m": settings["half_m"],
        "grid": {"verts": n, "quads": args.quads, "spacing_cm": spacing_cm, "first_vertex_cm": [-half_cm, -half_cm],
                 "row_axis": "Unreal +Y (south)", "col_axis": "Unreal +X (east)"},
        "landscape": {
            "location_cm": [-half_cm, -half_cm, heightmap.loc_z],
            "scale": [spacing_cm, spacing_cm, heightmap.scale_z],
            "quads_per_section": LANDSCAPE_QUADS_PER_SECTION,
            "sections_per_component": LANDSCAPE_SECTIONS_PER_COMPONENT,
            "components_per_side": args.quads // LANDSCAPE_QUADS_PER_COMPONENT,
            "quantization_max_error_cm": heightmap.quantization_max_error_cm,
        },
        "sources": {
            "dem": os.path.abspath(args.dem),
            "dem_heights": "ellipsoidal" if args.dem_ellipsoidal else "orthometric (above geoid)",
            "dem_resolution": list(dem.res),
            "dem_crs": dem.crs.to_string(),
            "geoid": ("constant %.3f m" % args.geoid_const) if args.geoid_const is not None else
                     ("none" if args.dem_ellipsoidal else os.path.abspath(args.geoid)),
        },
        "stats": {
            "z_cm_min": float(Z.min()), "z_cm_max": float(Z.max()), "z_cm_at_origin": float(Z[o_idx, o_idx]),
            "orthometric_m_min": float(H.min()), "orthometric_m_max": float(H.max()),
            "geoid_m_min": float(N.min()), "geoid_m_max": float(N.max()), "geoid_m_mean": float(N.mean()),
            "horizontal_residual_cm": surface.horizontal_residual_cm,
        },
    }


def write_bake(out_dir, surface: Surface, heightmap: Heightmap, info: dict):
    os.makedirs(out_dir, exist_ok=True)
    surface.Z.astype(np.float32).tofile(os.path.join(out_dir, tc.SURFACE_FILE))
    heightmap.values.astype("<u2").tofile(os.path.join(out_dir, tc.HEIGHTMAP_FILE))
    surface.lat.tofile(os.path.join(out_dir, tc.LAT_FILE))
    surface.lon.tofile(os.path.join(out_dir, tc.LON_FILE))
    tc.save_json(os.path.join(out_dir, tc.BAKE_JSON), info)


def main(argv=None):
    args = parse_args(argv)
    settings = tc.read_settings()
    dem = tc.RasterSampler(args.dem)
    geoid_at = make_geoid(args)

    if args.set_origin_height:
        h0, n_mean = origin_height_and_mean_geoid(settings, dem, geoid_at)
        tc.write_settings({gp.KEY_ORIGIN_HEIGHT: "%.2f" % h0, gp.KEY_GEOID_UNDULATION_M: "%.2f" % n_mean})
        settings = tc.read_settings()
        print("DefaultGame.ini: OriginHeight=%.2f GeoidUndulationM=%.2f" % (h0, n_mean))

    surface = solve_surface(tc.frame_from_settings(settings), dem, geoid_at, settings["half_m"], args.quads)
    heightmap = encode_heightmap(surface.Z)
    info = bake_info(args, settings, dem, surface, heightmap)
    write_bake(args.out, surface, heightmap, info)

    Z, H, N = surface.Z, surface.H, surface.N
    n = args.quads + 1
    print("grid %d x %d, spacing %.2f cm" % (n, n, surface.spacing_cm))
    print("Z %.1f .. %.1f cm (origin %.1f), H %.1f .. %.1f m, N %.2f .. %.2f m" % (
        Z.min(), Z.max(), Z[n // 2, n // 2], H.min(), H.max(), N.min(), N.max()))
    print("landscape ScaleZ %.4f LocZ %.1f, quantization max %.3f cm" % (
        heightmap.scale_z, heightmap.loc_z, heightmap.quantization_max_error_cm))
    print("wrote", args.out)


if __name__ == "__main__":
    main()
