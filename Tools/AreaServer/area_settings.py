"""Settings of the area server: where things are and the limits of a training area. No other module holds them.

The limits are a contract with the game (Source/GeoSync50): the name length equals the editor's own limit
(UGeoAreaEditorSettings, Naming.MaxChars) and the latitude range is the MGRS range.
"""

import os
from dataclasses import dataclass
from pathlib import Path

BASE_DIR = Path(__file__).resolve().parent

ENV_DB = "AREA_SERVER_DB"   # path of the SQLite file; default: areas.db next to this file
DEFAULT_DB_FILE = "areas.db"
DEFAULT_PORT = 8090         # also in run_server.bat, Tools/geosync_paths.py and the game's AreaServerUrl

APP_TITLE = "GeoSync50 Area Server"
APP_VERSION = "0.1.0"

# Self-hosted Swagger UI: works without internet (FastAPI's default /docs loads from a CDN)
STATIC_DIR = BASE_DIR / "static"
STATIC_URL = "/static"
SWAGGER_JS_URL = STATIC_URL + "/swagger/swagger-ui-bundle.js"
SWAGGER_CSS_URL = STATIC_URL + "/swagger/swagger-ui.css"
SWAGGER_FAVICON_URL = "data:,"
LIST_PAGE = STATIC_DIR / "index.html"   # served at /: the stored areas as a table

NAME_MAX = 40       # characters, after trimming and NFC; the game's editor uses the same number
AUTHOR_MAX = 64
LAT_MIN, LAT_MAX = -80, 84      # degrees, the MGRS range
LON_MIN, LON_MAX = -180, 180

SQLITE_TIMEOUT_S = 30   # how long a writer waits for another writer's transaction


@dataclass(frozen=True)
class Settings:
    db_path: Path
    sqlite_timeout_s: float = SQLITE_TIMEOUT_S
    name_max: int = NAME_MAX


def load(environ=os.environ) -> Settings:
    return Settings(db_path=Path(environ.get(ENV_DB) or (BASE_DIR / DEFAULT_DB_FILE)))
