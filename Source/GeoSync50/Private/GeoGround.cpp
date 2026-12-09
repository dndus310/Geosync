#include "GeoGround.h"

#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "GeoMgrs.h"
#include "GeoPlaySettings.h"

namespace
{
	constexpr double CmPerM = 100.0;
}

void FGeoGroundProbe::Ignore(const AActor* Actor)
{
	if (Actor)
	{
		Ignored.Add(Actor);
	}
}

void FGeoGroundProbe::IgnorePawnsOf(const AGameStateBase* GameState)
{
	if (GameState)
	{
		for (const APlayerState* PS : GameState->PlayerArray)
		{
			Ignore(PS ? PS->GetPawn() : nullptr);
		}
	}
}

bool FGeoGroundProbe::Find(const FVector& Around, double ReachCm, FVector& OutGround) const
{
	if (!World)
	{
		return false;
	}
	FCollisionQueryParams Params(SCENE_QUERY_STAT(GeoGroundProbe), true);
	for (const AActor* Actor : Ignored)
	{
		Params.AddIgnoredActor(Actor);
	}
	FHitResult Hit;
	const FVector Reach(0.0, 0.0, ReachCm);
	if (!World->LineTraceSingleByChannel(Hit, Around + Reach, Around - Reach, ECC_WorldStatic, Params))
	{
		return false;
	}
	OutGround = Hit.ImpactPoint;
	return true;
}

FVector FGeoSpawnGrid::OffsetFor(int32 Index) const
{
	const int32 Columns = FMath::Max(Tuning.Columns, 1), Rows = FMath::Max(Tuning.Rows, 1);
	const int32 Column = Index % Columns, Row = Index / Columns % Rows;
	return FVector((Column - (Columns - 1) * 0.5) * Tuning.SpacingCm, (Row - (Rows - 1) * 0.5) * Tuning.SpacingCm, 0.0);
}

FVector GeoPawn::FeetLocation(const APawn* Pawn)
{
	FVector Location = Pawn->GetActorLocation();
	if (const ACharacter* Character = Cast<ACharacter>(Pawn))
	{
		Location.Z -= Character->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
	}
	return Location;
}

bool FGeoMgrsGroundLocator::Locate(const FString& Mgrs, const FGeoGroundProbe& Probe, FVector& OutGroundCm, FString& OutError) const
{
	int32 Zone = 0, Digits = 0;
	bool bNorth = true;
	double E = 0.0, N = 0.0, Lat = 0.0, Lon = 0.0;
	if (!GeoMgrs::ParseMgrs(Mgrs, Zone, bNorth, E, N, Digits, &OutError) || !GeoMgrs::UtmToGeodetic(Zone, bNorth, E, N, Lat, Lon, &OutError))
	{
		return false;
	}
	const FVector Flat = Frame.LonLatHeightToUnreal(FVector(Lon, Lat, Frame.GetOrigin().HeightM));
	const double HalfCm = RegionHalfSizeM * CmPerM;
	if (FMath::Abs(Flat.X) > HalfCm || FMath::Abs(Flat.Y) > HalfCm)
	{
		OutError = TEXT("outside the play region");
		return false;
	}
	if (!Probe.Find(Flat, TraceCm, OutGroundCm))
	{
		OutError = TEXT("no ground under that point");
		return false;
	}
	return true;
}
