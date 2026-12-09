#include "GeoLobbyGameState.h"

#include "GeoPlaySettings.h"
#include "GeoSyncSettings.h"
#include "Net/UnrealNetwork.h"

AGeoLobbyGameState::AGeoLobbyGameState()
{
	MaxPlayers = UGeoPlaySettings::Get().Lobby.FallbackMaxPlayers;
	PlayersToStart = UGeoSyncSettings::Get().PlayersToStart;
}

void AGeoLobbyGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGeoLobbyGameState, MaxPlayers);
	DOREPLIFETIME(AGeoLobbyGameState, PlayersToStart);
	DOREPLIFETIME(AGeoLobbyGameState, bStarting);
}

void AGeoLobbyGameState::SetRules(int32 InMaxPlayers, int32 InPlayersToStart)
{
	if (HasAuthority())
	{
		MaxPlayers = InMaxPlayers;
		PlayersToStart = InPlayersToStart;
	}
}

void AGeoLobbyGameState::SetStarting()
{
	if (HasAuthority())
	{
		bStarting = true;
		ForceNetUpdate();
	}
}
