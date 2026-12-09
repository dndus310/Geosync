#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "GeoLobbyGameState.generated.h"

/**
 * Lobby facts every client needs for the lobby screen: the session limit, the automatic start rule,
 * and whether the travel to the field has begun. Players (with host and ready flags) are in PlayerArray.
 */
UCLASS()
class GEOSYNC50_API AGeoLobbyGameState : public AGameStateBase
{
	GENERATED_BODY()

public:
	AGeoLobbyGameState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	int32 GetMaxPlayers() const { return MaxPlayers; }
	int32 GetPlayersToStart() const { return PlayersToStart; }
	bool IsStarting() const { return bStarting; }

	/** Server only. */
	void SetRules(int32 InMaxPlayers, int32 InPlayersToStart);
	/** Server only. */
	void SetStarting();

protected:
	// Until the server's rules arrive: the configured limits (set in the constructor).
	UPROPERTY(Replicated)
	int32 MaxPlayers = 0;

	UPROPERTY(Replicated)
	int32 PlayersToStart = 0;

	UPROPERTY(Replicated)
	bool bStarting = false;
};
