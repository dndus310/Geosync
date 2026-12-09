"""
Checks E-1..E-4 of the area editor spec against a real server process (uvicorn on a free port, temporary DB).

  python test_area_server.py [--python <python with fastapi+uvicorn>]

E-1 list / create / rename / delete answer the documented status codes
E-2 20 concurrent creates with the same name (case and spaces differ): exactly one 201, the rest 409 name_taken
E-3 PATCH / DELETE with an old rev: 409 stale
E-4 GET /areas?if_rev=<current>: 304 with an empty body
Exit code 0 when every check passes. Prints one JSON object with the results.
"""

import argparse
import json
import os
import socket
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent


def free_port() -> int:
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


class Client:
    def __init__(self, base: str):
        self.base = base

    def call(self, method: str, path: str, body=None):
        data = json.dumps(body).encode() if body is not None else None
        req = urllib.request.Request(self.base + path, data=data, method=method,
                                     headers={"Content-Type": "application/json"} if data else {})
        try:
            with urllib.request.urlopen(req, timeout=15) as r:
                raw = r.read()
                return r.status, (json.loads(raw) if raw else None), raw
        except urllib.error.HTTPError as e:
            raw = e.read()
            try:
                return e.code, (json.loads(raw) if raw else None), raw
            except ValueError:
                return e.code, None, raw


def area(name, lat=37.5665, lon=126.978):
    return {"name": name, "author": "test", "center_lat": lat, "center_lon": lon,
            "mgrs": "52S CG 23786 59036",
            "bounds": {"south": lat - 0.05, "west": lon - 0.05, "north": lat + 0.05, "east": lon + 0.05}}


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--python", default=sys.executable)
    args = ap.parse_args()

    results, ok = {}, True

    def check(key, cond, detail):
        nonlocal ok
        results[key] = {"pass": bool(cond), "detail": detail}
        ok = ok and bool(cond)

    tmp = tempfile.mkdtemp(prefix="areasrv-")
    port = free_port()
    env = dict(os.environ, AREA_SERVER_DB=os.path.join(tmp, "areas.db"))
    server = subprocess.Popen([args.python, "-m", "uvicorn", "main:app", "--host", "127.0.0.1", "--port", str(port),
                               "--log-level", "warning"], cwd=HERE, env=env)
    c = Client(f"http://127.0.0.1:{port}")
    try:
        for _ in range(100):
            try:
                if c.call("GET", "/health")[0] == 200:
                    break
            except OSError:
                pass
            time.sleep(0.1)

        # E-1
        s0, b0, _ = c.call("GET", "/areas")
        s1, a, _ = c.call("POST", "/areas", area("테스트"))
        s2, _, _ = c.call("GET", f"/areas/{a['id']}")
        s3, a2, _ = c.call("PATCH", f"/areas/{a['id']}", {"name": "테스트 2", "rev": a["rev"]})
        s4, b4, _ = c.call("GET", "/areas")
        s5, _, _ = c.call("POST", "/areas", area(""))
        s6, _, _ = c.call("POST", "/areas", dict(area("밖"), center_lat=10.0))
        s7, _, _ = c.call("POST", "/areas", dict(area("엠"), mgrs="not mgrs"))
        s8, _, _ = c.call("DELETE", f"/areas/{a['id']}?rev={a2['rev']}")
        s9, _, _ = c.call("GET", f"/areas/{a['id']}")
        s10, b10, _ = c.call("GET", "/areas")
        codes = [s0, s1, s2, s3, s4, s5, s6, s7, s8, s9, s10]
        check("E-1", codes == [200, 201, 200, 200, 200, 422, 422, 422, 200, 404, 200]
              and b4["items"][0]["name"] == "테스트 2" and a2["rev"] == 2 and b10["items"] == []
              and b10["list_rev"] == 3, {"codes": codes, "list_rev_end": b10["list_rev"]})

        # E-2
        names = ["동시 이름" if i % 3 == 0 else (" 동시 이름 " if i % 3 == 1 else "동시 이름")
                 for i in range(20)] + ["Same", "SAME", "same "]
        statuses = [None] * len(names)

        def worker(i):
            statuses[i] = c.call("POST", "/areas", area(names[i]))[:2]

        threads = [threading.Thread(target=worker, args=(i,)) for i in range(len(names))]
        for t in threads:
            t.start()
        for t in threads:
            t.join()
        ko = [s for s, _ in statuses[:20]]
        en = [s for s, _ in statuses[20:]]
        taken = all(b["detail"]["code"] == "name_taken" for s, b in statuses if s == 409)
        check("E-2", ko.count(201) == 1 and ko.count(409) == 19 and en.count(201) == 1 and en.count(409) == 2
              and taken, {"korean": {"201": ko.count(201), "409": ko.count(409)},
                          "latin_case": {"201": en.count(201), "409": en.count(409)}})

        # E-3
        _, x, _ = c.call("POST", "/areas", area("덮어쓰기"))
        c.call("PATCH", f"/areas/{x['id']}", {"name": "덮어쓰기 A", "rev": x["rev"]})
        sp, bp, _ = c.call("PATCH", f"/areas/{x['id']}", {"name": "덮어쓰기 B", "rev": x["rev"]})
        sd, bd, _ = c.call("DELETE", f"/areas/{x['id']}?rev={x['rev']}")
        sn, bn, _ = c.call("PATCH", f"/areas/{x['id']}", {"name": "동시 이름", "rev": 2})
        check("E-3", sp == 409 and bp["detail"]["code"] == "stale" and sd == 409 and bd["detail"]["code"] == "stale"
              and sn == 409 and bn["detail"]["code"] == "name_taken",
              {"patch_old_rev": sp, "delete_old_rev": sd, "rename_to_taken": sn})

        # E-4
        _, cur, _ = c.call("GET", "/areas")
        s304, _, raw304 = c.call("GET", f"/areas?if_rev={cur['list_rev']}")
        sold, bold, _ = c.call("GET", f"/areas?if_rev={cur['list_rev'] - 1}")
        check("E-4", s304 == 304 and raw304 == b"" and sold == 200 and bold["list_rev"] == cur["list_rev"],
              {"same_rev": s304, "body_bytes": len(raw304), "older_rev": sold})
    finally:
        server.terminate()
        server.wait(10)

    print(json.dumps({"pass": ok, "checks": results}, ensure_ascii=False, indent=1))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
