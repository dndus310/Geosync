#include "GeoLobbyRules.h"

#include "GameFramework/GameStateBase.h"
#include "GeoPlayerState.h"
#include "GeoSyncLog.h"

// ---------------------------------------------------------------- host

void FGeoLobbyHostRegistry::OnJoined(AGeoPlayerState& Player, const AGameStateBase* GameState)
{
	Player.SetJoinOrder(++JoinCounter);
	if (!FindHost(GameState))
	{
		MakeHost(Player);
	}
}

void FGeoLobbyHostRegistry::OnLeaving(AGeoPlayerState& Leaving, const AGameStateBase* GameState)
{
	if (!Leaving.IsHost() || !GameState)
	{
		return;
	}
	Leaving.SetHost(false);
	AGeoPlayerState* Next = nullptr;
	for (APlayerState* PS : GameState->PlayerArray)
	{
		AGeoPlayerState* GPS = Cast<AGeoPlayerState>(PS);
		if (GPS && GPS != &Leaving && GPS->GetJoinOrder() > 0 && (!Next || GPS->GetJoinOrder() < Next->GetJoinOrder()))
		{
			Next = GPS;
		}
	}
	if (Next)
	{
		MakeHost(*Next);
	}
}

AGeoPlayerState* FGeoLobbyHostRegistry::FindHost(const AGameStateBase* GameState)
{
	if (GameState)
	{
		for (APlayerState* PS : GameState->PlayerArray)
		{
			AGeoPlayerState* GPS = Cast<AGeoPlayerState>(PS);
			if (GPS && GPS->IsHost())
			{
				return GPS;
			}
		}
	}
	return nullptr;
}

void FGeoLobbyHostRegistry::MakeHost(AGeoPlayerState& NewHost)
{
	NewHost.SetHost(true);
	UE_LOG(LogGeoSync, Log, TEXT("Lobby: host %s (join order %d)"), *NewHost.GetPlayerName(), NewHost.GetJoinOrder());
}

// ---------------------------------------------------------------- start rules

FGeoLobbyHeadcount FGeoLobbyHeadcount::Count(const AGameStateBase* GameState, double SecondsSinceFirstLogin)
{
	FGeoLobbyHeadcount Out;
	Out.SecondsSinceFirstLogin = SecondsSinceFirstLogin;
	if (GameState)
	{
		for (APlayerState* PS : GameState->PlayerArray)
		{
			if (const AGeoPlayerState* GPS = Cast<AGeoPlayerState>(PS))
			{
				++Out.Players;
				Out.Ready += GPS->IsReady() ? 1 : 0;
			}
		}
	}
	return Out;
}

bool FGeoAllReadyStartRule::ShouldStart(const FGeoLobbyHeadcount& Now, FString& OutReason) const
{
	if (Now.Players > 0 && Now.Players >= PlayersToStart && Now.Ready == Now.Players)
	{
		OutReason = FString::Printf(TEXT("all %d ready"), Now.Players);
		return true;
	}
	return false;
}

bool FGeoTimeoutStartRule::ShouldStart(const FGeoLobbyHeadcount& Now, FString& OutReason) const
{
	if (TimeoutSeconds > 0.f && Now.SecondsSinceFirstLogin >= 0.0 && Now.Players > 0 && Now.SecondsSinceFirstLogin >= TimeoutSeconds)
	{
		OutReason = FString::Printf(TEXT("timeout with %d players"), Now.Players);
		return true;
	}
	return false;
}
