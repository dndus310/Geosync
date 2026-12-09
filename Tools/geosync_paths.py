"""Project-wide names shared by the Tools scripts: folders, the settings section of DefaultGame.ini, ports,
map paths, session log names.

Standard library only: it is imported by plain scripts (also under `python -I`, which leaves the script's folder
off sys.path, so those scripts add this folder themselves), by the terrain tools in Tools/.venv and by the editor
scripts inside Unreal's Python.

Values that other languages keep a copy of (they cannot import this file) are marked "also in": change both.
"""

import configparser
import os

# ---------------------------------------------------------------- folders

TOOLS_DIR = os.path.dirname(os.path.abspath(__file__))
PROJECT_DIR = os.path.normpath(os.path.join(TOOLS_DIR, ".."))

# Relative to the project folder, as path parts (the editor scripts join them onto unreal.Paths.project_dir()).
GAME_INI_PARTS = ("Config", "DefaultGame.ini")
TERRAIN_PARTS = ("Saved", "Terrain")
BAKE_PARTS = TERRAIN_PARTS + ("bake",)
SESSIONS_PARTS = ("Saved", "Sessions")
CESIUM_FRAME_CHECK_PARTS = ("Saved", "cesium_frame_check.json")
# Also in the game: the layers' default folders "Imagery/Earth" and "Imagery/Korea" under Content
# (GeoAreaEditorSettings.cpp, GeoSyncSettings.h). Staged into packaged builds as they are.
EARTH_IMAGERY_PARTS = ("Content", "Imagery", "Earth")
KOREA_IMAGERY_PARTS = ("Content", "Imagery", "Korea")
AREA_EDITOR_DESIGN_PARTS = ("Design", "AreaEditor.dwocanvas.json")


# Files of a bake (Tools/terrain/bake_terrain.py writes them; import_terrain.py and the tile tools read them).
BAKE_JSON = "bake.json"
BAKE_SURFACE_FILE = "surface_cm.f32"    # float32, Unreal Z (cm) per grid vertex, row 0 = north
BAKE_HEIGHTMAP_FILE = "heightmap.r16"   # uint16 for the Landscape importer
BAKE_LAT_FILE = "lat.f64"
BAKE_LON_FILE = "lon.f64"
BAKE_LANDSCAPE_CHECK_JSON = "landscape_check.json"   # import_terrain.py: Landscape collision against the bake


def project_path(*parts, project_dir=PROJECT_DIR):
    return os.path.join(project_dir, *parts)


GAME_INI = project_path(*GAME_INI_PARTS)
TERRAIN_DIR = project_path(*TERRAIN_PARTS)

# ---------------------------------------------------------------- DefaultGame.ini

SETTINGS_SECTION = "/Script/GeoSync50.GeoSyncSettings"   # UGeoSyncSettings
KEY_ORIGIN_LATITUDE = "OriginLatitude"
KEY_ORIGIN_LONGITUDE = "OriginLongitude"
KEY_ORIGIN_HEIGHT = "OriginHeight"
KEY_REGION_HALF_SIZE_M = "RegionHalfSizeM"
KEY_GEOID_UNDULATION_M = "GeoidUndulationM"
INI_ENCODING = "utf-8-sig"


def read_settings_section(game_ini=GAME_INI):
    """The GeoSyncSettings section of DefaultGame.ini, keys as written."""
    cfg = configparser.ConfigParser(strict=False, interpolation=None)
    cfg.optionxform = str
    cfg.read(game_ini, encoding=INI_ENCODING)
    return cfg[SETTINGS_SECTION]


def read_origin(section):
    """(latitude, longitude, height) of the region origin."""
    return (float(section[KEY_ORIGIN_LATITUDE]), float(section[KEY_ORIGIN_LONGITUDE]),
            float(section[KEY_ORIGIN_HEIGHT]))


# ---------------------------------------------------------------- ports
# Also in run_session.ps1 (-Port, -TilePort), AreaServer/run_server.bat and the URLs in GeoSyncSettings.h and
# Config/DefaultGame.ini (TerrainTilesetUrl, AreaServerUrl).

GAME_PORT = 7777          # dedicated server, UDP
TILE_SERVER_PORT = 8080   # serve_tiles.py
AREA_SERVER_PORT = 8090   # Tools/AreaServer

# ---------------------------------------------------------------- maps and actor labels (editor scripts)

MAP_LOBBY = "/Game/Maps/L_Lobby"
MAP_TRANSITION = "/Game/Maps/L_Transition"
MAP_WORLD = "/Game/Maps/L_World"
MAP_AREA_EDITOR = "/Game/Maps/L_AreaEditor"

LABEL_GEOREFERENCE = "CesiumGeoreference"
LABEL_PLACEHOLDER_FLOOR = "PlaceholderFloor_10km"
LABEL_TERRAIN_COLLISION = "Terrain_Collision"
LABEL_PLAYER_START_ORIGIN = "PlayerStart_Origin"
PLAYER_START_ABOVE_GROUND_CM = 120.0   # the capsule's half height plus a margin

# ---------------------------------------------------------------- session folders (run_session.ps1 writes them)

SERVER_LOG = "server.log"
MGRS_SERVER_LOG_GLOB = "mgrs-server-*.jsonl"
MGRS_CLIENT_LOG_GLOB = "mgrs-client-*.jsonl"
MEMORY_JSON = "memory.json"
SUMMARY_JSON = "summary.json"
GROUND_JSON = "ground.json"
