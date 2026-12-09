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

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))  # `python -I` leaves the script's folder off the path
import geosync_paths as gp  # noqa: E402

# What the server writes to server.log: the game's own lines (lobby and world game modes, LogGeoSync) and the
# engine's login and travel messages. These texts are a contract with the C++ log lines: change them together.
LOG_JOIN = r"Lobby: join "
LOG_TRAVEL = r"Lobby: travel to (.+)"
# PreLogin refuses a client when the server is full; two logins in the same frame can both pass it,
# and then Login refuses the second ("Login failed: Server full.").
LOG_REFUSED_FULL = r"PreLogin failure: Server full|Login failed: Server full"
LOG_SEAMLESS_TRAVEL_DONE = r"SeamlessTravel finished in"
LOG_NETWORK_FAILURE = r"NetworkFailure"
LOG_WORLD_ORIGIN = "World: origin"
# Host role: who got it (first login, then whoever is next when the host leaves), refused starts.
LOG_HOST = r"Lobby: host (\S+)"
LOG_START_REFUSED = r"Lobby: start refused for (\S+)"
LOG_ERROR = r"^.*Error:"
LOG_STARTED_BY_HOST = r"Lobby: travel to .+\(started by host (\S+),"

# Fields of a line in mgrs-server-*.jsonl and mgrs-client-*.jsonl (the game's MGRS tracking logs).
FIELD_ID = "id"
FIELD_TIME = "t"
FIELD_MGRS = "mgrs"

SAMPLE_FIXES = 3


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


def lobby_summary(server_log):
    """V-04: what server.log says about the lobby."""
    lobby = {
        "joins": len(re.findall(LOG_JOIN, server_log)),
        "travel": re.findall(LOG_TRAVEL, server_log),
        "refused_full": len(re.findall(LOG_REFUSED_FULL, server_log)),
        "seamless_travel_done": len(re.findall(LOG_SEAMLESS_TRAVEL_DONE, server_log)),
        "network_failures": len(re.findall(LOG_NETWORK_FAILURE, server_log)),
        "world_origin_logged": LOG_WORLD_ORIGIN in server_log,
        "host": re.findall(LOG_HOST, server_log),
        "start_refused": re.findall(LOG_START_REFUSED, server_log),
        "errors": len(re.findall(LOG_ERROR, server_log, re.M)),
    }
    started_by = re.findall(LOG_STARTED_BY_HOST, server_log)
    lobby["started_by_host"] = started_by[0] if started_by else None
    # A host start must come from whoever held the role then, and nobody else's start may have gone through.
    lobby["host_start_ok"] = (started_by[0] == lobby["host"][-1] and started_by[0] not in lobby["start_refused"]) if started_by else None
    return lobby


def read_server_fixes(run):
    """(id, t) -> MGRS text the server logged."""
    fixes = {}
    for path in glob.glob(os.path.join(run, gp.MGRS_SERVER_LOG_GLOB)):
        for r in read_jsonl(path):
            fixes[(r[FIELD_ID], r[FIELD_TIME])] = r[FIELD_MGRS]
    return fixes


def read_client_fixes(run):
    """(client log paths, (id, t) -> {client log name: MGRS text})."""
    clients = sorted(glob.glob(os.path.join(run, gp.MGRS_CLIENT_LOG_GLOB)))
    seen = {}
    for path in clients:
        name = os.path.basename(path)
        for r in read_jsonl(path):
            seen.setdefault((r[FIELD_ID], r[FIELD_TIME]), {})[name] = r[FIELD_MGRS]
    return clients, seen


def read_memory(run):
    mem_path = os.path.join(run, gp.MEMORY_JSON)
    if not os.path.exists(mem_path):
        return {}
    return json.load(open(mem_path, encoding="utf-8-sig"))


def summarize(lobby, server_fixes, clients, seen, memory):
    """V-05 and the summary written as summary.json."""
    mismatched_between_clients = [k for k, v in seen.items() if len(set(v.values())) > 1]
    checked_vs_server = [k for k in seen if k in server_fixes]
    mismatched_vs_server = [k for k in checked_vs_server if set(seen[k].values()) != {server_fixes[k]}]
    received_by_all = [k for k, v in seen.items() if len(v) == len(clients)]
    summary = {
        "lobby": lobby,
        "clients_with_mgrs_log": len(clients),
        "players_seen": len({k[0] for k in seen}),
        "fixes_seen": len(seen),
        "fixes_received_by_every_client": len(received_by_all),
        "fixes_mismatched_between_clients": len(mismatched_between_clients),
        "fixes_checked_against_server_log": len(checked_vs_server),
        "fixes_mismatched_against_server_log": len(mismatched_vs_server),
        "sample": [{"id": k[0], "t": k[1], "mgrs": next(iter(seen[k].values()))} for k in sorted(seen)[:SAMPLE_FIXES]],
        "memory": memory,
    }
    summary["v05_pass"] = bool(seen) and not mismatched_between_clients and not mismatched_vs_server and bool(checked_vs_server)
    return summary


def main(run):
    server_log = open(os.path.join(run, gp.SERVER_LOG), encoding="utf-8", errors="replace").read()
    clients, seen = read_client_fixes(run)
    summary = summarize(lobby_summary(server_log), read_server_fixes(run), clients, seen, read_memory(run))
    with open(os.path.join(run, gp.SUMMARY_JSON), "w", encoding="utf-8") as f:
        json.dump(summary, f, indent=1, ensure_ascii=False)
    print(json.dumps(summary, indent=1, ensure_ascii=False))


if __name__ == "__main__":
    main(sys.argv[1])
