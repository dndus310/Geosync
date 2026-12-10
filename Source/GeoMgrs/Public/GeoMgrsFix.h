#pragma once

#include "CoreMinimal.h"
#include "GeoMgrsFix.generated.h"

class FGeoFrame;

/**
 * A server-computed MGRS position, replicated as packed integers (about 13 bytes).
 * Clients build the MGRS text from these integers, so every client shows the same text.
 */
USTRUCT(BlueprintType)
struct GEOMGRS_API FGeoMgrsFix
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "MGRS")
	bool bValid = false;

	/** UTM zone, 1..60 (Korea: 51 or 52). */
	UPROPERTY(BlueprintReadOnly, Category = "MGRS")
	uint8 Zone = 0;

	UPROPERTY(BlueprintReadOnly, Category = "MGRS")
	bool bNorth = true;

	/** UTM easting, truncated to whole metres. */
	UPROPERTY(BlueprintReadOnly, Category = "MGRS")
	int32 EastingM = 0;

	/** UTM northing, truncated to whole metres. */
	UPROPERTY(BlueprintReadOnly, Category = "MGRS")
	int32 NorthingM = 0;

	/** Elevation above the geoid (ellipsoidal height minus geoid undulation), 0.1 m units, +-3276.7 m. */
	UPROPERTY(BlueprintReadOnly, Category = "MGRS")
	int32 ElevationDm = 0;

	/** ElevationDm is in this many units per metre. */
	static constexpr double ElevationUnitsPerMetre = 10.0;

	/** Elevation above the geoid in metres. */
	double GetElevationM() const { return ElevationDm / ElevationUnitsPerMetre; }

	/** Server time when this fix was computed, ms since the server world started. */
	UPROPERTY(BlueprintReadOnly, Category = "MGRS")
	int32 ServerTimeMs = 0;

	/** MGRS text, e.g. "52SCG2345678901" for Digits = 10. Empty when not valid. */
	FString ToMgrsString(int32 Digits = 10) const;

	/** Same as ToMgrsString with spaces: "52S CG 23456 78901". */
	FString ToDisplayString(int32 Digits = 10) const;

	/** True when both fixes point at the same 1 m square and elevation. */
	bool SamePlace(const FGeoMgrsFix& Other) const
	{
		return bValid == Other.bValid && Zone == Other.Zone && bNorth == Other.bNorth && EastingM == Other.EastingM
			&& NorthingM == Other.NorthingM && ElevationDm == Other.ElevationDm;
	}

	bool operator==(const FGeoMgrsFix& Other) const { return SamePlace(Other) && ServerTimeMs == Other.ServerTimeMs; }

	bool NetSerialize(FArchive& Ar, class UPackageMap* Map, bool& bOutSuccess);

	/**
	 * Computes a fix for an Unreal position (cm). GeoidUndulationM is N in h = H + N.
	 * Returns false (and an invalid fix) when the position cannot be converted.
	 */
	static bool Make(const FGeoFrame& Frame, const FVector& UnrealCm, double GeoidUndulationM, int32 InServerTimeMs, FGeoMgrsFix& Out, FString* OutError = nullptr);
};

template<>
struct TStructOpsTypeTraits<FGeoMgrsFix> : public TStructOpsTypeTraitsBase2<FGeoMgrsFix>
{
	enum
	{
		WithNetSerializer = true,
		WithIdenticalViaEquality = true,
	};
};
