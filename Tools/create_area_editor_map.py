"""Creates /Game/Maps/L_AreaEditor, the training-area editor level. Run inside the editor:

UnrealEditor-Cmd.exe GeoSync50.uproject -run=pythonscript -script="<path>/Tools/create_area_editor_map.py" -unattended -nosplash

The level is only lights and a CesiumGeoreference with its origin at the earth's centre (true origin), so the whole
globe is in one frame. AGeoAreaEditorGameMode (DefaultEngine.ini GameModeMapPrefixes) spawns the WGS84 ellipsoid
tileset and the editor camera pawn at run time. Only this map is touched (create_maps.py would remake L_World).
"""

import os
import sys

import unreal

sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Tools"))
import geosync_editor as ed  # noqa: E402
import geosync_paths as gp  # noqa: E402

PATH = gp.MAP_AREA_EDITOR
SUN_ROTATION = (0, -35, 120)      # roll, pitch, yaw
SUN_INTENSITY = 6.0
SKY_LIGHT_INTENSITY = 1.5
EARTH_RADIUS_KM = 6378.137        # WGS84 equatorial radius: the sky atmosphere's ground


def main():
    les = ed.new_level(PATH)

    geo = ed.spawn(unreal.CesiumGeoreference, label=gp.LABEL_GEOREFERENCE)
    geo.set_editor_property("origin_placement", unreal.OriginPlacement.TRUE_ORIGIN)

    ed.spawn(unreal.PlayerStart, label="PlayerStart")
    sun = ed.spawn(unreal.DirectionalLight, rotation=unreal.Rotator(*SUN_ROTATION), label="Sun")
    sun.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)  # the camera pawn turns it (no night side)
    sun.light_component.set_atmosphere_sun_light(True)
    sun.light_component.set_editor_property("intensity", SUN_INTENSITY)
    sky = ed.spawn(unreal.SkyLight, label="SkyLight")
    sky.root_component.set_mobility(unreal.ComponentMobility.MOVABLE)  # real-time capture needs it (else "lighting needs to be rebuilt")
    sky.light_component.set_editor_property("real_time_capture", True)
    sky.light_component.set_editor_property("intensity", SKY_LIGHT_INTENSITY)
    # The georeference puts the earth's centre at the world origin; the default atmosphere puts the planet's top
    # there instead, which draws the sky shell 6,360 km off the globe.
    atmosphere = ed.spawn(unreal.SkyAtmosphere, label="SkyAtmosphere")
    comp = atmosphere.get_component_by_class(unreal.SkyAtmosphereComponent)
    comp.set_editor_property("transform_mode", unreal.SkyAtmosphereTransformMode.PLANET_CENTER_AT_COMPONENT_TRANSFORM)
    comp.set_editor_property("bottom_radius", EARTH_RADIUS_KM)

    les.save_current_level()
    ed.log("saved " + PATH)


main()
