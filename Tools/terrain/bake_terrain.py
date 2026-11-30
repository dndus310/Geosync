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

import numpy as np

import terrain_common as tc

LANDSCAPE_QUADS_PER_SECTION = 63
LANDSCAPE_SECTIONS_PER_COMPONENT = 2


def main():
    src = os.path.join(tc.TERRAIN_DIR, "src")
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--dem", default=os.path.join(src, "copernicus_glo30.tif"))
    ap.add_argument("--dem-ellipsoidal", action="store_true", help="DEM heights are already WGS84 ellipsoidal")
    ap.add_argument("--geoid", default=os.path.join(src, "egm2008.tif"), help="geoid undulation raster (m)")
    ap.add_argument("--geoid-const", type=float, default=None, help="use this constant N (m) instead of a grid")
    ap.add_argument("--quads", type=int, default=1008, help="grid quads per side, a multiple of 126 (1008: ~10 m, 2016: ~5 m)")
    ap.add_argument("--set-origin-height", action="store_true",
                    help="write OriginHeight (ground at the origin) and GeoidUndulationM (region mean) to DefaultGame.ini first")
    ap.add_argument("--out", default=os.path.join(tc.TERRAIN_DIR, "bake"))
    args = ap.parse_args()

    per_component = LANDSCAPE_QUADS_PER_SECTION * LANDSCAPE_SECTIONS_PER_COMPONENT
    if args.quads % per_component:
        ap.error("--quads must be a multiple of %d (Landscape components)" % per_component)

    settings = tc.read_settings()
    dem = tc.RasterSampler(args.dem)
    geoid = None if (args.dem_ellipsoidal or args.geoid_const is not None) else tc.RasterSampler(args.geoid)

    def geoid_at(lon, lat):
        if args.dem_ellipsoidal:
            return np.zeros_like(np.asarray(lon, dtype=float))
        if args.geoid_const is not None:
            return np.full_like(np.asarray(lon, dtype=float), args.geoid_const)
        return geoid.sample(lon, lat)

    if args.set_origin_height:
        o_lon, o_lat = np.array([settings["lon"]]), np.array([settings["lat"]])
        h0 = float(dem.sample(o_lon, o_lat)[0] + geoid_at(o_lon, o_lat)[0])
        # Mean N over the region, for the server's elevation H = h - N (a constant is good to a few cm here).
        tmp = tc.frame_from_settings(settings)
        ue = np.stack(np.meshgrid(np.linspace(-1, 1, 21), np.linspace(-1, 1, 21)), -1).reshape(-1, 2) * settings["half_m"] * 100
        g_lat, g_lon, _ = tmp.unreal_to_geodetic(np.column_stack([ue, np.zeros(len(ue))]))
        n_mean = float(np.nanmean(geoid_at(g_lon, g_lat)))
        tc.write_settings({"OriginHeight": "%.2f" % h0, "GeoidUndulationM": "%.2f" % n_mean})
        settings = tc.read_settings()
        print("DefaultGame.ini: OriginHeight=%.2f GeoidUndulationM=%.2f" % (h0, n_mean))

    frame = tc.frame_from_settings(settings)
    half_cm = settings["half_m"] * 100.0
    n = args.quads + 1
    spacing_cm = 2.0 * half_cm / args.quads
    axis = -half_cm + np.arange(n) * spacing_cm
    X, Y = np.meshgrid(axis, axis)  # [row j, col i]: X varies along columns (east), Y along rows (south)
    Z = np.zeros_like(X)

    # Fixed-point: find the ground point on each vertical line of the tangent frame.
    for it in range(4):
        lat, lon, _ = frame.unreal_to_geodetic(np.stack([X, Y, Z], -1))
        H = dem.sample(lon, lat)
        N = geoid_at(lon, lat)
        if np.isnan(H).any() or np.isnan(N).any():
            raise SystemExit("DEM or geoid has no data for %d vertices: the inputs must cover the region" % int(np.isnan(H + N).sum()))
        P = frame.geodetic_to_unreal(lat, lon, H + N)
        horiz = float(np.max(np.hypot(P[..., 0] - X, P[..., 1] - Y)))
        Z = P[..., 2]
        print("iteration %d: horizontal residual %.4f cm" % (it, horiz))
    lat, lon, _ = frame.unreal_to_geodetic(np.stack([X, Y, Z], -1))
    H = dem.sample(lon, lat)
    N = geoid_at(lon, lat)

    # Landscape height encoding: Z = LocZ + (v - 32768) * ScaleZ / 128 (cm).
    zmin, zmax = float(Z.min()), float(Z.max())
    pad = 100.0
    scale_z = max((zmax - zmin + 2 * pad) * 128.0 / 65535.0, 1.0)
    loc_z = (zmin + zmax) / 2.0
    v = np.clip(np.round(32768.0 + (Z - loc_z) * 128.0 / scale_z), 0, 65535).astype(np.uint16)
    quant_err = float(np.max(np.abs(loc_z + (v.astype(np.float64) - 32768.0) * scale_z / 128.0 - Z)))

    os.makedirs(args.out, exist_ok=True)
    Z.astype(np.float32).tofile(os.path.join(args.out, "surface_cm.f32"))
    v.astype("<u2").tofile(os.path.join(args.out, "heightmap.r16"))
    lat.tofile(os.path.join(args.out, "lat.f64"))
    lon.tofile(os.path.join(args.out, "lon.f64"))

    o_idx = n // 2
    info = {
        "created": datetime.datetime.now().isoformat(timespec="seconds"),
        "origin": {"lat": settings["lat"], "lon": settings["lon"], "h": settings["h"]},
        "geoid_undulation_setting_m": settings["geoid_m"],
        "half_m": settings["half_m"],
        "grid": {"verts": n, "quads": args.quads, "spacing_cm": spacing_cm, "first_vertex_cm": [-half_cm, -half_cm],
                 "row_axis": "Unreal +Y (south)", "col_axis": "Unreal +X (east)"},
        "landscape": {
            "location_cm": [-half_cm, -half_cm, loc_z],
            "scale": [spacing_cm, spacing_cm, scale_z],
            "quads_per_section": LANDSCAPE_QUADS_PER_SECTION,
            "sections_per_component": LANDSCAPE_SECTIONS_PER_COMPONENT,
            "components_per_side": args.quads // per_component,
            "quantization_max_error_cm": quant_err,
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
            "z_cm_min": zmin, "z_cm_max": zmax, "z_cm_at_origin": float(Z[o_idx, o_idx]),
            "orthometric_m_min": float(H.min()), "orthometric_m_max": float(H.max()),
            "geoid_m_min": float(N.min()), "geoid_m_max": float(N.max()), "geoid_m_mean": float(N.mean()),
            "horizontal_residual_cm": horiz,
        },
    }
    tc.save_json(os.path.join(args.out, "bake.json"), info)
    print("grid %d x %d, spacing %.2f cm" % (n, n, spacing_cm))
    print("Z %.1f .. %.1f cm (origin %.1f), H %.1f .. %.1f m, N %.2f .. %.2f m" % (
        zmin, zmax, Z[o_idx, o_idx], H.min(), H.max(), N.min(), N.max()))
    print("landscape ScaleZ %.4f LocZ %.1f, quantization max %.3f cm" % (scale_z, loc_z, quant_err))
    print("wrote", args.out)


if __name__ == "__main__":
    main()
