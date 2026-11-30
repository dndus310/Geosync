#include "GeoPlayerController.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GeoLobbyGameMode.h"
#include "GeoPlayerState.h"
#include "GeoSyncLog.h"
#include "GeoWorldGameMode.h"
#include "HAL/PlatformProcess.h"
#include "Misc/CommandLine.h"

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
		BotRandom.Initialize(static_cast<int32>(FPlatformProcess::GetCurrentProcessId()));
	}
}

void AGeoPlayerController::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (bBot && IsLocalController())
	{
		TickBot(DeltaSeconds);
	}
}

void AGeoPlayerController::TickBot(float DeltaSeconds)
{
	if (!bBotReadySent && PlayerState)
	{
		bBotReadySent = true;
		ServerSetReady(true);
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

void AGeoPlayerController::GeoReady()
{
	ServerSetReady(true);
}

void AGeoPlayerController::GeoStart()
{
	ServerForceStart();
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

void AGeoPlayerController::ServerForceStart_Implementation()
{
	// Test and operator command. A real deployment would check an operator role here.
	if (AGeoLobbyGameMode* Lobby = GetWorld()->GetAuthGameMode<AGeoLobbyGameMode>())
	{
		Lobby->ForceStart(FString::Printf(TEXT("forced by %s"), PlayerState ? *PlayerState->GetPlayerName() : TEXT("?")));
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
	const FVector Target = Ground + FVector(0.0, 0.0, MyCharacter->GetCapsuleComponent()->GetScaledCapsuleHalfHeight() + 2.0);
	MyCharacter->TeleportTo(Target, MyCharacter->GetActorRotation());
	ClientReport(FString::Printf(TEXT("GeoGo %s -> (%.0f, %.0f, %.0f)"), *Mgrs, Target.X, Target.Y, Target.Z));
}

void AGeoPlayerController::ClientReport_Implementation(const FString& Message)
{
	ClientMessage(Message);
	UE_LOG(LogGeoSync, Display, TEXT("%s"), *Message);
}
