"""
Training area server for GeoSync50: the shared list of training areas behind the area editor screen.

Same approach as the TestGLTF asset server (Tools/AssetServer there): FastAPI + one SQLite file, JSON over REST,
self-hosted Swagger UI, offline install from a wheels folder.

- A name is unique after trimming, NFC normalisation and case folding (UNIQUE index on name_key), so two PCs
  creating the same name at once get one 201 and one 409.
- Every item has a rev; PATCH and DELETE must send the rev they saw, otherwise 409 stale (no silent overwrite).
- list_rev rises on every change; GET /areas?if_rev=N answers 304 with no body while nothing changed.

Run:  run_server.bat [port]   (default 8090); http://localhost:8090/ lists what is stored, /docs is the API
      .venv\\Scripts\\python -m uvicorn main:app --host 0.0.0.0 --port 8090
DB:   areas.db next to this file, or the path in AREA_SERVER_DB.

This file is the HTTP side only: the routes. The rest is in
  area_settings.py    paths, limits (name length, latitude range), the DB location
  area_rules.py       what a name, bounds and an MGRS reference must look like; the error codes
  area_repository.py  the SQLite storage (unique names, rev, list_rev)
  area_schemas.py     request bodies and the JSON of an answer
"""

import uuid
from datetime import datetime, timezone

from fastapi import FastAPI, Query, Request, Response
from fastapi.openapi.docs import get_swagger_ui_html
from fastapi.responses import FileResponse, JSONResponse
from fastapi.staticfiles import StaticFiles

import area_rules as rules
import area_settings as cfg
from area_repository import AreaRepository
from area_schemas import AreaCreate, AreaPatch, area_json, deleted_json, list_json

TIME_FORMAT = "%Y-%m-%dT%H:%M:%SZ"   # UTC, ISO 8601
STATUS_CREATED = 201
STATUS_NOT_MODIFIED = 304

settings = cfg.load()
areas = AreaRepository(settings.db_path, settings.sqlite_timeout_s)
areas.init()

app = FastAPI(title=cfg.APP_TITLE, version=cfg.APP_VERSION, docs_url=None, redoc_url=None)
if cfg.STATIC_DIR.is_dir():
    app.mount(cfg.STATIC_URL, StaticFiles(directory=cfg.STATIC_DIR), name="static")


@app.exception_handler(rules.AreaError)
def area_error(request: Request, error: rules.AreaError):
    # The same body FastAPI gives an HTTPException: {"detail": {"code", "message"}}
    return JSONResponse({"detail": error.detail()}, status_code=error.status)


@app.get("/", include_in_schema=False)
def list_page():
    """The stored training areas as a page (read-only; it reads GET /areas)."""
    return FileResponse(cfg.LIST_PAGE)


@app.get("/info", include_in_schema=False)
def info():
    """Which database this server holds: the page shows it, so a test server is not taken for the real one."""
    return {"title": cfg.APP_TITLE, "version": cfg.APP_VERSION, "db": str(settings.db_path)}


@app.get("/docs", include_in_schema=False)
def swagger_ui():
    return get_swagger_ui_html(
        openapi_url=app.openapi_url,
        title=app.title + " - Swagger UI",
        swagger_js_url=cfg.SWAGGER_JS_URL,
        swagger_css_url=cfg.SWAGGER_CSS_URL,
        swagger_favicon_url=cfg.SWAGGER_FAVICON_URL,
    )


def now_iso() -> str:
    return datetime.now(timezone.utc).strftime(TIME_FORMAT)


# ---------------------------------------------------------------- API
@app.get("/areas", summary="List training areas (304 while list_rev == if_rev)")
def list_areas(if_rev: int | None = Query(None, description="list_rev the client already holds")):
    rev, rows = areas.list(if_rev)
    if rows is None:
        return Response(status_code=STATUS_NOT_MODIFIED)
    return list_json(rev, rows)


@app.get("/areas/{area_id}", summary="One training area")
def get_area(area_id: str):
    return area_json(areas.get(area_id))


@app.post("/areas", summary="Create a training area", status_code=STATUS_CREATED)
def create_area(body: AreaCreate):
    name, key = rules.clean_name(body.name, settings.name_max)
    b = body.bounds
    rules.check_bounds(body.center_lat, body.center_lon, b.south, b.west, b.north, b.east)
    mgrs = rules.clean_mgrs(body.mgrs)
    now = now_iso()
    return area_json(areas.create({
        "id": uuid.uuid4().hex, "name": name, "name_key": key, "author": body.author.strip(),
        "created_at": now, "updated_at": now,
        "center_lat": body.center_lat, "center_lon": body.center_lon, "mgrs": mgrs,
        "south": b.south, "west": b.west, "north": b.north, "east": b.east,
    }))


@app.patch("/areas/{area_id}", summary="Rename a training area (rev must match)")
def patch_area(area_id: str, body: AreaPatch):
    name, key = rules.clean_name(body.name, settings.name_max)
    return area_json(areas.rename(area_id, body.rev, name, key, now_iso()))


@app.delete("/areas/{area_id}", summary="Delete a training area (rev must match)")
def delete_area(area_id: str, rev: int = Query(..., description="the rev the client last saw")):
    return deleted_json(area_id, areas.delete(area_id, rev))


@app.get("/health", include_in_schema=False)
def health():
    return {"ok": True}
