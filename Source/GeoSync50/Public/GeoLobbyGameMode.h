#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GeoLobbyGameMode.generated.h"

class AGeoPlayerState;

/**
 * Lobby: up to MaxPlayers (GameSession, 50 in DefaultGame.ini) wait here, listed on every client's lobby screen.
 * The first player to log in is the host (if the host leaves, the next in join order takes over). Everyone
 * seamless-travels to the world map together when:
 *   - the host presses Start (any number of players), or
 *   - PlayersToStart are connected and all ready, or
 *   - LobbyTimeout seconds pass after the first login (0 = never).
 * A start request from anyone but the host is refused and logged.
 */
UCLASS()
class GEOSYNC50_API AGeoLobbyGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AGeoLobbyGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void InitGameState() override;
	virtual void BeginPlay() override;
	virtual void PostLogin(APlayerController* NewPlayer) override;
	virtual void Logout(AController* Exiting) override;

	/** A player asks to start now. Only the host may; otherwise returns false with the reason for the player. */
	bool RequestStart(APlayerController* Requester, FString& OutRefusal);

	int32 GetPlayersToStart() const { return PlayersToStart; }

private:
	void CheckStart();
	void StartTravel(const FString& Reason);
	AGeoPlayerState* FindHost() const;
	void MakeHost(AGeoPlayerState* NewHost);

	int32 PlayersToStart = 50;
	float LobbyTimeoutSeconds = 0.f;
	double FirstLoginTime = -1.0;
	int32 JoinCounter = 0;
	bool bTravelStarted = false;
	FTimerHandle CheckTimer;
};
