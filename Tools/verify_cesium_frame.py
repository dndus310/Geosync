"""Checks that GeoMgrs (used by the server, without Cesium) converts Unreal positions exactly like
Cesium for Unreal does on clients. Run inside the editor:

UnrealEditor-Cmd.exe GeoSync50.uproject -run=pythonscript -script="<path>/Tools/verify_cesium_frame.py" -unattended -nosplash

Writes Saved/cesium_frame_check.json and logs PASS or FAIL.
"""

import json
import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Tools"))
import geosync_editor as ed  # noqa: E402
import geosync_paths as gp  # noqa: E402

TOL_DEG = 1e-9   # about 0.1 mm
# 1 mm. With the origin above the ellipsoid (OriginHeight 52 m), Cesium Native takes the frame's up axis
# from the ellipsoid gradient at the origin point, GeographicLib from the true geodetic normal: they differ
# by about (h/N) e^2 sin(lat) cos(lat) = 2.6e-8 rad, i.e. 0.13 mm of height at 5 km. MGRS works in 1 m
# squares and 0.1 m elevation, so this is far below anything a player sees.
TOL_H = 1e-3
# The georeference in the map against DefaultGame.ini
ORIGIN_TOL_DEG = 1e-12
ORIGIN_TOL_M = 1e-9
# Unreal positions (cm) the two conversions are compared at: every combination
POINTS_X = (-500000.0, -123456.7, 0.0, 250000.0, 500000.0)
POINTS_Y = (-500000.0, 0.0, 333333.3, 500000.0)
POINTS_Z = (-5000.0, 0.0, 30000.0)


def test_points():
    return [unreal.Vector(x, y, z) for x in POINTS_X for y in POINTS_Y for z in POINTS_Z]


def compare_conversions(geo, lat0, lon0, h0, points):
    """(worst difference per component, the rows of the report)."""
    worst = {"lon": 0.0, "lat": 0.0, "h": 0.0}
    rows = []
    for p in points:
        c = geo.transform_unreal_position_to_longitude_latitude_height(p)
        g = unreal.GeoMgrsLibrary.unreal_to_lon_lat_height(p, lat0, lon0, h0)
        d = {"lon": abs(c.x - g.x), "lat": abs(c.y - g.y), "h": abs(c.z - g.z)}
        for k in worst:
            worst[k] = max(worst[k], d[k])
        rows.append({"ue": [p.x, p.y, p.z], "cesium": [c.x, c.y, c.z], "geomgrs": [g.x, g.y, g.z]})
    return worst, rows


def origin_matches_ini(lon0, lat0, h0):
    lat, lon, h = ed.region_origin()
    return abs(lon - lon0) < ORIGIN_TOL_DEG and abs(lat - lat0) < ORIGIN_TOL_DEG and abs(h - h0) < ORIGIN_TOL_M


def main():
    ed.level_editor().load_level(gp.MAP_WORLD)
    actors = ed.all_actors()
    geos = [a for a in actors if isinstance(a, unreal.CesiumGeoreference)]
    if len(geos) != 1:
        raise RuntimeError("expected one CesiumGeoreference in L_World, found %d" % len(geos))
    geo = geos[0]
    origin = geo.get_origin_longitude_latitude_height()
    lon0, lat0, h0 = origin.x, origin.y, origin.z

    points = test_points()
    worst, rows = compare_conversions(geo, lat0, lon0, h0, points)

    # Every tileset must use this georeference, and it must sit at the configured origin.
    tilesets = [a for a in actors if isinstance(a, unreal.Cesium3DTileset)]
    unbound = [t.get_actor_label() for t in tilesets if t.get_editor_property("georeference") != geo]
    origin_ok = origin_matches_ini(lon0, lat0, h0)

    ok = worst["lon"] < TOL_DEG and worst["lat"] < TOL_DEG and worst["h"] < TOL_H and not unbound and origin_ok
    result = {"ok": ok, "origin": [lon0, lat0, h0], "origin_matches_ini": origin_ok, "tilesets": len(tilesets),
              "tilesets_not_on_this_georeference": unbound, "points": len(points), "worst": worst, "rows": rows}
    out = ed.project_path(*gp.CESIUM_FRAME_CHECK_PARTS)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w", encoding="utf-8") as f:
        json.dump(result, f, indent=1)
    unreal.log("GeoSync50 cesium frame check %s: %d points, worst lon %.3g deg, lat %.3g deg, h %.3g m -> %s"
               % ("PASS" if ok else "FAIL", len(points), worst["lon"], worst["lat"], worst["h"], out))


main()
