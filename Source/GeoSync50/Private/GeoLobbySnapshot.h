#pragma once

#include "CoreMinimal.h"

class AGeoLobbyGameState;
class APlayerState;

/** One player as the lobby screen lists it. */
struct FGeoLobbyRow
{
	int32 Order = 0;
	FString Name;
	bool bHost = false;
	bool bReady = false;
	bool bMe = false;
};

/**
 * What the lobby screen shows, read once from the replicated lobby state: the screen draws from this and never
 * walks the game state itself.
 */
struct FGeoLobbySnapshot
{
	/** In join order (the same on every client; PlayerArray order is not); not-yet-numbered players last. */
	TArray<FGeoLobbyRow> Rows;
	FString HostName;
	int32 ReadyCount = 0;
	int32 MaxPlayers = 0;
	int32 PlayersToStart = 0;
	bool bStarting = false;
	/** Whether the local player is in the list yet, and its flags when it is. */
	bool bFoundMe = false;
	bool bMeHost = false;
	bool bMeReady = false;

	static FGeoLobbySnapshot Read(const AGeoLobbyGameState& Lobby, const APlayerState* Me);

	/** Changes exactly when the listed rows change (the screen rebuilds its rows only then). */
	FString RowsSignature() const;
};
