"""Puts the baked terrain into L_World. Run inside the editor after Tools/terrain/bake_terrain.py:

UnrealEditor-Cmd.exe GeoSync50.uproject -run=pythonscript -script="<path>/Tools/import_terrain.py" -unattended -nosplash -AllowCommandletRendering

* Removes the 10 km placeholder floor and any earlier terrain actors.
* Terrain_Collision: Landscape from Saved/Terrain/bake/heightmap.r16, hidden in game. The server and
  every client collide with it; it is the same surface as the tiles.
* No Cesium3DTileset in the map: UGeoTerrainSubsystem spawns one at runtime on rendering clients only
  (a placed tileset starts loading during map load on the server and on -nullrhi bots too). Removes
  any earlier Terrain_Tiles and any extra CesiumGeoreference a tileset made.
* Moves the CesiumGeoreference to the current origin (OriginHeight changes when the bake sets it)
  and the PlayerStart onto the ground at the origin.
* Writes Saved/Terrain/bake/landscape_check.json: Landscape height vs the bake at 400 points.
"""

import configparser
import json
import os
import random
import struct

import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
BAKE_DIR = os.path.join(PROJECT_DIR, "Saved", "Terrain", "bake")


def settings():
    cfg = configparser.ConfigParser(strict=False, interpolation=None)
    cfg.optionxform = str
    cfg.read(os.path.join(PROJECT_DIR, "Config", "DefaultGame.ini"), encoding="utf-8-sig")
    return cfg["/Script/GeoSync50.GeoSyncSettings"]


def actors():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()


def main():
    s = settings()
    lat, lon, h = float(s["OriginLatitude"]), float(s["OriginLongitude"]), float(s["OriginHeight"])
    with open(os.path.join(BAKE_DIR, "bake.json"), encoding="utf-8") as f:
        bake = json.load(f)
    o = bake["origin"]
    if abs(o["lat"] - lat) > 1e-9 or abs(o["lon"] - lon) > 1e-9 or abs(o["h"] - h) > 1e-6:
        raise RuntimeError("bake.json origin %s differs from DefaultGame.ini (%f, %f, %f): bake again" % (o, lat, lon, h))

    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not les.load_level("/Game/Maps/L_World"):
        raise RuntimeError("could not load L_World")
    eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    for a in actors():
        label = a.get_actor_label()
        if label in ("PlaceholderFloor_10km", "Terrain_Collision") or isinstance(a, (unreal.LandscapeProxy, unreal.Cesium3DTileset)):
            unreal.log("GeoSync50: removing " + label)
            eas.destroy_actor(a)

    ls = bake["landscape"]
    n = bake["grid"]["verts"]
    landscape = unreal.GeoTerrainEditorLibrary.import_heightfield(
        os.path.join(BAKE_DIR, "heightmap.r16"), n, ls["quads_per_section"], ls["sections_per_component"],
        unreal.Vector(*ls["location_cm"]), unreal.Vector(*ls["scale"]), "Terrain_Collision")
    if not landscape:
        raise RuntimeError("landscape import failed")
    landscape.set_actor_hidden_in_game(True)

    geos = [a for a in actors() if isinstance(a, unreal.CesiumGeoreference) and a.get_actor_label() == "CesiumGeoreference"]
    if len(geos) != 1:
        raise RuntimeError("expected the CesiumGeoreference from create_maps.py in L_World, found %d" % len(geos))
    geo = geos[0]
    geo.set_origin_longitude_latitude_height(unreal.Vector(lon, lat, h))

    for a in actors():
        if isinstance(a, unreal.CesiumGeoreference) and a != geo:
            unreal.log("GeoSync50: removing extra georeference " + a.get_actor_label())
            eas.destroy_actor(a)

    z_origin = bake["stats"]["z_cm_at_origin"]
    for a in actors():
        if isinstance(a, unreal.PlayerStart):
            a.set_actor_location(unreal.Vector(0, 0, z_origin + 120.0), False, False)

    # Landscape collision vs the bake, inside grid squares. A square is two triangles; the tiles split it
    # along the north-west/south-east diagonal (x and y both increasing), and so must the Landscape.
    with open(os.path.join(BAKE_DIR, "surface_cm.f32"), "rb") as f:
        surface = struct.unpack("<%df" % (n * n), f.read())
    sp = bake["grid"]["spacing_cm"]
    x0, y0 = bake["grid"]["first_vertex_cm"]
    rnd = random.Random(11)
    diffs = {"nw_se": [], "ne_sw": []}
    missing = 0
    for _ in range(400):
        x = rnd.uniform(x0, -x0)
        y = rnd.uniform(y0, -y0)
        fi, fj = (x - x0) / sp, (y - y0) / sp
        i, j = min(int(fi), n - 2), min(int(fj), n - 2)
        u, v = fi - i, fj - j
        z00, z10, z01, z11 = surface[j * n + i], surface[j * n + i + 1], surface[(j + 1) * n + i], surface[(j + 1) * n + i + 1]
        nw_se = z00 + u * (z10 - z00) + v * (z11 - z10) if u >= v else z00 + v * (z01 - z00) + u * (z11 - z01)
        ne_sw = z00 + u * (z10 - z00) + v * (z01 - z00) if u + v <= 1 else z11 + (1 - u) * (z01 - z11) + (1 - v) * (z10 - z11)
        # Python binding: a bool return with an out param gives the out value, or None when false.
        z = unreal.GeoTerrainEditorLibrary.collision_height_at(landscape, x, y)
        if z is None:
            missing += 1
            continue
        diffs["nw_se"].append(abs(z - nw_se))
        diffs["ne_sw"].append(abs(z - ne_sw))
    check = {"points": 400, "missing": missing}
    for k, d in diffs.items():
        d.sort()
        check[k + "_max_diff_cm"] = d[-1] if d else None
        check[k + "_median_diff_cm"] = d[len(d) // 2] if d else None
    vert = []
    for k in range(200):
        i, j = rnd.randrange(n), rnd.randrange(n)
        z = unreal.GeoTerrainEditorLibrary.collision_height_at(landscape, x0 + i * sp, y0 + j * sp)
        if z is not None:
            vert.append(abs(z - surface[j * n + i]))
    check["vertex_points"] = len(vert)
    check["vertex_max_diff_cm"] = max(vert) if vert else None
    # Height quantization is ScaleZ/128 cm per step (bake.json); allow a centimetre.
    check["pass"] = (missing == 0 and bool(vert) and check["vertex_max_diff_cm"] <= 1.0
                     and check["nw_se_max_diff_cm"] is not None and check["nw_se_max_diff_cm"] <= 1.0)
    with open(os.path.join(BAKE_DIR, "landscape_check.json"), "w", encoding="utf-8") as f:
        json.dump(check, f, indent=1)
    unreal.log("GeoSync50: landscape check " + json.dumps(check))

    les.save_current_level()
    unreal.log("GeoSync50: saved L_World with terrain (%d x %d)" % (n, n))


main()
