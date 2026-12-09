#include "GeoLobbySnapshot.h"

#include "GeoLobbyGameState.h"
#include "GeoPlayerState.h"

FGeoLobbySnapshot FGeoLobbySnapshot::Read(const AGeoLobbyGameState& Lobby, const APlayerState* Me)
{
	FGeoLobbySnapshot Out;
	Out.MaxPlayers = Lobby.GetMaxPlayers();
	Out.PlayersToStart = Lobby.GetPlayersToStart();
	Out.bStarting = Lobby.IsStarting();
	for (const APlayerState* PS : Lobby.PlayerArray)
	{
		const AGeoPlayerState* GPS = Cast<AGeoPlayerState>(PS);
		if (!GPS)
		{
			continue;
		}
		FGeoLobbyRow& Row = Out.Rows.AddDefaulted_GetRef();
		Row.Order = GPS->GetJoinOrder();
		Row.Name = GPS->GetPlayerName();
		Row.bHost = GPS->IsHost();
		Row.bReady = GPS->IsReady();
		Row.bMe = GPS == Me;
		Out.ReadyCount += Row.bReady ? 1 : 0;
		if (Row.bHost)
		{
			Out.HostName = Row.Name;
		}
		if (Row.bMe)
		{
			Out.bFoundMe = true;
			Out.bMeHost = Row.bHost;
			Out.bMeReady = Row.bReady;
		}
	}
	Out.Rows.Sort([](const FGeoLobbyRow& A, const FGeoLobbyRow& B)
	{
		const int32 OA = A.Order > 0 ? A.Order : MAX_int32;
		const int32 OB = B.Order > 0 ? B.Order : MAX_int32;
		return OA != OB ? OA < OB : A.Name < B.Name;
	});
	return Out;
}

FString FGeoLobbySnapshot::RowsSignature() const
{
	FString Signature;
	for (const FGeoLobbyRow& Row : Rows)
	{
		Signature += FString::Printf(TEXT("%d|%s|%d|%d|%d;"), Row.Order, *Row.Name, Row.bHost, Row.bReady, Row.bMe);
	}
	return Signature;
}
