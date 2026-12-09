"""What the editor scripts share (create_maps.py, create_area_editor_map.py, import_terrain.py,
verify_cesium_frame.py). Runs only inside Unreal's Python.

A script puts this folder on sys.path first (the commandlet does not promise to):

    sys.path.insert(0, os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()), "Tools"))
"""

import os

import unreal

import geosync_paths as gp

PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
LOG_PREFIX = "GeoSync50: "


def project_path(*parts):
    return os.path.join(PROJECT_DIR, *parts)


def settings_section():
    """The GeoSyncSettings section of this project's DefaultGame.ini."""
    return gp.read_settings_section(project_path(*gp.GAME_INI_PARTS))


def region_origin():
    """(latitude, longitude, height) from DefaultGame.ini."""
    return gp.read_origin(settings_section())


def log(message):
    unreal.log(LOG_PREFIX + message)


def level_editor():
    return unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)


def actor_editor():
    return unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def all_actors():
    return actor_editor().get_all_level_actors()


def new_level(path):
    """A new empty level at the asset path, replacing one that exists. Returns the level editor subsystem."""
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    les = level_editor()
    if not les.new_level(path):
        raise RuntimeError("could not create " + path)
    return les


def spawn(cls, location=unreal.Vector(0, 0, 0), rotation=unreal.Rotator(0, 0, 0), label=None):
    actor = actor_editor().spawn_actor_from_class(cls, location, rotation)
    if label:
        actor.set_actor_label(label)
    return actor
