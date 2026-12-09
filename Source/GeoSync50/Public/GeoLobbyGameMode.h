#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GeoLobbyRules.h"
#include "GeoLobbyTypes.h"
#include "GeoLobbyGameMode.generated.h"

/**
 * Lobby: up to MaxPlayers (GameSession, 50 in DefaultGame.ini) wait here, listed on every client's lobby screen.
 * The first player to log in is the host (if the host leaves, the next in join order takes over:
 * FGeoLobbyHostRegistry). Everyone seamless-travels to the world map together when:
 *   - the host presses Start (any number of players), or
 *   - one of the automatic rules says so (IGeoLobbyStartRule): PlayersToStart connected and all ready, or
 *     LobbyTimeout seconds after the first login (0 = never).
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

	/** A player asks to start now. Only the host may; otherwise returns why not (None = the travel started). */
	EGeoLobbyRefusal RequestStart(APlayerController* Requester);

	int32 GetPlayersToStart() const { return PlayersToStart; }

private:
	void CheckStart();
	void StartTravel(const FString& Reason);
	/** The session's player limit (the GameSession's, or the configured fallback before there is one). */
	int32 GetSessionLimit() const;
	double SecondsSinceFirstLogin() const;

	FGeoLobbyHostRegistry Hosts;
	TArray<TSharedRef<IGeoLobbyStartRule>> StartRules;
	int32 PlayersToStart = 0;
	float LobbyTimeoutSeconds = 0.f;
	double FirstLoginTime = -1.0;
	bool bTravelStarted = false;
	FTimerHandle CheckTimer;
};
