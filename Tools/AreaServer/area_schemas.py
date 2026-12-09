"""The JSON of the REST API: what a request body must look like and how a stored row is answered.

The field names are a contract with the game (GeoTrainingArea.cpp reads and writes the same JSON).
"""

from pydantic import BaseModel, Field

import area_settings as cfg


class Bounds(BaseModel):
    south: float = Field(..., ge=cfg.LAT_MIN, le=cfg.LAT_MAX)
    west: float = Field(..., ge=cfg.LON_MIN, le=cfg.LON_MAX)
    north: float = Field(..., ge=cfg.LAT_MIN, le=cfg.LAT_MAX)
    east: float = Field(..., ge=cfg.LON_MIN, le=cfg.LON_MAX)


class AreaCreate(BaseModel):
    name: str
    author: str = Field("", max_length=cfg.AUTHOR_MAX)
    center_lat: float = Field(..., ge=cfg.LAT_MIN, le=cfg.LAT_MAX, description="degrees, WGS84 (MGRS range)")
    center_lon: float = Field(..., ge=cfg.LON_MIN, le=cfg.LON_MAX)
    mgrs: str = Field(..., description="e.g. 52S CG 23456 78901 (spaces optional)")
    bounds: Bounds


class AreaPatch(BaseModel):
    name: str
    rev: int = Field(..., description="the rev the client last saw")


def area_json(row: dict) -> dict:
    """One training area as the API answers it, from a stored row."""
    return {
        "id": row["id"], "name": row["name"], "author": row["author"],
        "created_at": row["created_at"], "updated_at": row["updated_at"],
        "center_lat": row["center_lat"], "center_lon": row["center_lon"], "mgrs": row["mgrs"],
        "bounds": {"south": row["south"], "west": row["west"], "north": row["north"], "east": row["east"]},
        "rev": row["rev"],
    }


def list_json(list_rev: int, rows: list) -> dict:
    return {"list_rev": list_rev, "items": [area_json(r) for r in rows]}


def deleted_json(area_id: str, list_rev: int) -> dict:
    return {"id": area_id, "deleted": True, "list_rev": list_rev}
