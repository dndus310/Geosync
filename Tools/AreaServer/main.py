"""
Training area server for GeoSync50: the shared list of training areas behind the area editor screen.

Same approach as the TestGLTF asset server (Tools/AssetServer there): FastAPI + one SQLite file, JSON over REST,
self-hosted Swagger UI, offline install from a wheels folder.

- A name is unique after trimming, NFC normalisation and case folding (UNIQUE index on name_key), so two PCs
  creating the same name at once get one 201 and one 409.
- Every item has a rev; PATCH and DELETE must send the rev they saw, otherwise 409 stale (no silent overwrite).
- list_rev rises on every change; GET /areas?if_rev=N answers 304 with no body while nothing changed.

Run:  run_server.bat [port]   (default 8090)
      .venv\\Scripts\\python -m uvicorn main:app --host 0.0.0.0 --port 8090
DB:   areas.db next to this file, or the path in AREA_SERVER_DB.
"""

import os
import re
import sqlite3
import unicodedata
import uuid
from datetime import datetime, timezone
from pathlib import Path

from fastapi import FastAPI, HTTPException, Query, Response
from fastapi.openapi.docs import get_swagger_ui_html
from fastapi.staticfiles import StaticFiles
from pydantic import BaseModel, Field

BASE = Path(__file__).resolve().parent
DB = Path(os.environ.get("AREA_SERVER_DB") or (BASE / "areas.db"))
NAME_MAX = 40
MGRS_RE = re.compile(r"^\d{1,2}[C-HJ-NP-X][A-HJ-NP-Z]{2}(\d{2}|\d{4}|\d{6}|\d{8}|\d{10})$")

app = FastAPI(title="GeoSync50 Area Server", version="0.1.0", docs_url=None, redoc_url=None)
if (BASE / "static").is_dir():
    app.mount("/static", StaticFiles(directory=BASE / "static"), name="static")


@app.get("/docs", include_in_schema=False)
def swagger_ui():
    # Self-hosted Swagger UI: works without internet (FastAPI's default /docs loads from a CDN)
    return get_swagger_ui_html(
        openapi_url=app.openapi_url,
        title=app.title + " - Swagger UI",
        swagger_js_url="/static/swagger/swagger-ui-bundle.js",
        swagger_css_url="/static/swagger/swagger-ui.css",
        swagger_favicon_url="data:,",
    )


# ---------------------------------------------------------------- DB
def db():
    # autocommit mode; writers open BEGIN IMMEDIATE themselves so concurrent writers queue instead of failing
    con = sqlite3.connect(DB, timeout=30, isolation_level=None)
    con.row_factory = sqlite3.Row
    return con


def init_db():
    con = db()
    try:
        con.execute("PRAGMA journal_mode=WAL")
        con.execute("""CREATE TABLE IF NOT EXISTS areas (
            id TEXT PRIMARY KEY, name TEXT NOT NULL, name_key TEXT NOT NULL UNIQUE, author TEXT NOT NULL,
            created_at TEXT NOT NULL, updated_at TEXT NOT NULL,
            center_lat REAL NOT NULL, center_lon REAL NOT NULL, mgrs TEXT NOT NULL,
            south REAL NOT NULL, west REAL NOT NULL, north REAL NOT NULL, east REAL NOT NULL,
            rev INTEGER NOT NULL)""")
        con.execute("CREATE TABLE IF NOT EXISTS meta (key TEXT PRIMARY KEY, value INTEGER NOT NULL)")
        con.execute("INSERT OR IGNORE INTO meta (key, value) VALUES ('list_rev', 0)")
    finally:
        con.close()


init_db()


