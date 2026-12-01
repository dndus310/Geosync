#include "GeoWorldGameMode.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GeoCharacter.h"
#include "GeoMgrsFix.h"
#include "GeoPlayerController.h"
#include "GeoPlayerState.h"
#include "GeoSyncLog.h"
#include "GeoSyncSettings.h"
#include "HAL/FileManager.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "TimerManager.h"

namespace
{
	FVector FeetLocation(const APawn* Pawn)
	{
		FVector Loc = Pawn->GetActorLocation();
		if (const ACharacter* Character = Cast<ACharacter>(Pawn))
		{
			Loc.Z -= Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
		}
		return Loc;
	}
}

AGeoWorldGameMode::AGeoWorldGameMode()
{
	PlayerStateClass = AGeoPlayerState::StaticClass();
	PlayerControllerClass = AGeoPlayerController::StaticClass();
	DefaultPawnClass = AGeoCharacter::StaticClass();
	bUseSeamlessTravel = true;
}

void AGeoWorldGameMode::InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage)
{
	Super::InitGame(MapName, Options, ErrorMessage);
	Frame = FGeoFrame(UGeoSyncSettings::Get().GetOrigin());
	const FGeoOrigin& O = Frame.GetOrigin();
	UE_LOG(LogGeoSync, Log, TEXT("World: origin lat=%.7f lon=%.7f h=%.2f"), O.LatitudeDeg, O.LongitudeDeg, O.HeightM);
}

void AGeoWorldGameMode::BeginPlay()
{
	Super::BeginPlay();
	const UGeoSyncSettings& Settings = UGeoSyncSettings::Get();
	if (Settings.MgrsUpdateHz > 0.f)
	{
		GetWorldTimerManager().SetTimer(UpdateTimer, this, &AGeoWorldGameMode::UpdateFixes, 1.f / Settings.MgrsUpdateHz, true);
	}
	if (Settings.MgrsLogIntervalSeconds > 0.f)
	{
		LogPath = FPaths::ProjectLogDir() / FString::Printf(TEXT("mgrs-server-%s.jsonl"), *FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S")));
		GetWorldTimerManager().SetTimer(LogTimer, this, &AGeoWorldGameMode::AppendLog, Settings.MgrsLogIntervalSeconds, true);
		UE_LOG(LogGeoSync, Log, TEXT("World: MGRS log %s"), *LogPath);
	}
}

void AGeoWorldGameMode::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	GetWorldTimerManager().ClearTimer(UpdateTimer);
	GetWorldTimerManager().ClearTimer(LogTimer);
	Super::EndPlay(EndPlayReason);
}

APawn* AGeoWorldGameMode::SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot)
{
	// 50 players share one PlayerStart: lay them out on an 8 x 8 grid, 3 m apart.
	FTransform Spawn = StartSpot ? StartSpot->GetActorTransform() : FTransform::Identity;
	const int32 Index = SpawnCount++;
	const double Spacing = 300.0;
	const FVector Offset(((Index % 8) - 3.5) * Spacing, ((Index / 8 % 8) - 3.5) * Spacing, 0.0);
	FVector Location = Spawn.GetLocation() + Offset;
	// The ground is real terrain now: drop each spot onto the Landscape below (or above) it.
	FHitResult Hit;
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GeoSpawnGround), true);
	if (GetWorld()->LineTraceSingleByChannel(Hit, Location + FVector(0, 0, 50000.0), Location - FVector(0, 0, 50000.0), ECC_WorldStatic, Params))
	{
		const ACharacter* PawnCDO = Cast<ACharacter>(GetDefaultPawnClassForController(NewPlayer)->GetDefaultObject());
		const double HalfHeight = PawnCDO ? PawnCDO->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : 88.0;
		Location.Z = Hit.ImpactPoint.Z + HalfHeight + 5.0;
	}
	Spawn.SetLocation(Location);
	Spawn.SetScale3D(FVector::OneVector);
	return SpawnDefaultPawnAtTransform(NewPlayer, Spawn);
}

void AGeoWorldGameMode::UpdateFixes()
{
	if (!GameState)
	{
		return;
	}
	const double Geoid = UGeoSyncSettings::Get().GeoidUndulationM;
	const int32 NowMs = static_cast<int32>(GetWorld()->GetTimeSeconds() * 1000.0);
	for (APlayerState* PS : GameState->PlayerArray)
	{
		AGeoPlayerState* GPS = Cast<AGeoPlayerState>(PS);
		const APawn* Pawn = GPS ? GPS->GetPawn() : nullptr;
		if (!Pawn)
		{
			continue;
		}
		FGeoMgrsFix Fix;
		FString Error;
		if (!FGeoMgrsFix::Make(Frame, FeetLocation(Pawn), Geoid, NowMs, Fix, &Error))
		{
			UE_LOG(LogGeoSync, Warning, TEXT("World: no MGRS for %s: %s"), *GPS->GetPlayerName(), *Error);
			continue;
		}
		// Only a new 1 m square (or elevation) is sent; the time stamp alone never triggers replication.
		if (!Fix.SamePlace(GPS->GetMgrs()))
		{
			GPS->SetMgrs(Fix);
		}
	}
}

