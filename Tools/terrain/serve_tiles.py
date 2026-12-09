"""Serves Saved/Terrain/tiles over HTTP for game clients (TerrainTilesetUrl / -geotiles=).

  python Tools/terrain/serve_tiles.py [--port 8080] [--bind 0.0.0.0] [--dir Saved/Terrain/tiles]

Standard library only. For a LAN session, run it next to the dedicated server and point clients at
http://<server-ip>:8080/tileset.json. Keep the tiles on servers in Korea (spec: no overseas upload).
"""

import argparse
import functools
import http.server
import os
import sys

# Not terrain_common: that needs numpy, and this script runs with any Python (also under `python -I`).
sys.path.insert(0, os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")))
import geosync_paths as gp  # noqa: E402

DEFAULT_PORT = gp.TILE_SERVER_PORT
DEFAULT_BIND = "0.0.0.0"   # every interface: LAN clients fetch the tiles from here
DEFAULT_DIR = gp.project_path(*gp.TERRAIN_PARTS, "tiles")
TILESET_JSON = "tileset.json"
CONTENT_TYPES = {".glb": "model/gltf-binary", ".json": "application/json"}
# Revalidate every time (a 304 when unchanged): a re-baked terrain must never come from a stale cache.
RESPONSE_HEADERS = (("Access-Control-Allow-Origin", "*"), ("Cache-Control", "no-cache"))


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, **CONTENT_TYPES}

    def end_headers(self):
        for name, value in RESPONSE_HEADERS:
            self.send_header(name, value)
        super().end_headers()

    def log_message(self, fmt, *args):
        if self.server.verbose:
            super().log_message(fmt, *args)


def parse_args(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", type=int, default=DEFAULT_PORT)
    ap.add_argument("--bind", default=DEFAULT_BIND)
    ap.add_argument("--dir", default=DEFAULT_DIR)
    ap.add_argument("--verbose", action="store_true", help="log every request")
    return ap.parse_args(argv)


def make_server(directory, bind, port, verbose):
    if not os.path.isfile(os.path.join(directory, TILESET_JSON)):
        raise SystemExit("no %s in %s: run make_tiles.py first" % (TILESET_JSON, directory))
    server = http.server.ThreadingHTTPServer((bind, port), functools.partial(Handler, directory=directory))
    server.verbose = verbose
    return server


def main(argv=None):
    args = parse_args(argv)
    server = make_server(args.dir, args.bind, args.port, args.verbose)
    print("serving %s on http://%s:%d/%s" % (args.dir, args.bind, args.port, TILESET_JSON), flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
