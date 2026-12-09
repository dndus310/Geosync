#include "GeoPlayerController.h"

#include "Components/CapsuleComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GeoLobbyGameMode.h"
#include "GeoAreaServerSubsystem.h"
#include "GeoLobbyGameState.h"
#include "GeoPlayerState.h"
#include "GeoSyncLog.h"
#include "GeoSyncSettings.h"
#include "GeoWorldGameMode.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/PlatformProcess.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "SGeoLobbyWidget.h"
#include "UnrealClient.h"
#include "Widgets/SWeakWidget.h"

AGeoPlayerController::AGeoPlayerController()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AGeoPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (IsLocalController())
	{
		bBot = FParse::Param(FCommandLine::Get(), TEXT("geobot"));
		FParse::Value(FCommandLine::Get(), TEXT("-geogo="), BotGoMgrs);
		FParse::Value(FCommandLine::Get(), TEXT("-geoshot="), BotShotDelay);
		FParse::Value(FCommandLine::Get(), TEXT("-geohoststart="), BotHostStartAt);
		bBotStartTry = FParse::Param(FCommandLine::Get(), TEXT("geostarttry"));
		FParse::Value(FCommandLine::Get(), TEXT("-geolobbyshot="), BotLobbyShotAt);
		FParse::Value(FCommandLine::Get(), TEXT("-geohostleave="), BotHostLeaveAt);
		bBotHostShot = FParse::Param(FCommandLine::Get(), TEXT("geohostshot"));
		BotRandom.Initialize(static_cast<int32>(FPlatformProcess::GetCurrentProcessId()));
	}
}

void AGeoPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	HideLobbyScreen();
	Super::EndPlay(EndPlayReason);
}

void AGeoPlayerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsLocalController())
	{
		return;
	}
	// The controller survives seamless travel, so the screen follows the map rather than BeginPlay.
	UpdateLobbyScreen();
	// -geoopenareaeditor[=<s>]: press "훈련지역 편집" 2 s (or <s>) after the lobby screen is up, once per process (coming back must not loop).
	static bool bAreaEditorOptionUsed = false;
	float Delay = 2.f;
	const bool bAreaEditorOption = FParse::Value(FCommandLine::Get(), TEXT("-geoopenareaeditor="), Delay)
		|| FParse::Param(FCommandLine::Get(), TEXT("geoopenareaeditor"));
	if (!bAreaEditorOptionUsed && LobbyWidget.IsValid() && PlayerState && bAreaEditorOption)
	{
		AreaEditorOptionWait += DeltaSeconds;
		if (AreaEditorOptionWait >= Delay)
		{
			bAreaEditorOptionUsed = true;
			OpenAreaEditor();
			return;
		}
	}
	if (bBot)
	{
		TickBot(DeltaSeconds);
	}
}

void AGeoPlayerController::UpdateLobbyScreen()
{
	const bool bInLobby = GetWorld() && GetWorld()->GetGameState<AGeoLobbyGameState>() != nullptr;
	const bool bCanShow = FApp::CanEverRender() && GEngine && GEngine->GameViewport;
	if (bInLobby && bCanShow && !LobbyWidget.IsValid())
	{
		ShowLobbyScreen();
	}
	else if (!bInLobby && LobbyWidget.IsValid())
	{
		HideLobbyScreen();
	}
}

void AGeoPlayerController::ShowLobbyScreen()
{
	LobbyMessage.Reset();
	LobbyWidget = SNew(SGeoLobbyWidget).Owner(this);
	LobbyViewportContent = SNew(SWeakWidget).PossiblyNullContent(LobbyWidget);
	GEngine->GameViewport->AddViewportWidgetContent(LobbyViewportContent.ToSharedRef(), 10);
	SetShowMouseCursor(true);
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(LobbyWidget);
	Mode.SetHideCursorDuringCapture(false);
	SetInputMode(Mode);
	UE_LOG(LogGeoSync, Log, TEXT("Lobby screen shown"));
}

void AGeoPlayerController::HideLobbyScreen()
{
	if (!LobbyWidget.IsValid())
	{
		return;
	}
	if (GEngine && GEngine->GameViewport && LobbyViewportContent.IsValid())
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(LobbyViewportContent.ToSharedRef());
	}
	LobbyViewportContent.Reset();
	LobbyWidget.Reset();
	SetShowMouseCursor(false);
	SetInputMode(FInputModeGameOnly());
	UE_LOG(LogGeoSync, Log, TEXT("Lobby screen closed"));
}

