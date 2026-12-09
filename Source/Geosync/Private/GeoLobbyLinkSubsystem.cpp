#include "GeoLobbyLinkSubsystem.h"

#include "Engine/World.h"
#include "GeoCommandLine.h"

const TCHAR* const UGeoLobbyLinkSubsystem::LobbyOption = TEXT("geolobby");

void UGeoLobbyLinkSubsystem::RememberLobbyOf(const UWorld* World)
{
	LobbyAddress.Reset();
	if (World && !World->URL.Host.IsEmpty())
	{
		LobbyAddress = FString::Printf(TEXT("%s:%d"), *World->URL.Host, World->URL.Port);
	}
}

FString UGeoLobbyLinkSubsystem::GetLobbyAddress() const
{
	return FGeoCommandLine::Get(LobbyOption, LobbyAddress);
}
