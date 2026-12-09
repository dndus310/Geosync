"""Creates /Game/Maps/L_AreaEditor, the training-area editor level. Run inside the editor:

UnrealEditor-Cmd.exe GeoSync50.uproject -run=pythonscript -script="<path>/Tools/create_area_editor_map.py" -unattended -nosplash

The level is only lights and a CesiumGeoreference with its origin at the earth's centre (true origin), so the whole
globe is in one frame. AGeoAreaEditorGameMode (DefaultEngine.ini GameModeMapPrefixes) spawns the WGS84 ellipsoid
tileset and the editor camera pawn at run time. Only this map is touched (create_maps.py would remake L_World).
"""

import unreal

PATH = "/Game/Maps/L_AreaEditor"


def spawn(cls, location=unreal.Vector(0, 0, 0), rotation=unreal.Rotator(0, 0, 0), label=None):
    actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(cls, location, rotation)
    if label:
        actor.set_actor_label(label)
    return actor


def main():
    if unreal.EditorAssetLibrary.does_asset_exist(PATH):
        unreal.EditorAssetLibrary.delete_asset(PATH)
    les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
    if not les.new_level(PATH):
        raise RuntimeError("could not create " + PATH)

    geo = spawn(unreal.CesiumGeoreference, label="CesiumGeoreference")
    geo.set_editor_property("origin_placement", unreal.OriginPlacement.TRUE_ORIGIN)

    spawn(unreal.PlayerStart, label="PlayerStart")
    sun = spawn(unreal.DirectionalLight, rotation=unreal.Rotator(0, -35, 120), label="Sun")
    sun.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)  # the camera pawn turns it (no night side)
    sun.light_component.set_atmosphere_sun_light(True)
    sun.light_component.set_editor_property("intensity", 6.0)
    sky = spawn(unreal.SkyLight, label="SkyLight")
    sky.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)  # real-time capture needs it (else "lighting needs to be rebuilt")
    sky.light_component.set_editor_property("real_time_capture", True)
    sky.light_component.set_editor_property("intensity", 1.5)
    # The georeference puts the earth's centre at the world origin; the default atmosphere puts the planet's top
    # there instead, which draws the sky shell 6,360 km off the globe.
    atmosphere = spawn(unreal.SkyAtmosphere, label="SkyAtmosphere")
    comp = atmosphere.get_component_by_class(unreal.SkyAtmosphereComponent)
    comp.set_editor_property("transform_mode", unreal.SkyAtmosphereTransformMode.PLANET_CENTER_AT_COMPONENT_TRANSFORM)
    comp.set_editor_property("bottom_radius", 6378.137)

    les.save_current_level()
    unreal.log("GeoSync50: saved " + PATH)


main()
