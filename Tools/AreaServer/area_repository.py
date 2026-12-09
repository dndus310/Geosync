"""Storage of the training areas: one SQLite file. No HTTP framework.

- name_key is UNIQUE, so two PCs creating the same name at once get one row and one rules.name_taken().
- Every row has a rev; rename and delete take the rev the caller saw, otherwise rules.stale().
- meta.list_rev rises on every change.

Rows are returned as plain dicts keyed by column name (COLUMNS).
"""

import sqlite3
from contextlib import contextmanager
from pathlib import Path
from typing import Optional

import area_rules as rules

TABLE_AREAS = "areas"
TABLE_META = "meta"
META_LIST_REV = "list_rev"
COLUMNS = ("id", "name", "name_key", "author", "created_at", "updated_at", "center_lat", "center_lon", "mgrs",
           "south", "west", "north", "east", "rev")
FIRST_REV = 1

SCHEMA = (
    "PRAGMA journal_mode=WAL",
    f"""CREATE TABLE IF NOT EXISTS {TABLE_AREAS} (
            id TEXT PRIMARY KEY, name TEXT NOT NULL, name_key TEXT NOT NULL UNIQUE, author TEXT NOT NULL,
            created_at TEXT NOT NULL, updated_at TEXT NOT NULL,
            center_lat REAL NOT NULL, center_lon REAL NOT NULL, mgrs TEXT NOT NULL,
            south REAL NOT NULL, west REAL NOT NULL, north REAL NOT NULL, east REAL NOT NULL,
            rev INTEGER NOT NULL)""",
    f"CREATE TABLE IF NOT EXISTS {TABLE_META} (key TEXT PRIMARY KEY, value INTEGER NOT NULL)",
    f"INSERT OR IGNORE INTO {TABLE_META} (key, value) VALUES ('{META_LIST_REV}', 0)",
)


class AreaRepository:
    def __init__(self, db_path: Path, timeout_s: float):
        self.db_path, self.timeout_s = db_path, timeout_s

    # ------------------------------------------------------------ connections
    @contextmanager
    def _connection(self):
        # autocommit mode; writers open BEGIN IMMEDIATE themselves so concurrent writers queue instead of failing
        con = sqlite3.connect(self.db_path, timeout=self.timeout_s, isolation_level=None)
        con.row_factory = sqlite3.Row
        try:
            yield con
        finally:
            con.close()

    @staticmethod
    @contextmanager
    def _transaction(con):
        """One writer at a time. Commits when the block ends, rolls back when it raises."""
        con.execute("BEGIN IMMEDIATE")
        try:
            yield
        except BaseException:
            con.execute("ROLLBACK")
            raise
        con.execute("COMMIT")

    def init(self):
        with self._connection() as con:
            for statement in SCHEMA:
                con.execute(statement)

    # ------------------------------------------------------------ helpers
    @staticmethod
    def _list_rev(con) -> int:
        return con.execute(f"SELECT value FROM {TABLE_META} WHERE key = '{META_LIST_REV}'").fetchone()[0]

    @classmethod
    def _bump(cls, con) -> int:
        con.execute(f"UPDATE {TABLE_META} SET value = value + 1 WHERE key = '{META_LIST_REV}'")
        return cls._list_rev(con)

    @staticmethod
    def _one(con, area_id: str) -> Optional[dict]:
        r = con.execute(f"SELECT * FROM {TABLE_AREAS} WHERE id = ?", (area_id,)).fetchone()
        return dict(r) if r else None

    @staticmethod
    def _check_rev(con, area_id: str, rev: int):
        r = con.execute(f"SELECT rev FROM {TABLE_AREAS} WHERE id = ?", (area_id,)).fetchone()
        if not r:
            raise rules.not_found()
        if r["rev"] != rev:
            raise rules.stale()

    # ------------------------------------------------------------ reading
    def list(self, if_rev: Optional[int] = None):
        """(list_rev, rows ordered by name), or (list_rev, None) while list_rev equals if_rev."""
        with self._connection() as con:
            rev = self._list_rev(con)
            if if_rev is not None and if_rev == rev:
                return rev, None
            return rev, [dict(r) for r in con.execute(f"SELECT * FROM {TABLE_AREAS} ORDER BY name_key")]

    def get(self, area_id: str) -> dict:
        with self._connection() as con:
            row = self._one(con, area_id)
            if not row:
                raise rules.not_found()
            return row

    # ------------------------------------------------------------ writing
    def create(self, row: dict) -> dict:
        """Inserts a row (every column but rev). Raises rules.name_taken() when name_key exists."""
        columns = [c for c in COLUMNS if c != "rev"]
        with self._connection() as con:
            with self._transaction(con):
                try:
                    con.execute(
                        f"INSERT INTO {TABLE_AREAS} ({', '.join(columns)}, rev)"
                        f" VALUES ({', '.join('?' * len(columns))}, {FIRST_REV})",
                        tuple(row[c] for c in columns))
                except sqlite3.IntegrityError:
                    raise rules.name_taken() from None
                self._bump(con)
            return self._one(con, row["id"])

    def rename(self, area_id: str, rev: int, name: str, name_key: str, updated_at: str) -> dict:
        with self._connection() as con:
            with self._transaction(con):
                self._check_rev(con, area_id, rev)
                try:
                    con.execute(f"UPDATE {TABLE_AREAS} SET name = ?, name_key = ?, updated_at = ?, rev = rev + 1 WHERE id = ?",
                                (name, name_key, updated_at, area_id))
                except sqlite3.IntegrityError:
                    raise rules.name_taken() from None
                self._bump(con)
            return self._one(con, area_id)

    def delete(self, area_id: str, rev: int) -> int:
        """Returns the new list_rev."""
        with self._connection() as con:
            with self._transaction(con):
                self._check_rev(con, area_id, rev)
                con.execute(f"DELETE FROM {TABLE_AREAS} WHERE id = ?", (area_id,))
                return self._bump(con)
