#include "GeoLobbyGameMode.h"

#include "Engine/World.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/GameStateBase.h"
#include "GeoLobbyGameState.h"
#include "GeoPlayOptions.h"
#include "GeoPlaySettings.h"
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
	GameStateClass = AGeoLobbyGameState::StaticClass();
	DefaultPawnClass = nullptr;
	bStartPlayersAsSpectators = true;
	bUseSeamlessTravel = true;
}

int32 AGeoLobbyGameMode::GetSessionLimit() const
{
	return GameSession ? GameSession->MaxPlayers : UGeoPlaySettings::Get().Lobby.FallbackMaxPlayers;
}

double AGeoLobbyGameMode::SecondsSinceFirstLogin() const
{
	return FirstLoginTime < 0.0 ? -1.0 : GetWorld()->GetTimeSeconds() - FirstLoginTime;
}

void AGeoLobbyGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	const UGeoSyncSettings& Settings = UGeoSyncSettings::Get();
	// Never start an empty match: at least one player, at most the session limit.
	PlayersToStart = FMath::Clamp(UGameplayStatics::GetIntOption(Options, GeoUrlOptions::StartPlayers, Settings.PlayersToStart), 1, GetSessionLimit());
	LobbyTimeoutSeconds = static_cast<float>(UGameplayStatics::GetIntOption(Options, GeoUrlOptions::LobbyTimeout, FMath::RoundToInt(Settings.LobbyTimeoutSeconds)));
	StartRules.Reset();
	StartRules.Add(MakeShared<FGeoAllReadyStartRule>(PlayersToStart));
	StartRules.Add(MakeShared<FGeoTimeoutStartRule>(LobbyTimeoutSeconds));
	UE_LOG(LogGeoSync, Log, TEXT("Lobby: MaxPlayers=%d StartPlayers=%d Timeout=%.0fs WorldMap=%s"),
		GameSession ? GameSession->MaxPlayers : -1, PlayersToStart, LobbyTimeoutSeconds, *Settings.WorldMap);
}

void AGeoLobbyGameMode::InitGameState()
{
	Super::InitGameState();
	if (AGeoLobbyGameState* Lobby = GetGameState<AGeoLobbyGameState>())
	{
		Lobby->SetRules(GetSessionLimit(), PlayersToStart);
	}
}

void AGeoLobbyGameMode::BeginPlay()
{
	Super::BeginPlay();
	GetWorldTimerManager().SetTimer(CheckTimer, this, &AGeoLobbyGameMode::CheckStart, UGeoPlaySettings::Get().Lobby.StartCheckSeconds, true);
}

void AGeoLobbyGameMode::PostLogin(APlayerController* NewPlayer)
{
	Super::PostLogin(NewPlayer);
	if (FirstLoginTime < 0.0)
	{
		FirstLoginTime = GetWorld()->GetTimeSeconds();
	}
	AGeoPlayerState* GPS = NewPlayer ? NewPlayer->GetPlayerState<AGeoPlayerState>() : nullptr;
	if (GPS)
	{
		Hosts.OnJoined(*GPS, GameState);
	}
	UE_LOG(LogGeoSync, Log, TEXT("Lobby: join %s (%d/%d)"),
		GPS ? *GPS->GetPlayerName() : TEXT("?"), GetNumPlayers(), GameSession ? GameSession->MaxPlayers : -1);
}

void AGeoLobbyGameMode::Logout(AController* Exiting)
{
	// The leaving player's state is still in PlayerArray here: hand the host role on before it goes.
	AGeoPlayerState* Leaving = Exiting ? Exiting->GetPlayerState<AGeoPlayerState>() : nullptr;
	if (Leaving && !bTravelStarted)
	{
		Hosts.OnLeaving(*Leaving, GameState);
	}
	// Count the others: the leaving player's controller and state are still around during Logout.
	int32 Remaining = 0;
	if (GameState)
	{
		for (APlayerState* PS : GameState->PlayerArray)
		{
			Remaining += (PS && (!Exiting || PS != Exiting->PlayerState)) ? 1 : 0;
		}
	}
	Super::Logout(Exiting);
	UE_LOG(LogGeoSync, Log, TEXT("Lobby: leave %s (%d left)"), Leaving ? *Leaving->GetPlayerName() : TEXT("?"), Remaining);
}

EGeoLobbyRefusal AGeoLobbyGameMode::RequestStart(APlayerController* Requester)
{
	const AGeoPlayerState* GPS = Requester ? Requester->GetPlayerState<AGeoPlayerState>() : nullptr;
	const FString Name = GPS ? GPS->GetPlayerName() : FString(TEXT("?"));
	if (bTravelStarted)
	{
		return EGeoLobbyRefusal::AlreadyStarting;
	}
	if (!GPS || !GPS->IsHost())
	{
		const AGeoPlayerState* Host = FGeoLobbyHostRegistry::FindHost(GameState);
		UE_LOG(LogGeoSync, Log, TEXT("Lobby: start refused for %s (not host; host is %s)"), *Name, Host ? *Host->GetPlayerName() : TEXT("none"));
		return EGeoLobbyRefusal::NotHost;
	}
	StartTravel(FString::Printf(TEXT("started by host %s"), *Name));
	return EGeoLobbyRefusal::None;
}

void AGeoLobbyGameMode::CheckStart()
{
	if (bTravelStarted || !GameState)
	{
		return;
	}
	const FGeoLobbyHeadcount Now = FGeoLobbyHeadcount::Count(GameState, SecondsSinceFirstLogin());
	for (const TSharedRef<IGeoLobbyStartRule>& Rule : StartRules)
	{
		FString Reason;
		if (Rule->ShouldStart(Now, Reason))
		{
			StartTravel(Reason);
			return;
		}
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
	if (AGeoLobbyGameState* Lobby = GetGameState<AGeoLobbyGameState>())
	{
		Lobby->SetStarting();
	}
	// Carry the session limit along, so a test run with ?MaxPlayers=N keeps it on the world map.
	const FString Url = FString::Printf(TEXT("%s?%s=%d"), *UGeoSyncSettings::Get().WorldMap, GeoUrlOptions::MaxPlayers, GetSessionLimit());
	UE_LOG(LogGeoSync, Log, TEXT("Lobby: travel to %s (%s, %d players)"), *Url, *Reason, GetNumPlayers());
	GetWorld()->ServerTravel(Url);
}