def now_iso() -> str:
    return datetime.now(timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")


def list_rev(con) -> int:
    return con.execute("SELECT value FROM meta WHERE key = 'list_rev'").fetchone()[0]


def bump(con) -> int:
    con.execute("UPDATE meta SET value = value + 1 WHERE key = 'list_rev'")
    return list_rev(con)


def row_to_dict(r) -> dict:
    return {
        "id": r["id"], "name": r["name"], "author": r["author"],
        "created_at": r["created_at"], "updated_at": r["updated_at"],
        "center_lat": r["center_lat"], "center_lon": r["center_lon"], "mgrs": r["mgrs"],
        "bounds": {"south": r["south"], "west": r["west"], "north": r["north"], "east": r["east"]},
        "rev": r["rev"],
    }


def fail(status: int, code: str, message: str):
    raise HTTPException(status, detail={"code": code, "message": message})


# ---------------------------------------------------------------- validation
def clean_name(name: str) -> tuple[str, str]:
    """Returns (display name, unique key) or fails with 422."""
    shown = unicodedata.normalize("NFC", (name or "").strip())
    if not shown:
        fail(422, "name_empty", "name is empty")
    if len(shown) > NAME_MAX:
        fail(422, "name_too_long", f"name is longer than {NAME_MAX} characters")
    if any(unicodedata.category(ch).startswith("C") for ch in shown):
        fail(422, "name_control", "name contains control characters")
    return shown, shown.casefold()


class Bounds(BaseModel):
    south: float = Field(..., ge=-80, le=84)
    west: float = Field(..., ge=-180, le=180)
    north: float = Field(..., ge=-80, le=84)
    east: float = Field(..., ge=-180, le=180)


class AreaCreate(BaseModel):
    name: str
    author: str = Field("", max_length=64)
    center_lat: float = Field(..., ge=-80, le=84, description="degrees, WGS84 (MGRS range)")
    center_lon: float = Field(..., ge=-180, le=180)
    mgrs: str = Field(..., description="e.g. 52S CG 23456 78901 (spaces optional)")
    bounds: Bounds


class AreaPatch(BaseModel):
    name: str
    rev: int = Field(..., description="the rev the client last saw")


def check_geo(body: AreaCreate) -> str:
    b = body.bounds
    if not (b.south <= body.center_lat <= b.north and b.west <= body.center_lon <= b.east):
        fail(422, "bounds", "bounds must contain the center (and must not cross longitude 180)")
    compact = re.sub(r"\s+", "", body.mgrs).upper()
    if not MGRS_RE.match(compact):
        fail(422, "mgrs", "mgrs is not an MGRS reference")
    return body.mgrs.strip().upper()


# ---------------------------------------------------------------- API
@app.get("/areas", summary="List training areas (304 while list_rev == if_rev)")
def list_areas(if_rev: int | None = Query(None, description="list_rev the client already holds")):
    con = db()
    try:
        rev = list_rev(con)
        if if_rev is not None and if_rev == rev:
            return Response(status_code=304)
        items = [row_to_dict(r) for r in con.execute("SELECT * FROM areas ORDER BY name_key")]
        return {"list_rev": rev, "items": items}
    finally:
        con.close()


@app.get("/areas/{area_id}", summary="One training area")
def get_area(area_id: str):
    con = db()
    try:
        r = con.execute("SELECT * FROM areas WHERE id = ?", (area_id,)).fetchone()
        if not r:
            fail(404, "not_found", "no such training area")
        return row_to_dict(r)
    finally:
        con.close()


@app.post("/areas", summary="Create a training area", status_code=201)
def create_area(body: AreaCreate):
    name, key = clean_name(body.name)
    mgrs = check_geo(body)
    now = now_iso()
    area_id = uuid.uuid4().hex
    con = db()
    try:
        con.execute("BEGIN IMMEDIATE")
        try:
            con.execute(
                "INSERT INTO areas (id, name, name_key, author, created_at, updated_at, center_lat, center_lon, mgrs,"
                " south, west, north, east, rev) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, 1)",
                (area_id, name, key, body.author.strip(), now, now, body.center_lat, body.center_lon, mgrs,
                 body.bounds.south, body.bounds.west, body.bounds.north, body.bounds.east))
        except sqlite3.IntegrityError:
            con.execute("ROLLBACK")
            fail(409, "name_taken", "a training area with this name already exists")
        bump(con)
        con.execute("COMMIT")
        return row_to_dict(con.execute("SELECT * FROM areas WHERE id = ?", (area_id,)).fetchone())
    finally:
        con.close()


@app.patch("/areas/{area_id}", summary="Rename a training area (rev must match)")
def patch_area(area_id: str, body: AreaPatch):
    name, key = clean_name(body.name)
    con = db()
    try:
        con.execute("BEGIN IMMEDIATE")
        r = con.execute("SELECT rev FROM areas WHERE id = ?", (area_id,)).fetchone()
        if not r:
            con.execute("ROLLBACK")
            fail(404, "not_found", "no such training area")
        if r["rev"] != body.rev:
            con.execute("ROLLBACK")
            fail(409, "stale", "someone else changed this training area first")
        try:
            con.execute("UPDATE areas SET name = ?, name_key = ?, updated_at = ?, rev = rev + 1 WHERE id = ?",
                        (name, key, now_iso(), area_id))
        except sqlite3.IntegrityError:
            con.execute("ROLLBACK")
            fail(409, "name_taken", "a training area with this name already exists")
        bump(con)
        con.execute("COMMIT")
        return row_to_dict(con.execute("SELECT * FROM areas WHERE id = ?", (area_id,)).fetchone())
    finally:
        con.close()


@app.delete("/areas/{area_id}", summary="Delete a training area (rev must match)")
def delete_area(area_id: str, rev: int = Query(..., description="the rev the client last saw")):
    con = db()
    try:
        con.execute("BEGIN IMMEDIATE")
        r = con.execute("SELECT rev FROM areas WHERE id = ?", (area_id,)).fetchone()
        if not r:
            con.execute("ROLLBACK")
            fail(404, "not_found", "no such training area")
        if r["rev"] != rev:
            con.execute("ROLLBACK")
            fail(409, "stale", "someone else changed this training area first")
        con.execute("DELETE FROM areas WHERE id = ?", (area_id,))
        new_rev = bump(con)
        con.execute("COMMIT")
        return {"id": area_id, "deleted": True, "list_rev": new_rev}
    finally:
        con.close()


@app.get("/health", include_in_schema=False)
def health():
    return {"ok": True}
