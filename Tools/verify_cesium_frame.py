"""Checks that GeoMgrs (used by the server, without Cesium) converts Unreal positions exactly like
Cesium for Unreal does on clients. Run inside the editor:

UnrealEditor-Cmd.exe GeoSync50.uproject -run=pythonscript -script="<path>/Tools/verify_cesium_frame.py" -unattended -nosplash

Writes Saved/cesium_frame_check.json and logs PASS or FAIL.
"""

import configparser
import json
import os

import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
TOL_DEG = 1e-9   # about 0.1 mm
# 1 mm. With the origin above the ellipsoid (OriginHeight 52 m), Cesium Native takes the frame's up axis
# from the ellipsoid gradient at the origin point, GeographicLib from the true geodetic normal: they differ
# by about (h/N) e^2 sin(lat) cos(lat) = 2.6e-8 rad, i.e. 0.13 mm of height at 5 km. MGRS works in 1 m
# squares and 0.1 m elevation, so this is far below anything a player sees.
TOL_H = 1e-3


def main():
    unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level("/Game/Maps/L_World")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    geos = [a for a in actors if isinstance(a, unreal.CesiumGeoreference)]
    if len(geos) != 1:
        raise RuntimeError("expected one CesiumGeoreference in L_World, found %d" % len(geos))
    geo = geos[0]
    origin = geo.get_origin_longitude_latitude_height()
    lon0, lat0, h0 = origin.x, origin.y, origin.z

    points = []
    for x in (-500000.0, -123456.7, 0.0, 250000.0, 500000.0):
        for y in (-500000.0, 0.0, 333333.3, 500000.0):
            for z in (-5000.0, 0.0, 30000.0):
                points.append(unreal.Vector(x, y, z))

    worst = {"lon": 0.0, "lat": 0.0, "h": 0.0}
    rows = []
    for p in points:
        c = geo.transform_unreal_position_to_longitude_latitude_height(p)
        g = unreal.GeoMgrsLibrary.unreal_to_lon_lat_height(p, lat0, lon0, h0)
        d = {"lon": abs(c.x - g.x), "lat": abs(c.y - g.y), "h": abs(c.z - g.z)}
        for k in worst:
            worst[k] = max(worst[k], d[k])
        rows.append({"ue": [p.x, p.y, p.z], "cesium": [c.x, c.y, c.z], "geomgrs": [g.x, g.y, g.z]})

    # Every tileset must use this georeference, and it must sit at the configured origin.
    tilesets = [a for a in actors if isinstance(a, unreal.Cesium3DTileset)]
    unbound = [t.get_actor_label() for t in tilesets if t.get_editor_property("georeference") != geo]
    cfg = configparser.ConfigParser(strict=False, interpolation=None)
    cfg.read(os.path.join(PROJECT_DIR, "Config", "DefaultGame.ini"), encoding="utf-8-sig")
    sec = cfg["/Script/GeoSync50.GeoSyncSettings"]
    ini = [float(sec["OriginLongitude"]), float(sec["OriginLatitude"]), float(sec["OriginHeight"])]
    origin_ok = abs(ini[0] - lon0) < 1e-12 and abs(ini[1] - lat0) < 1e-12 and abs(ini[2] - h0) < 1e-9

    ok = worst["lon"] < TOL_DEG and worst["lat"] < TOL_DEG and worst["h"] < TOL_H and not unbound and origin_ok
    result = {"ok": ok, "origin": [lon0, lat0, h0], "origin_matches_ini": origin_ok, "tilesets": len(tilesets),
              "tilesets_not_on_this_georeference": unbound, "points": len(points), "worst": worst, "rows": rows}
    out = os.path.join(PROJECT_DIR, "Saved", "cesium_frame_check.json")
    os.makedirs(os.path.dirname(out), exist_ok=True)
    with open(out, "w", encoding="utf-8") as f:
        json.dump(result, f, indent=1)
    unreal.log("GeoSync50 cesium frame check %s: %d points, worst lon %.3g deg, lat %.3g deg, h %.3g m -> %s"
               % ("PASS" if ok else "FAIL", len(points), worst["lon"], worst["lat"], worst["h"], out))


main()
