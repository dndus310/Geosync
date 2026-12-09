#include "GeoPlayerController.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GeoLobbyGameMode.h"
#include "GeoLobbyLinkSubsystem.h"
#include "GeoMgrsTracking.h"
#include "GeoPlaySettings.h"
#include "GeoPlayerState.h"
#include "GeoSyncLog.h"
#include "GeoSyncSettings.h"
#include "GeoTestBot.h"
#include "GeoWorldGameMode.h"
#include "Kismet/GameplayStatics.h"

namespace
{
	constexpr double DmPerM = 10.0;
}

AGeoPlayerController::AGeoPlayerController()
{
	PrimaryActorTick.bCanEverTick = true;
}

void AGeoPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (IsLocalController())
	{
		TestBot = UGeoTestBot::CreateIfRequested(*this);
	}
}

void AGeoPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	LobbyScreen.Hide(*this);
	Super::EndPlay(EndPlayReason);
}

void AGeoPlayerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsLocalController())
	{
		return;
	}
	const bool bWasShown = LobbyScreen.IsShown();
	LobbyScreen.Update(*this);
	if (LobbyScreen.IsShown() && !bWasShown)
	{
		LobbyMessage = FText::GetEmpty();  // a new visit to the lobby starts without the last visit's answer
	}
	if (TestBot)
	{
		TestBot->Tick(*this, DeltaSeconds);
	}
}

// ---------------------------------------------------------------- requests

void AGeoPlayerController::GeoReady()
{
	SetReady(true);
}

void AGeoPlayerController::GeoStart()
{
	RequestStart();
}

void AGeoPlayerController::SetReady(bool bReady)
{
	ServerSetReady(bReady);
}

void AGeoPlayerController::ToggleReady()
{
	const AGeoPlayerState* GPS = GetPlayerState<AGeoPlayerState>();
	SetReady(!(GPS && GPS->IsReady()));
}

void AGeoPlayerController::RequestStart()
{
	LobbyMessage = FText::GetEmpty();
	ServerRequestStart();
}

void AGeoPlayerController::OpenAreaEditor()
{
	const FString Map = UGeoSyncSettings::Get().AreaEditorMap;
	FString Lobby;
	if (UGeoLobbyLinkSubsystem* Link = GetGameInstance()->GetSubsystem<UGeoLobbyLinkSubsystem>())
	{
		Link->RememberLobbyOf(GetWorld());
		Lobby = Link->GetLobbyAddress();
	}
	UE_LOG(LogGeoSync, Display, TEXT("Lobby: open the area editor %s (lobby %s)"), *Map, Lobby.IsEmpty() ? TEXT("-") : *Lobby);
	// Leaves the lobby server; the area editor is a local level and the way back reconnects to the lobby.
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
		? FString::Printf(TEXT("MGRS %s, elevation %.1f m (server t=%d ms)"), *GPS->GetMgrs().ToDisplayString(GeoMgrsLog::Digits), GPS->GetMgrs().ElevationDm / DmPerM, GPS->GetMgrs().ServerTimeMs)
		: FString(TEXT("no MGRS yet"));
	ClientMessage(Text);
	UE_LOG(LogGeoSync, Display, TEXT("%s"), *Text);
}

// ---------------------------------------------------------------- server side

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
	const EGeoLobbyRefusal Refusal = Lobby ? Lobby->RequestStart(this) : EGeoLobbyRefusal::NotInLobby;
	if (Refusal != EGeoLobbyRefusal::None)
	{
		ClientStartRefused(Refusal);
	}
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
	const double Lift = MyCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + UGeoPlaySettings::Get().Ground.TeleportClearanceCm;
	const FVector Target = Ground + FVector(0.0, 0.0, Lift);
	MyCharacter->TeleportTo(Target, MyCharacter->GetActorRotation());
	ClientReport(FString::Printf(TEXT("GeoGo %s -> (%.0f, %.0f, %.0f)"), *Mgrs, Target.X, Target.Y, Target.Z));
}

// ---------------------------------------------------------------- client side

void AGeoPlayerController::ClientReport_Implementation(const FString& Message)
{
	ClientMessage(Message);
	UE_LOG(LogGeoSync, Display, TEXT("%s"), *Message);
}

void AGeoPlayerController::ClientStartRefused_Implementation(EGeoLobbyRefusal Refusal)
{
	const FText Message = GeoLobbyText::Describe(Refusal);
	ClientMessage(Message.ToString());
	if (Refusal == EGeoLobbyRefusal::NotInLobby)
	{
		// Not a lobby answer: there is no lobby screen to show it on.
		UE_LOG(LogGeoSync, Display, TEXT("%s"), *Message.ToString());
		return;
	}
	LobbyMessage = Message;
	UE_LOG(LogGeoSync, Display, TEXT("Lobby: %s"), *Message.ToString());
}