void AGeoWorldGameMode::AppendLog()
{
	if (!GameState || LogPath.IsEmpty())
	{
		return;
	}
	const int32 NowMs = static_cast<int32>(GetWorld()->GetTimeSeconds() * 1000.0);
	FString Lines;
	for (APlayerState* PS : GameState->PlayerArray)
	{
		const AGeoPlayerState* GPS = Cast<AGeoPlayerState>(PS);
		const APawn* Pawn = GPS ? GPS->GetPawn() : nullptr;
		if (!Pawn || !GPS->GetMgrs().bValid)
		{
			continue;
		}
		const FGeoMgrsFix& Fix = GPS->GetMgrs();
		const FVector Feet = FeetLocation(Pawn);
		// "mgrs"/"elev_m": the fix clients have (made up to 1/MgrsUpdateHz earlier, at another position).
		// "mgrs_now"/"elev_now": computed from "ue" right now, so position and MGRS can be checked together.
		FGeoMgrsFix Now;
		FGeoMgrsFix::Make(Frame, Feet, UGeoSyncSettings::Get().GeoidUndulationM, NowMs, Now);
		// "air": 1 while the character is falling or jumping (off the ground on purpose, e.g. over a crest).
		const ACharacter* Character = Cast<ACharacter>(Pawn);
		const int32 bAir = Character && Character->GetCharacterMovement() && Character->GetCharacterMovement()->IsFalling() ? 1 : 0;
		Lines += FString::Printf(TEXT("{\"now\":%d,\"id\":%d,\"name\":\"%s\",\"t\":%d,\"mgrs\":\"%s\",\"elev_m\":%.1f,\"mgrs_now\":\"%s\",\"elev_now\":%.1f,\"air\":%d,\"ue\":[%.1f,%.1f,%.1f]}\n"),
			NowMs, GPS->GetPlayerId(), *GPS->GetPlayerName().ReplaceCharWithEscapedChar(), Fix.ServerTimeMs, *Fix.ToMgrsString(10),
			Fix.ElevationDm / 10.0, *Now.ToMgrsString(10), Now.ElevationDm / 10.0, bAir, Feet.X, Feet.Y, Feet.Z);
	}
	if (!Lines.IsEmpty())
	{
		FFileHelper::SaveStringToFile(Lines, *LogPath, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}
}

bool AGeoWorldGameMode::MgrsToGround(const FString& Mgrs, FVector& OutGroundCm, FString& OutError) const
{
	int32 Zone = 0, Digits = 0;
	bool bNorth = true;
	double E = 0.0, N = 0.0, Lat = 0.0, Lon = 0.0;
	if (!GeoMgrs::ParseMgrs(Mgrs, Zone, bNorth, E, N, Digits, &OutError) || !GeoMgrs::UtmToGeodetic(Zone, bNorth, E, N, Lat, Lon, &OutError))
	{
		return false;
	}
	const FVector Flat = Frame.LonLatHeightToUnreal(FVector(Lon, Lat, Frame.GetOrigin().HeightM));
	const double HalfCm = UGeoSyncSettings::Get().RegionHalfSizeM * 100.0;
	if (FMath::Abs(Flat.X) > HalfCm || FMath::Abs(Flat.Y) > HalfCm)
	{
		OutError = TEXT("outside the play region");
		return false;
	}
	FHitResult Hit;
	const FVector Top(Flat.X, Flat.Y, Flat.Z + 1000000.0);
	const FVector Bottom(Flat.X, Flat.Y, Flat.Z - 1000000.0);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GeoMgrsToGround), true);
	for (APlayerState* PS : GameState->PlayerArray)
	{
		if (const APawn* Pawn = PS ? PS->GetPawn() : nullptr)
		{
			Params.AddIgnoredActor(Pawn);
		}
	}
	if (!GetWorld()->LineTraceSingleByChannel(Hit, Top, Bottom, ECC_WorldStatic, Params))
	{
		OutError = TEXT("no ground under that point");
		return false;
	}
	OutGroundCm = Hit.ImpactPoint;
	return true;
}
