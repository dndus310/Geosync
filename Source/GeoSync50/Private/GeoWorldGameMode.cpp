#include "GeoWorldGameMode.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "GeoCharacter.h"
#include "GeoGround.h"
#include "GeoPlaySettings.h"
#include "GeoPlayerController.h"
#include "GeoPlayerState.h"
#include "GeoSyncLog.h"
#include "GeoSyncSettings.h"
#include "TimerManager.h"

namespace
{
	constexpr double MsPerSecond = 1000.0;
}

AGeoWorldGameMode::AGeoWorldGameMode()
{
	PlayerStateClass = AGeoPlayerState::StaticClass();
	PlayerControllerClass = AGeoPlayerController::StaticClass();
	DefaultPawnClass = AGeoCharacter::StaticClass();
	bUseSeamlessTravel = true;
}

int32 AGeoWorldGameMode::NowMs() const
{
	return static_cast<int32>(GetWorld()->GetTimeSeconds() * MsPerSecond);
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
		ServerLog.Open();
		GetWorldTimerManager().SetTimer(LogTimer, this, &AGeoWorldGameMode::AppendLog, Settings.MgrsLogIntervalSeconds, true);
		UE_LOG(LogGeoSync, Log, TEXT("World: MGRS log %s"), *ServerLog.GetPath());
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
	// All players share one PlayerStart: lay them out on a grid around it.
	const FGeoSpawnTuning& Tuning = UGeoPlaySettings::Get().Spawn;
	FTransform Spawn = StartSpot ? StartSpot->GetActorTransform() : FTransform::Identity;
	FVector Location = Spawn.GetLocation() + FGeoSpawnGrid(Tuning).OffsetFor(SpawnCount++);
	// The ground is real terrain: drop each spot onto the Landscape below (or above) it.
	FVector Ground;
	if (FGeoGroundProbe(GetWorld()).Find(Location, Tuning.GroundTraceCm, Ground))
	{
		const ACharacter* PawnCDO = Cast<ACharacter>(GetDefaultPawnClassForController(NewPlayer)->GetDefaultObject());
		const double HalfHeight = PawnCDO ? PawnCDO->GetCapsuleComponent()->GetUnscaledCapsuleHalfHeight() : UGeoPlaySettings::Get().Character.CapsuleHalfHeightCm;
		Location.Z = Ground.Z + HalfHeight + Tuning.ClearanceCm;
	}
	Spawn.SetLocation(Location);
	Spawn.SetScale3D(FVector::OneVector);
	return SpawnDefaultPawnAtTransform(NewPlayer, Spawn);
}

void AGeoWorldGameMode::UpdateFixes()
{
	FGeoMgrsFixUpdater(Frame, UGeoSyncSettings::Get().GeoidUndulationM).Update(GameState, NowMs());
}

void AGeoWorldGameMode::AppendLog()
{
	ServerLog.Append(GameState, Frame, UGeoSyncSettings::Get().GeoidUndulationM, NowMs());
}

bool AGeoWorldGameMode::MgrsToGround(const FString& Mgrs, FVector& OutGroundCm, FString& OutError) const
{
	// The line goes through whoever stands on the spot: only the ground counts.
	FGeoGroundProbe Probe(GetWorld());
	Probe.IgnorePawnsOf(GameState);
	const FGeoMgrsGroundLocator Locator(Frame, UGeoSyncSettings::Get().RegionHalfSizeM, UGeoPlaySettings::Get().Ground.MgrsTraceCm);
	return Locator.Locate(Mgrs, Probe, OutGroundCm, OutError);
}
