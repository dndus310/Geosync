"""Checks one session folder from run_session.ps1.

* V-04 lobby: joins, refusals, travel, disconnects (from server.log).
* V-05 MGRS consistency: for every (player id, server time) fix, every client that received it shows
  the same MGRS text, and it equals the server's own log line for that fix.

Writes summary.json into the folder and prints it.
"""

import glob
import json
import os
import re
import sys


def read_jsonl(path):
    rows = []
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if line:
                try:
                    rows.append(json.loads(line))
                except json.JSONDecodeError:
                    pass
    return rows


def main(run):
    server_log = open(os.path.join(run, "server.log"), encoding="utf-8", errors="replace").read()
    lobby = {
        "joins": len(re.findall(r"Lobby: join ", server_log)),
        "travel": re.findall(r"Lobby: travel to (.+)", server_log),
        # PreLogin refuses a client when the server is full; two logins in the same frame can both pass it,
        # and then Login refuses the second ("Login failed: Server full.").
        "refused_full": len(re.findall(r"PreLogin failure: Server full|Login failed: Server full", server_log)),
        "seamless_travel_done": len(re.findall(r"SeamlessTravel finished in", server_log)),
        "network_failures": len(re.findall(r"NetworkFailure", server_log)),
        "world_origin_logged": "World: origin" in server_log,
        # Host role: who got it (first login, then whoever is next when the host leaves), refused starts.
        "host": re.findall(r"Lobby: host (\S+)", server_log),
        "start_refused": re.findall(r"Lobby: start refused for (\S+)", server_log),
        "errors": len(re.findall(r"^.*Error:", server_log, re.M)),
    }
    started_by = re.findall(r"Lobby: travel to .+\(started by host (\S+),", server_log)
    lobby["started_by_host"] = started_by[0] if started_by else None
    # A host start must come from whoever held the role then, and nobody else's start may have gone through.
    lobby["host_start_ok"] = (started_by[0] == lobby["host"][-1] and started_by[0] not in lobby["start_refused"]) if started_by else None

    server_fixes = {}
    for path in glob.glob(os.path.join(run, "mgrs-server-*.jsonl")):
        for r in read_jsonl(path):
            server_fixes[(r["id"], r["t"])] = r["mgrs"]

    clients = sorted(glob.glob(os.path.join(run, "mgrs-client-*.jsonl")))
    seen = {}  # (id, t) -> {client: mgrs}
    for path in clients:
        name = os.path.basename(path)
        for r in read_jsonl(path):
            seen.setdefault((r["id"], r["t"]), {})[name] = r["mgrs"]

    mismatched_between_clients = [k for k, v in seen.items() if len(set(v.values())) > 1]
    checked_vs_server = [k for k in seen if k in server_fixes]
    mismatched_vs_server = [k for k in checked_vs_server if set(seen[k].values()) != {server_fixes[k]}]
    received_by_all = [k for k, v in seen.items() if len(v) == len(clients)]

    memory = {}
    mem_path = os.path.join(run, "memory.json")
    if os.path.exists(mem_path):
        memory = json.load(open(mem_path, encoding="utf-8-sig"))

    summary = {
        "lobby": lobby,
        "clients_with_mgrs_log": len(clients),
        "players_seen": len({k[0] for k in seen}),
        "fixes_seen": len(seen),
        "fixes_received_by_every_client": len(received_by_all),
        "fixes_mismatched_between_clients": len(mismatched_between_clients),
        "fixes_checked_against_server_log": len(checked_vs_server),
        "fixes_mismatched_against_server_log": len(mismatched_vs_server),
        "sample": [{"id": k[0], "t": k[1], "mgrs": next(iter(seen[k].values()))} for k in sorted(seen)[:3]],
        "memory": memory,
    }
    summary["v05_pass"] = bool(seen) and not mismatched_between_clients and not mismatched_vs_server and bool(checked_vs_server)
    with open(os.path.join(run, "summary.json"), "w", encoding="utf-8") as f:
        json.dump(summary, f, indent=1, ensure_ascii=False)
    print(json.dumps(summary, indent=1, ensure_ascii=False))


if __name__ == "__main__":
    main(sys.argv[1])
