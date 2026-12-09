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

import json
import os
import random
import struct
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Tools"))
import geosync_editor as ed  # noqa: E402
import geosync_paths as gp  # noqa: E402

BAKE_DIR = ed.project_path(*gp.BAKE_PARTS)

# bake.json must have been made for the origin in DefaultGame.ini
ORIGIN_TOL_DEG = 1e-9
ORIGIN_TOL_M = 1e-6

# The Landscape check
CHECK_SEED = 11
CHECK_POINTS = 400           # inside grid squares
CHECK_VERTEX_POINTS = 200    # on grid vertices
# Height quantization is ScaleZ/128 cm per step (bake.json); allow a centimetre.
CHECK_TOL_CM = 1.0


def load_bake():
    with open(os.path.join(BAKE_DIR, gp.BAKE_JSON), encoding="utf-8") as f:
        return json.load(f)


def check_origin(bake, lat, lon, h):
    o = bake["origin"]
    if abs(o["lat"] - lat) > ORIGIN_TOL_DEG or abs(o["lon"] - lon) > ORIGIN_TOL_DEG or abs(o["h"] - h) > ORIGIN_TOL_M:
        raise RuntimeError("bake.json origin %s differs from DefaultGame.ini (%f, %f, %f): bake again" % (o, lat, lon, h))


def remove_old_terrain(eas):
    """The placeholder floor, an earlier Landscape and any placed tileset."""
    for a in ed.all_actors():
        label = a.get_actor_label()
        if (label in (gp.LABEL_PLACEHOLDER_FLOOR, gp.LABEL_TERRAIN_COLLISION)
                or isinstance(a, (unreal.LandscapeProxy, unreal.Cesium3DTileset))):
            ed.log("removing " + label)
            eas.destroy_actor(a)


def import_landscape(bake):
    ls = bake["landscape"]
    landscape = unreal.GeoTerrainEditorLibrary.import_heightfield(
        os.path.join(BAKE_DIR, gp.BAKE_HEIGHTMAP_FILE), bake["grid"]["verts"], ls["quads_per_section"],
        ls["sections_per_component"], unreal.Vector(*ls["location_cm"]), unreal.Vector(*ls["scale"]),
        gp.LABEL_TERRAIN_COLLISION)
    if not landscape:
        raise RuntimeError("landscape import failed")
    landscape.set_actor_hidden_in_game(True)
    return landscape


def place_georeference(eas, lat, lon, h):
    """Moves the map's georeference to the origin and removes any other one."""
    geos = [a for a in ed.all_actors()
            if isinstance(a, unreal.CesiumGeoreference) and a.get_actor_label() == gp.LABEL_GEOREFERENCE]
    if len(geos) != 1:
        raise RuntimeError("expected the CesiumGeoreference from create_maps.py in L_World, found %d" % len(geos))
    geo = geos[0]
    geo.set_origin_longitude_latitude_height(unreal.Vector(lon, lat, h))

    for a in ed.all_actors():
        if isinstance(a, unreal.CesiumGeoreference) and a != geo:
            ed.log("removing extra georeference " + a.get_actor_label())
            eas.destroy_actor(a)


def move_player_starts(z_ground_cm):
    for a in ed.all_actors():
        if isinstance(a, unreal.PlayerStart):
            a.set_actor_location(unreal.Vector(0, 0, z_ground_cm + gp.PLAYER_START_ABOVE_GROUND_CM), False, False)


def check_landscape(bake, landscape):
    """Landscape collision vs the bake, inside grid squares and on vertices. A square is two triangles; the tiles
    split it along the north-west/south-east diagonal (x and y both increasing), and so must the Landscape."""
    n = bake["grid"]["verts"]
    with open(os.path.join(BAKE_DIR, gp.BAKE_SURFACE_FILE), "rb") as f:
        surface = struct.unpack("<%df" % (n * n), f.read())
    sp = bake["grid"]["spacing_cm"]
    x0, y0 = bake["grid"]["first_vertex_cm"]
    rnd = random.Random(CHECK_SEED)
    diffs = {"nw_se": [], "ne_sw": []}
    missing = 0
    for _ in range(CHECK_POINTS):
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
    check = {"points": CHECK_POINTS, "missing": missing}
    for k, d in diffs.items():
        d.sort()
        check[k + "_max_diff_cm"] = d[-1] if d else None
        check[k + "_median_diff_cm"] = d[len(d) // 2] if d else None
    vert = []
    for k in range(CHECK_VERTEX_POINTS):
        i, j = rnd.randrange(n), rnd.randrange(n)
        z = unreal.GeoTerrainEditorLibrary.collision_height_at(landscape, x0 + i * sp, y0 + j * sp)
        if z is not None:
            vert.append(abs(z - surface[j * n + i]))
    check["vertex_points"] = len(vert)
    check["vertex_max_diff_cm"] = max(vert) if vert else None
    check["pass"] = (missing == 0 and bool(vert) and check["vertex_max_diff_cm"] <= CHECK_TOL_CM
                     and check["nw_se_max_diff_cm"] is not None and check["nw_se_max_diff_cm"] <= CHECK_TOL_CM)
    return check


def main():
    lat, lon, h = ed.region_origin()
    bake = load_bake()
    check_origin(bake, lat, lon, h)

    les = ed.level_editor()
    if not les.load_level(gp.MAP_WORLD):
        raise RuntimeError("could not load L_World")
    eas = ed.actor_editor()
    remove_old_terrain(eas)
    landscape = import_landscape(bake)
    place_georeference(eas, lat, lon, h)
    move_player_starts(bake["stats"]["z_cm_at_origin"])

    check = check_landscape(bake, landscape)
    with open(os.path.join(BAKE_DIR, gp.BAKE_LANDSCAPE_CHECK_JSON), "w", encoding="utf-8") as f:
        json.dump(check, f, indent=1)
    ed.log("landscape check " + json.dumps(check))

    les.save_current_level()
    n = bake["grid"]["verts"]
    ed.log("saved L_World with terrain (%d x %d)" % (n, n))


main()
