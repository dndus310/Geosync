"""The rules a training area must meet, and the errors the server answers with. No HTTP framework, no database.

An error is (HTTP status, code, message). The codes are a contract with the game, which shows its own text for
them (GeoAreaEditorWidgets.cpp); the messages are for people reading the API.
"""

import re
import unicodedata

STATUS_NOT_FOUND = 404
STATUS_CONFLICT = 409
STATUS_INVALID = 422

CODE_NOT_FOUND = "not_found"
CODE_STALE = "stale"
CODE_NAME_TAKEN = "name_taken"
CODE_NAME_EMPTY = "name_empty"
CODE_NAME_TOO_LONG = "name_too_long"
CODE_NAME_CONTROL = "name_control"
CODE_BOUNDS = "bounds"
CODE_MGRS = "mgrs"

# Zone, band, 100 km square, then 1 km .. 1 m digits (an even number of them).
MGRS_RE = re.compile(r"^\d{1,2}[C-HJ-NP-X][A-HJ-NP-Z]{2}(\d{2}|\d{4}|\d{6}|\d{8}|\d{10})$")
NAME_FORM = "NFC"
CONTROL_CATEGORY = "C"   # Unicode general categories Cc, Cf, Cs, Co, Cn


class AreaError(Exception):
    """A request the server refuses: the HTTP status and the {"code", "message"} it answers with."""

    def __init__(self, status: int, code: str, message: str):
        super().__init__(message)
        self.status, self.code, self.message = status, code, message

    def detail(self) -> dict:
        return {"code": self.code, "message": self.message}


def not_found() -> AreaError:
    return AreaError(STATUS_NOT_FOUND, CODE_NOT_FOUND, "no such training area")


def stale() -> AreaError:
    return AreaError(STATUS_CONFLICT, CODE_STALE, "someone else changed this training area first")


def name_taken() -> AreaError:
    return AreaError(STATUS_CONFLICT, CODE_NAME_TAKEN, "a training area with this name already exists")


def clean_name(name: str, name_max: int) -> tuple[str, str]:
    """Returns (display name, unique key) or raises a 422 AreaError."""
    shown = unicodedata.normalize(NAME_FORM, (name or "").strip())
    if not shown:
        raise AreaError(STATUS_INVALID, CODE_NAME_EMPTY, "name is empty")
    if len(shown) > name_max:
        raise AreaError(STATUS_INVALID, CODE_NAME_TOO_LONG, f"name is longer than {name_max} characters")
    if any(unicodedata.category(ch).startswith(CONTROL_CATEGORY) for ch in shown):
        raise AreaError(STATUS_INVALID, CODE_NAME_CONTROL, "name contains control characters")
    return shown, shown.casefold()


def check_bounds(center_lat: float, center_lon: float, south: float, west: float, north: float, east: float):
    if not (south <= center_lat <= north and west <= center_lon <= east):
        raise AreaError(STATUS_INVALID, CODE_BOUNDS, "bounds must contain the center (and must not cross longitude 180)")


def clean_mgrs(mgrs: str) -> str:
    """Returns the reference as stored (trimmed, upper case) or raises a 422 AreaError."""
    compact = re.sub(r"\s+", "", mgrs).upper()
    if not MGRS_RE.match(compact):
        raise AreaError(STATUS_INVALID, CODE_MGRS, "mgrs is not an MGRS reference")
    return mgrs.strip().upper()
