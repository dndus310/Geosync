"""Creates the GeoSync50 maps. Run inside the editor:

UnrealEditor-Cmd.exe GeoSync50.uproject -run=pythonscript -script="<path>/Tools/create_maps.py" -unattended -nosplash

L_Lobby       empty lobby (GeoLobbyGameMode via GlobalDefaultGameMode)
L_Transition  empty seamless-travel transition map
L_World       10 km x 10 km placeholder floor (stands in for the baked heightfield),
              PlayerStart, lights, and a CesiumGeoreference at the region origin.
"""

import configparser
import os

import unreal

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())


def region_origin():
    cfg = configparser.ConfigParser(strict=False, interpolation=None)
    cfg.read(os.path.join(PROJECT_DIR, "Config", "DefaultGame.ini"), encoding="utf-8-sig")
    sec = cfg["/Script/GeoSync50.GeoSyncSettings"]
    return float(sec["OriginLatitude"]), float(sec["OriginLongitude"]), float(sec["OriginHeight"])


def new_level(path):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not les.new_level(path):
        raise RuntimeError("could not create " + path)
    return les


def spawn(cls, location=unreal.Vector(0, 0, 0), rotation=unreal.Rotator(0, 0, 0), label=None):
    actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(cls, location, rotation)
    if label:
        actor.set_actor_label(label)
    return actor


def build_world():
    lat, lon, h = region_origin()

    floor = spawn(unreal.StaticMeshActor, label="PlaceholderFloor_10km")
    mesh = unreal.EditorAssetLibrary.load_asset("/Engine/BasicShapes/Plane.Plane")
    floor.static_mesh_component.set_static_mesh(mesh)
    # The basic plane is 100 cm x 100 cm: 10,000x makes 10 km x 10 km, centred on the origin.
    floor.set_actor_scale3d(unreal.Vector(10000.0, 10000.0, 1.0))
    floor.static_mesh_component.set_collision_profile_name("BlockAll")

    spawn(unreal.PlayerStart, unreal.Vector(0, 0, 120), label="PlayerStart_Origin")

    sun = spawn(unreal.DirectionalLight, unreal.Vector(0, 0, 1000), unreal.Rotator(0, -50, 30), label="Sun")
    sun.light_component.set_atmosphere_sun_light(True)
    spawn(unreal.SkyAtmosphere, label="SkyAtmosphere")
    sky = spawn(unreal.SkyLight, label="SkyLight")
    sky.light_component.set_editor_property("real_time_capture", True)

    geo = spawn(unreal.CesiumGeoreference, label="CesiumGeoreference")
    geo.set_origin_longitude_latitude_height(unreal.Vector(lon, lat, h))
    unreal.log("GeoSync50: L_World origin lon=%.7f lat=%.7f h=%.2f" % (lon, lat, h))


def main():
    for path, builder in (("/Game/Maps/L_Lobby", None), ("/Game/Maps/L_Transition", None), ("/Game/Maps/L_World", build_world)):
        les = new_level(path)
        if builder:
            builder()
        les.save_current_level()
        unreal.log("GeoSync50: saved " + path)


main()
