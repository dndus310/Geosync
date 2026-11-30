#pragma once

#include "CoreMinimal.h"

/**
 * Geodetic origin of the level. Unreal coordinates are a local frame anchored here.
 * Matches the CesiumGeoreference origin of the world map.
 */
struct GEOMGRS_API FGeoOrigin
{
	double LatitudeDeg = 0.0;
	double LongitudeDeg = 0.0;
	double HeightM = 0.0; // WGS84 ellipsoidal height of Unreal Z = 0

	bool operator==(const FGeoOrigin& Other) const
	{
		return LatitudeDeg == Other.LatitudeDeg && LongitudeDeg == Other.LongitudeDeg && HeightM == Other.HeightM;
	}
};

/** UTM position (standard zone) with grid convergence and point scale. */
struct GEOMGRS_API FGeoUtm
{
	int32 Zone = 0;          // 1..60
	bool bNorth = true;
	double EastingM = 0.0;
	double NorthingM = 0.0;
	double ConvergenceDeg = 0.0; // bearing of grid north, clockwise from true north
	double Scale = 1.0;
};

struct FGeoFrameImpl;

/**
 * Converts between Unreal coordinates and WGS84 for one fixed origin.
 *
 * Unreal axes follow Cesium for Unreal at the georeference origin:
 * +X = east, +Y = south, +Z = up, 1 unit = 1 cm. The frame is an exact
 * ECEF <-> local tangent plane transform (no flat-earth approximation).
 */
class GEOMGRS_API FGeoFrame
{
public:
	FGeoFrame();
	explicit FGeoFrame(const FGeoOrigin& InOrigin);

	const FGeoOrigin& GetOrigin() const { return Origin; }

	/** Unreal position (cm) -> (X = longitude deg, Y = latitude deg, Z = ellipsoidal height m), like Cesium. */
	FVector UnrealToLonLatHeight(const FVector& UnrealCm) const;

	/** (X = longitude deg, Y = latitude deg, Z = ellipsoidal height m) -> Unreal position (cm). */
	FVector LonLatHeightToUnreal(const FVector& LonLatHeight) const;

private:
	FGeoOrigin Origin;
	TSharedPtr<FGeoFrameImpl> Impl;
};

namespace GeoMgrs
{
	/** Latitude/longitude (deg) -> UTM in the standard zone. */
	GEOMGRS_API bool GeodeticToUtm(double LatitudeDeg, double LongitudeDeg, FGeoUtm& Out, FString* OutError = nullptr);

	/** UTM -> latitude/longitude (deg). */
	GEOMGRS_API bool UtmToGeodetic(int32 Zone, bool bNorth, double EastingM, double NorthingM, double& OutLatitudeDeg, double& OutLongitudeDeg, FString* OutError = nullptr);

	/**
	 * UTM -> MGRS text such as "52SCG2345678901". Digits is the total count of easting + northing
	 * digits (0, 2, 4, 6, 8, 10; 10 = 1 m). Coordinates are truncated, never rounded.
	 */
	GEOMGRS_API bool FormatMgrs(int32 Zone, bool bNorth, double EastingM, double NorthingM, int32 Digits, FString& Out, FString* OutError = nullptr);

	/** MGRS text -> UTM of the centre of the referenced square. Spaces are ignored. */
	GEOMGRS_API bool ParseMgrs(const FString& Mgrs, int32& OutZone, bool& bOutNorth, double& OutEastingM, double& OutNorthingM, int32& OutDigits, FString* OutError = nullptr);

	/** Inserts spaces for display: "52SCG2345678901" -> "52S CG 23456 78901". */
	GEOMGRS_API FString SpaceOut(const FString& Mgrs);
}
