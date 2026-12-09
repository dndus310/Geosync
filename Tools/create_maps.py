"""Creates the GeoSync50 maps. Run inside the editor:

UnrealEditor-Cmd.exe GeoSync50.uproject -run=pythonscript -script="<path>/Tools/create_maps.py" -unattended -nosplash

L_Lobby       empty lobby (GeoLobbyGameMode via GlobalDefaultGameMode)
L_Transition  empty seamless-travel transition map
L_World       10 km x 10 km placeholder floor (stands in for the baked heightfield),
              PlayerStart, lights, and a CesiumGeoreference at the region origin.
"""

import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Tools"))
import geosync_editor as ed  # noqa: E402
import geosync_paths as gp  # noqa: E402

FLOOR_MESH = "/Engine/BasicShapes/Plane.Plane"
FLOOR_MESH_SIZE_CM = 100.0          # the basic plane is 100 cm x 100 cm
FLOOR_SIZE_CM = 1000000.0           # 10 km x 10 km, centred on the origin
FLOOR_COLLISION_PROFILE = "BlockAll"
SUN_LOCATION = (0, 0, 1000)
SUN_ROTATION = (0, -50, 30)         # roll, pitch, yaw


def build_world():
    lat, lon, h = ed.region_origin()

    floor = ed.spawn(unreal.StaticMeshActor, label=gp.LABEL_PLACEHOLDER_FLOOR)
    mesh = unreal.EditorAssetLibrary.load_asset(FLOOR_MESH)
    floor.static_mesh_component.set_static_mesh(mesh)
    scale = FLOOR_SIZE_CM / FLOOR_MESH_SIZE_CM
    floor.set_actor_scale3d(unreal.Vector(scale, scale, 1.0))
    floor.static_mesh_component.set_collision_profile_name(FLOOR_COLLISION_PROFILE)

    ed.spawn(unreal.PlayerStart, unreal.Vector(0, 0, gp.PLAYER_START_ABOVE_GROUND_CM), label=gp.LABEL_PLAYER_START_ORIGIN)

    sun = ed.spawn(unreal.DirectionalLight, unreal.Vector(*SUN_LOCATION), unreal.Rotator(*SUN_ROTATION), label="Sun")
    sun.light_component.set_atmosphere_sun_light(True)
    ed.spawn(unreal.SkyAtmosphere, label="SkyAtmosphere")
    sky = ed.spawn(unreal.SkyLight, label="SkyLight")
    sky.light_component.set_editor_property("real_time_capture", True)

    geo = ed.spawn(unreal.CesiumGeoreference, label=gp.LABEL_GEOREFERENCE)
    geo.set_origin_longitude_latitude_height(unreal.Vector(lon, lat, h))
    ed.log("L_World origin lon=%.7f lat=%.7f h=%.2f" % (lon, lat, h))


# (asset path, what fills the level or None for an empty one), in the order they are made
LEVELS = (
    (gp.MAP_LOBBY, None),
    (gp.MAP_TRANSITION, None),
    (gp.MAP_WORLD, build_world),
)


def main():
    for path, builder in LEVELS:
        les = ed.new_level(path)
        if builder:
            builder()
        les.save_current_level()
        ed.log("saved " + path)


main()
