#pragma once

#include "CoreMinimal.h"

class AActor;
class AGameStateBase;
class APawn;
class FGeoFrame;
class UWorld;
struct FGeoSpawnTuning;

/** Finds the ground (static world collision: the baked Landscape) on a vertical line. */
class GEOSYNC50_API FGeoGroundProbe
{
public:
	explicit FGeoGroundProbe(const UWorld* InWorld) : World(InWorld) {}

	/** Actors the line passes through (players standing on the spot). */
	void Ignore(const AActor* Actor);
	void IgnorePawnsOf(const AGameStateBase* GameState);

	/** The ground point on the vertical through Around, looked for ReachCm above and below it. */
	bool Find(const FVector& Around, double ReachCm, FVector& OutGround) const;

private:
	const UWorld* World;
	TArray<const AActor*> Ignored;
};

/** Spawn spots for players sharing one PlayerStart: a grid centred on it (FGeoSpawnTuning), filled row by row. */
class GEOSYNC50_API FGeoSpawnGrid
{
public:
	explicit FGeoSpawnGrid(const FGeoSpawnTuning& InTuning) : Tuning(InTuning) {}

	/** Horizontal offset (cm) of the Index-th player from the PlayerStart; wraps around after Columns x Rows. */
	FVector OffsetFor(int32 Index) const;

private:
	const FGeoSpawnTuning& Tuning;
};

/** Where a pawn's feet are: its location, lowered by the capsule's half height for a character. */
namespace GeoPawn
{
	GEOSYNC50_API FVector FeetLocation(const APawn* Pawn);
}

/** MGRS reference -> ground position in the play region. Server only. */
class GEOSYNC50_API FGeoMgrsGroundLocator
{
public:
	FGeoMgrsGroundLocator(const FGeoFrame& InFrame, double InRegionHalfSizeM, double InTraceCm)
		: Frame(InFrame), RegionHalfSizeM(InRegionHalfSizeM), TraceCm(InTraceCm) {}

	/** Ground position (cm) for an MGRS reference, by tracing down onto the collision; false with the reason. */
	bool Locate(const FString& Mgrs, const FGeoGroundProbe& Probe, FVector& OutGroundCm, FString& OutError) const;

private:
	const FGeoFrame& Frame;
	double RegionHalfSizeM;
	double TraceCm;
};