void AGeoPlayerController::TickBot(float DeltaSeconds)
{
	if (!bBotReadySent && PlayerState)
	{
		bBotReadySent = true;
		ServerSetReady(true);
	}
	if (GetWorld()->GetGameState<AGeoLobbyGameState>())
	{
		TickBotLobby(DeltaSeconds);
		return;
	}
	APawn* MyPawn = GetPawn();
	if (!MyPawn)
	{
		return;
	}
	const float Before = BotPawnSeconds;
	BotPawnSeconds += DeltaSeconds;
	if (!BotGoMgrs.IsEmpty() && Before < 3.f && BotPawnSeconds >= 3.f)
	{
		GeoGo(BotGoMgrs);
	}
	if (BotShotDelay >= 0.f)
	{
		// Four views from where the character stands, 2 s apart, 4 degrees below the horizon.
		const float Due = BotShotDelay + 2.f * BotShotsTaken;
		if (BotShotsTaken < 4 && BotPawnSeconds >= Due)
		{
			SetControlRotation(FRotator(-4.0, -90.0 + 90.0 * BotShotsTaken, 0.0));
			ConsoleCommand(TEXT("HighResShot 1600x900"));
			UE_LOG(LogGeoSync, Display, TEXT("Bot: screenshot %d at %s, yaw %.0f"), BotShotsTaken, *MyPawn->GetActorLocation().ToString(), -90.0 + 90.0 * BotShotsTaken);
			++BotShotsTaken;
		}
		return;
	}
	BotTurnIn -= DeltaSeconds;
	if (BotTurnIn <= 0.f)
	{
		BotTurnIn = BotRandom.FRandRange(2.f, 5.f);
		const double Yaw = BotRandom.FRandRange(0.f, 360.f);
		BotDirection = FRotator(0.0, Yaw, 0.0).Vector();
	}
	MyPawn->AddMovementInput(BotDirection, 1.f);
}

void AGeoPlayerController::TickBotLobby(float DeltaSeconds)
{
	const AGeoLobbyGameState* Lobby = GetWorld()->GetGameState<AGeoLobbyGameState>();
	const AGeoPlayerState* Me = GetPlayerState<AGeoPlayerState>();
	if (!Lobby || !Me || Me->GetJoinOrder() <= 0 || Lobby->IsStarting())
	{
		return;
	}
	const int32 Listed = Lobby->PlayerArray.Num();
	if (BotHostLeaveAt > 0 && Me->IsHost() && Listed >= BotHostLeaveAt)
	{
		BotHostLeaveWait = BotHostLeaveWait < 0.f ? 3.f : BotHostLeaveWait - DeltaSeconds;
		if (BotHostLeaveWait <= 0.f)
		{
			BotHostLeaveAt = 0;
			UE_LOG(LogGeoSync, Display, TEXT("Bot: host leaves the lobby with %d players"), Listed);
			ConsoleCommand(TEXT("quit"));
			return;
		}
	}
	if (bBotHostShot && !bBotHostShotTaken && LobbyWidget.IsValid())
	{
		bBotSawGuest |= !Me->IsHost();
		if (bBotSawGuest && Me->IsHost())
		{
			// Became host by handover: one second for the screen to show it, then capture.
			BotHostShotWait = BotHostShotWait < 0.f ? 1.f : BotHostShotWait - DeltaSeconds;
			if (BotHostShotWait <= 0.f)
			{
				bBotHostShotTaken = true;
				FScreenshotRequest::RequestScreenshot(FString(), true, true);
				UE_LOG(LogGeoSync, Display, TEXT("Bot: became host by handover, lobby screenshot with %d players listed"), LobbyWidget->GetListedCount());
			}
		}
	}
	if (BotHostStartAt > 0 && !bBotStartSent && Me->IsHost() && Listed >= BotHostStartAt)
	{
		BotHostStartWait = BotHostStartWait < 0.f ? 5.f : BotHostStartWait - DeltaSeconds;
		if (BotHostStartWait <= 0.f)
		{
			bBotStartSent = true;
			UE_LOG(LogGeoSync, Display, TEXT("Bot: host presses Start with %d players"), Listed);
			RequestStart();
		}
	}
	if (bBotStartTry && !bBotStartSent && !Me->IsHost())
	{
		bBotStartSent = true;
		UE_LOG(LogGeoSync, Display, TEXT("Bot: not host, presses Start anyway"));
		RequestStart();
	}
	if (BotLobbyShotAt > 0 && !bBotLobbyShotTaken && LobbyWidget.IsValid() && LobbyWidget->GetListedCount() >= BotLobbyShotAt)
	{
		// One more second so the list and the server's reply have settled on screen.
		BotLobbyShotWait = BotLobbyShotWait < 0.f ? 1.f : BotLobbyShotWait - DeltaSeconds;
		if (BotLobbyShotWait <= 0.f)
		{
			bBotLobbyShotTaken = true;
			FScreenshotRequest::RequestScreenshot(FString(), true, true);
			UE_LOG(LogGeoSync, Display, TEXT("Bot: lobby screenshot with %d players listed"), LobbyWidget->GetListedCount());
		}
	}
}

