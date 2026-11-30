#include "GeoLobbyGameMode.h"

#include "Engine/World.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/GameStateBase.h"
#include "GeoPlayerController.h"
#include "GeoPlayerState.h"
#include "GeoSyncLog.h"
#include "GeoSyncSettings.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

AGeoLobbyGameMode::AGeoLobbyGameMode()
{
	PlayerStateClass = AGeoPlayerState::StaticClass();
	PlayerControllerClass = AGeoPlayerController::StaticClass();
	DefaultPawnClass = nullptr;
	bStartPlayersAsSpectators = true;
	bUseSeamlessTravel = true;
}

void AGeoLobbyGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	const UGeoSyncSettings& Settings = UGeoSyncSettings::Get();
	// Never start an empty match: at least one player, at most the session limit.
	PlayersToStart = FMath::Clamp(UGameplayStatics::GetIntOption(Options, TEXT("StartPlayers"), Settings.PlayersToStart),
		1, GameSession ? GameSession->MaxPlayers : 50);
	LobbyTimeoutSeconds = static_cast<float>(UGameplayStatics::GetIntOption(Options, TEXT("LobbyTimeout"), FMath::RoundToInt(Settings.LobbyTimeoutSeconds)));
	UE_LOG(LogGeoSync, Log, TEXT("Lobby: MaxPlayers=%d StartPlayers=%d Timeout=%.0fs WorldMap=%s"),
		GameSession ? GameSession->MaxPlayers : -1, PlayersToStart, LobbyTimeoutSeconds, *Settings.WorldMap);
}

void AGeoLobbyGameMode::BeginPlay()
{
	Super::BeginPlay();
	GetWorldTimerManager().SetTimer(CheckTimer, this, &AGeoLobbyGameMode::CheckStart, 1.f, true);
}

void AGeoLobbyGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	if (FirstLoginTime < 0.0)
	{
		FirstLoginTime = GetWorld()->GetTimeSeconds();
	}
	UE_LOG(LogGeoSync, Log, TEXT("Lobby: join %s (%d/%d)"),
		NewPlayer && NewPlayer->PlayerState ? *NewPlayer->PlayerState->GetPlayerName() : TEXT("?"),
		GetNumPlayers(), GameSession ? GameSession->MaxPlayers : -1);
}

void AGeoLobbyGameMode::Logout(AController* Exiting)
{
	Super::Logout(Exiting);
	UE_LOG(LogGeoSync, Log, TEXT("Lobby: leave (%d left)"), GetNumPlayers());
}

void AGeoLobbyGameMode::ForceStart(const FString& Reason)
{
	StartTravel(Reason);
}

void AGeoLobbyGameMode::CheckStart()
{
	if (bTravelStarted || !GameState)
	{
		return;
	}
	int32 Num = 0;
	int32 Ready = 0;
	for (APlayerState* PS : GameState->PlayerArray)
	{
		if (const AGeoPlayerState* GPS = Cast<AGeoPlayerState>(PS))
		{
			++Num;
			Ready += GPS->IsReady() ? 1 : 0;
		}
	}
	if (Num > 0 && Num >= PlayersToStart && Ready == Num)
	{
		StartTravel(FString::Printf(TEXT("all %d ready"), Num));
		return;
	}
	if (LobbyTimeoutSeconds > 0.f && FirstLoginTime >= 0.0 && Num > 0
		&& GetWorld()->GetTimeSeconds() - FirstLoginTime >= LobbyTimeoutSeconds)
	{
		StartTravel(FString::Printf(TEXT("timeout with %d players"), Num));
	}
}

void AGeoLobbyGameMode::StartTravel(const FString& Reason)
{
	if (bTravelStarted)
	{
		return;
	}
	bTravelStarted = true;
	GetWorldTimerManager().ClearTimer(CheckTimer);
	// Carry the session limit along, so a test run with ?MaxPlayers=N keeps it on the world map.
	const FString Url = FString::Printf(TEXT("%s?MaxPlayers=%d"), *UGeoSyncSettings::Get().WorldMap, GameSession ? GameSession->MaxPlayers : 50);
	UE_LOG(LogGeoSync, Log, TEXT("Lobby: travel to %s (%s, %d players)"), *Url, *Reason, GetNumPlayers());
	GetWorld()->ServerTravel(Url);
}
