#pragma once

#include "CoreMinimal.h"

class AGameStateBase;
class AGeoPlayerState;

/**
 * Who the lobby host is: the earliest player still connected. Numbers players as they join, names the first one
 * host, and hands the role to the next in join order when the host leaves. Server only.
 */
class GEOSYNC50_API FGeoLobbyHostRegistry
{
public:
	/** A player logged in: gets the next join order, and the host role when there is no host. */
	void OnJoined(AGeoPlayerState& Player, const AGameStateBase* GameState);

	/** A player is logging out (still in PlayerArray): a leaving host hands the role to the next in join order. */
	void OnLeaving(AGeoPlayerState& Leaving, const AGameStateBase* GameState);

	static AGeoPlayerState* FindHost(const AGameStateBase* GameState);

private:
	static void MakeHost(AGeoPlayerState& NewHost);

	int32 JoinCounter = 0;
};

/** What the automatic start rules look at. */
struct FGeoLobbyHeadcount
{
	int32 Players = 0;
	int32 Ready = 0;
	/** Seconds since the first login; negative before anyone logged in. */
	double SecondsSinceFirstLogin = -1.0;

	static FGeoLobbyHeadcount Count(const AGameStateBase* GameState, double SecondsSinceFirstLogin);
};

/** One reason the lobby starts by itself. A new rule is a new class added to the game mode's list. */
class GEOSYNC50_API IGeoLobbyStartRule
{
public:
	virtual ~IGeoLobbyStartRule() = default;

	/** True when the lobby should travel now; OutReason goes to the server log. */
	virtual bool ShouldStart(const FGeoLobbyHeadcount& Now, FString& OutReason) const = 0;
};

/** Enough players are connected and every one of them is ready. */
class GEOSYNC50_API FGeoAllReadyStartRule : public IGeoLobbyStartRule
{
public:
	explicit FGeoAllReadyStartRule(int32 InPlayersToStart) : PlayersToStart(InPlayersToStart) {}
	virtual bool ShouldStart(const FGeoLobbyHeadcount& Now, FString& OutReason) const override;

private:
	int32 PlayersToStart;
};

/** A fixed time after the first login, with whoever joined (0 = never). */
class GEOSYNC50_API FGeoTimeoutStartRule : public IGeoLobbyStartRule
{
public:
	explicit FGeoTimeoutStartRule(float InTimeoutSeconds) : TimeoutSeconds(InTimeoutSeconds) {}
	virtual bool ShouldStart(const FGeoLobbyHeadcount& Now, FString& OutReason) const override;

private:
	float TimeoutSeconds;
};
