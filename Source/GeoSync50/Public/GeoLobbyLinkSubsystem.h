#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GeoLobbyLinkSubsystem.generated.h"

/**
 * Remembers the lobby server a player left for a local level (the area editor), so that level can send the
 * player back. Lives with the game instance, which survives the level change.
 */
UCLASS()
class GEOSYNC50_API UGeoLobbyLinkSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** Call on the lobby map before leaving: keeps "host:port" of the server World is connected to (none when local). */
	void RememberLobbyOf(const UWorld* World);

	/** "host:port" to travel back to: the command line's -geolobby=host:port, else the remembered lobby; empty when none. */
	FString GetLobbyAddress() const;

	/** Command line: -geolobby=host:port names the lobby for a game started directly in a local level. */
	static const TCHAR* const LobbyOption;

private:
	FString LobbyAddress;
};
