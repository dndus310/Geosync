#include "GeoLobbyGameMode.h"

#include "Engine/World.h"
#include "GameFramework/GameSession.h"
#include "GameFramework/GameStateBase.h"
#include "GeoLobbyGameState.h"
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

void AGeoLobbyGameMode::InitGameState()
{
	Super::InitGameState();
	if (AGeoLobbyGameState* Lobby = GetGameState<AGeoLobbyGameState>())
	{
		Lobby->SetRules(GameSession ? GameSession->MaxPlayers : 50, PlayersToStart);
	}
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
	AGeoPlayerState* GPS = NewPlayer ? NewPlayer->GetPlayerState<AGeoPlayerState>() : nullptr;
	if (GPS)
	{
		GPS->SetJoinOrder(++JoinCounter);
		if (!FindHost())
		{
			MakeHost(GPS);
		}
	}
	UE_LOG(LogGeoSync, Log, TEXT("Lobby: join %s (%d/%d)"),
		GPS ? *GPS->GetPlayerName() : TEXT("?"), GetNumPlayers(), GameSession ? GameSession->MaxPlayers : -1);
}

void AGeoLobbyGameMode::Logout(AController* Exiting)
{
	// The leaving player's state is still in PlayerArray here: hand the host role on before it goes.
	AGeoPlayerState* Leaving = Exiting ? Exiting->GetPlayerState<AGeoPlayerState>() : nullptr;
	if (Leaving && Leaving->IsHost() && GameState && !bTravelStarted)
	{
		Leaving->SetHost(false);
		AGeoPlayerState* Next = nullptr;
		for (APlayerState* PS : GameState->PlayerArray)
		{
			AGeoPlayerState* GPS = Cast<AGeoPlayerState>(PS);
			if (GPS && GPS != Leaving && GPS->GetJoinOrder() > 0 && (!Next || GPS->GetJoinOrder() < Next->GetJoinOrder()))
			{
				Next = GPS;
			}
		}
		if (Next)
		{
			MakeHost(Next);
		}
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

AGeoPlayerState* AGeoLobbyGameMode::FindHost() const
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

void AGeoLobbyGameMode::MakeHost(AGeoPlayerState* NewHost)
{
	NewHost->SetHost(true);
	UE_LOG(LogGeoSync, Log, TEXT("Lobby: host %s (join order %d)"), *NewHost->GetPlayerName(), NewHost->GetJoinOrder());
}

bool AGeoLobbyGameMode::RequestStart(APlayerController* Requester, FString& OutRefusal)
{
	const AGeoPlayerState* GPS = Requester ? Requester->GetPlayerState<AGeoPlayerState>() : nullptr;
	const FString Name = GPS ? GPS->GetPlayerName() : FString(TEXT("?"));
	if (bTravelStarted)
	{
		OutRefusal = TEXT("이미 필드로 이동하는 중입니다.");
		return false;
	}
	if (!GPS || !GPS->IsHost())
	{
		const AGeoPlayerState* Host = FindHost();
		UE_LOG(LogGeoSync, Log, TEXT("Lobby: start refused for %s (not host; host is %s)"), *Name, Host ? *Host->GetPlayerName() : TEXT("none"));
		OutRefusal = TEXT("방장만 시작할 수 있습니다.");
		return false;
	}
	StartTravel(FString::Printf(TEXT("started by host %s"), *Name));
	return true;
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
	if (AGeoLobbyGameState* Lobby = GetGameState<AGeoLobbyGameState>())
	{
		Lobby->SetStarting();
	}
	// Carry the session limit along, so a test run with ?MaxPlayers=N keeps it on the world map.
	const FString Url = FString::Printf(TEXT("%s?MaxPlayers=%d"), *UGeoSyncSettings::Get().WorldMap, GameSession ? GameSession->MaxPlayers : 50);
	UE_LOG(LogGeoSync, Log, TEXT("Lobby: travel to %s (%s, %d players)"), *Url, *Reason, GetNumPlayers());
	GetWorld()->ServerTravel(Url);
}
