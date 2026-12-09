#pragma once

#include "CoreMinimal.h"

/**
 * Command-line options of the session code (lobby, field, test bot), read with FGeoCommandLine.
 * "-name" is a switch, "-name=value" carries a value; Tools/run_session.ps1 passes them to the bots.
 */
namespace GeoPlayOptions
{
	/** -geobot: the client readies itself in the lobby and wanders on the world map. */
	inline const TCHAR* const Bot = TEXT("geobot");
	/** -geogo=<MGRS>: GeoGo once, a few seconds after the bot has a character. */
	inline const TCHAR* const Go = TEXT("geogo");
	/** -geoshot=<seconds>: no wandering; screenshots (N, E, S, W) that long after the bot has a character. */
	inline const TCHAR* const Shot = TEXT("geoshot");
	/** -geohoststart=<N>: if this bot is the host, press Start once N players are in the lobby. */
	inline const TCHAR* const HostStart = TEXT("geohoststart");
	/** -geostarttry: if this bot is not the host, press Start once (the server must refuse). */
	inline const TCHAR* const StartTry = TEXT("geostarttry");
	/** -geolobbyshot=<N>: screenshot of the lobby screen once N players are listed. */
	inline const TCHAR* const LobbyShot = TEXT("geolobbyshot");
	/** -geohostleave=<N>: if this bot is the host, quit the game once N players are in the lobby. */
	inline const TCHAR* const HostLeave = TEXT("geohostleave");
	/** -geohostshot: screenshot of the lobby screen after this player becomes host by handover. */
	inline const TCHAR* const HostShot = TEXT("geohostshot");
	/** -geoopenareaeditor[=<s>]: press "훈련지역 편집" after the lobby screen is up (no -geobot needed). */
	inline const TCHAR* const OpenAreaEditor = TEXT("geoopenareaeditor");
	/** -geomgrslog: the client appends every MGRS fix it receives to Saved/Logs/mgrs-client-<pid>.jsonl. */
	inline const TCHAR* const MgrsLog = TEXT("geomgrslog");
	/** -geotiles=<url>: terrain tileset instead of UGeoSyncSettings::TerrainTilesetUrl. */
	inline const TCHAR* const Tiles = TEXT("geotiles");
	/** -geotileslog: Cesium's tile selection statistics in the log. */
	inline const TCHAR* const TilesLog = TEXT("geotileslog");
}

/** Options in the map URL of the server ("L_Lobby?StartPlayers=8?MaxPlayers=8?LobbyTimeout=0"). */
namespace GeoUrlOptions
{
	inline const TCHAR* const StartPlayers = TEXT("StartPlayers");
	inline const TCHAR* const LobbyTimeout = TEXT("LobbyTimeout");
	/** The engine's own session limit option (AGameSession). */
	inline const TCHAR* const MaxPlayers = TEXT("MaxPlayers");
}

/** Axis and action names of Config/DefaultInput.ini. */
namespace GeoInputNames
{
	inline const FName MoveForward(TEXT("MoveForward"));
	inline const FName MoveRight(TEXT("MoveRight"));
	inline const FName Turn(TEXT("Turn"));
	inline const FName LookUp(TEXT("LookUp"));
	inline const FName Jump(TEXT("Jump"));
}
