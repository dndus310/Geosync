"""Serves Saved/Terrain/tiles over HTTP for game clients (TerrainTilesetUrl / -geotiles=).

  python Tools/terrain/serve_tiles.py [--port 8080] [--bind 0.0.0.0] [--dir Saved/Terrain/tiles]

Standard library only. For a LAN session, run it next to the dedicated server and point clients at
http://<server-ip>:8080/tileset.json. Keep the tiles on servers in Korea (spec: no overseas upload).
"""

import argparse
import functools
import http.server
import os

PROJECT_DIR = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))


class Handler(http.server.SimpleHTTPRequestHandler):
    extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map,
                      ".glb": "model/gltf-binary", ".json": "application/json"}

    def end_headers(self):
        self.send_header("Access-Control-Allow-Origin", "*")
        # Revalidate every time (a 304 when unchanged): a re-baked terrain must never come from a stale cache.
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()

    def log_message(self, fmt, *args):
        if self.server.verbose:
            super().log_message(fmt, *args)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port", type=int, default=8080)
    ap.add_argument("--bind", default="0.0.0.0")
    ap.add_argument("--dir", default=os.path.join(PROJECT_DIR, "Saved", "Terrain", "tiles"))
    ap.add_argument("--verbose", action="store_true", help="log every request")
    args = ap.parse_args()
    if not os.path.isfile(os.path.join(args.dir, "tileset.json")):
        raise SystemExit("no tileset.json in %s: run make_tiles.py first" % args.dir)
    server = http.server.ThreadingHTTPServer((args.bind, args.port), functools.partial(Handler, directory=args.dir))
    server.verbose = args.verbose
    print("serving %s on http://%s:%d/tileset.json" % (args.dir, args.bind, args.port), flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
