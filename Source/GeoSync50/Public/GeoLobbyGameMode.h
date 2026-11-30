#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GeoLobbyGameMode.generated.h"

/**
 * Lobby: up to MaxPlayers (GameSession, 50 in DefaultGame.ini) wait here. When PlayersToStart are
 * connected and all ready, or the timeout passes, or someone forces a start, everyone seamless-travels
 * to the world map together.
 */
UCLASS()
class GEOSYNC50_API AGeoLobbyGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AGeoLobbyGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void BeginPlay() override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;

	/** Starts the travel now, whatever the counts (server only). */
	void ForceStart(const FString& Reason);

	int32 GetPlayersToStart() const { return PlayersToStart; }

private:
	void CheckStart();
	void StartTravel(const FString& Reason);

	int32 PlayersToStart = 50;
	float LobbyTimeoutSeconds = 0.f;
	double FirstLoginTime = -1.0;
	bool bTravelStarted = false;
	FTimerHandle CheckTimer;
};
