#include "GeoLobbyGameState.h"

#include "Net/UnrealNetwork.h"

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