void AGeoPlayerController::GeoReady()
{
	ServerSetReady(true);
}

void AGeoPlayerController::GeoStart()
{
	RequestStart();
}

void AGeoPlayerController::ToggleReady()
{
	const AGeoPlayerState* GPS = GetPlayerState<AGeoPlayerState>();
	ServerSetReady(!(GPS && GPS->IsReady()));
}

void AGeoPlayerController::RequestStart()
{
	LobbyMessage.Reset();
	ServerRequestStart();
}

void AGeoPlayerController::OpenAreaEditor()
{
	const FString Map = UGeoSyncSettings::Get().AreaEditorMap;
	UWorld* World = GetWorld();
	FString Lobby;
	if (World && !World->URL.Host.IsEmpty())
	{
		Lobby = FString::Printf(TEXT("%s:%d"), *World->URL.Host, World->URL.Port);
	}
	if (UGeoAreaServerSubsystem* Areas = GetGameInstance()->GetSubsystem<UGeoAreaServerSubsystem>())
	{
		Areas->LobbyAddress = Lobby;
	}
	UE_LOG(LogGeoSync, Display, TEXT("Lobby: open the area editor %s (lobby %s)"), *Map, Lobby.IsEmpty() ? TEXT("-") : *Lobby);
	// Leaves the lobby server; the area editor is a local level and the way back reconnects to Lobby.
	UGameplayStatics::OpenLevel(this, FName(*Map), true);
}

void AGeoPlayerController::GeoGo(const FString& Mgrs)
{
	ServerMoveToMgrs(Mgrs);
}

void AGeoPlayerController::GeoWhere()
{
	const AGeoPlayerState* GPS = GetPlayerState<AGeoPlayerState>();
	const FString Text = GPS && GPS->GetMgrs().bValid
		? FString::Printf(TEXT("MGRS %s, elevation %.1f m (server t=%d ms)"), *GPS->GetMgrs().ToDisplayString(10), GPS->GetMgrs().ElevationDm / 10.0, GPS->GetMgrs().ServerTimeMs)
		: FString(TEXT("no MGRS yet"));
	ClientMessage(Text);
	UE_LOG(LogGeoSync, Display, TEXT("%s"), *Text);
}

void AGeoPlayerController::ServerSetReady_Implementation(bool bReady)
{
	if (AGeoPlayerState* GPS = GetPlayerState<AGeoPlayerState>())
	{
		GPS->SetReady(bReady);
	}
}

void AGeoPlayerController::ServerRequestStart_Implementation()
{
	AGeoLobbyGameMode* Lobby = GetWorld()->GetAuthGameMode<AGeoLobbyGameMode>();
	if (!Lobby)
	{
		ClientReport(TEXT("시작은 대기실에서만 할 수 있습니다."));
		return;
	}
	FString Refusal;
	if (!Lobby->RequestStart(this, Refusal))
	{
		ClientLobbyMessage(Refusal);
	}
}

void AGeoPlayerController::ClientLobbyMessage_Implementation(const FString& Message)
{
	LobbyMessage = Message;
	ClientMessage(Message);
	UE_LOG(LogGeoSync, Display, TEXT("Lobby: %s"), *Message);
}

void AGeoPlayerController::ServerMoveToMgrs_Implementation(const FString& Mgrs)
{
	const AGeoWorldGameMode* World = GetWorld()->GetAuthGameMode<AGeoWorldGameMode>();
	ACharacter* MyCharacter = GetPawn<ACharacter>();
	if (!World || !MyCharacter)
	{
		ClientReport(TEXT("GeoGo works on the world map with a character"));
		return;
	}
	FVector Ground;
	FString Error;
	if (!World->MgrsToGround(Mgrs, Ground, Error))
	{
		ClientReport(FString::Printf(TEXT("GeoGo %s refused: %s"), *Mgrs, *Error));
		return;
	}
	const FVector Target = Ground + FVector(0.0, 0.0, MyCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.0);
	MyCharacter->TeleportTo(Target, MyCharacter->GetActorRotation());
	ClientReport(FString::Printf(TEXT("GeoGo %s -> (%.0f, %.0f, %.0f)"), *Mgrs, Target.X, Target.Y, Target.Z));
}

void AGeoPlayerController::ClientReport_Implementation(const FString& Message)
{
	ClientMessage(Message);
	UE_LOG(LogGeoSync, Display, TEXT("%s"), *Message);
}
