#pragma once

#include "CoreMinimal.h"

/** A point on the ground, degrees. */
struct FGeoLatLon
{
	double Lat = 0.0;
	double Lon = 0.0;
};

/** A latitude/longitude box, degrees. */
struct FGeoBounds
{
	double South = 0.0;
	double West = 0.0;
	double North = 0.0;
	double East = 0.0;

	/** An empty box that Include() grows. */
	static FGeoBounds Empty() { return FGeoBounds{90.0, 180.0, -90.0, -180.0}; }
	void Include(const FGeoLatLon& P)
	{
		South = FMath::Min(South, P.Lat);
		North = FMath::Max(North, P.Lat);
		West = FMath::Min(West, P.Lon);
		East = FMath::Max(East, P.Lon);
	}
	FGeoLatLon Center() const { return FGeoLatLon{(South + North) * 0.5, (West + East) * 0.5}; }
};

/**
 * The WGS84 ellipsoid: its constants and the earth-centred (ECEF, metres) maths the globe camera and the area
 * editor share. The only place these numbers and formulas are written.
 */
namespace GeoEllipsoid
{
	constexpr double SemiMajorM = 6378137.0;
	constexpr double SemiMinorM = 6356752.314245179;
	constexpr double EccentricitySq = 1.0 - (SemiMinorM * SemiMinorM) / (SemiMajorM * SemiMajorM);
	/** Length of one degree of latitude (and of longitude at the equator) used for sizes on the ground. */
	constexpr double MetersPerDegree = 111320.0;

	GEOSYNC50_API FVector ToEcef(double LatDeg, double LonDeg, double HeightM);
	/** Geodetic latitude and longitude of the ellipsoid point under an ECEF position. */
	GEOSYNC50_API FGeoLatLon FromEcef(const FVector& Ecef);
	/** Local frame on the ellipsoid: geodetic up, east, north (unit ECEF vectors). */
	GEOSYNC50_API void LocalFrame(double LatDeg, double LonDeg, FVector& OutUp, FVector& OutEast, FVector& OutNorth);
	/** Nearest point in front of Origin where the ray meets the ellipsoid; false when it misses (sky). */
	GEOSYNC50_API bool RayHit(const FVector& Origin, const FVector& Direction, FVector& OutEcef);
	/** Whether the surface at SurfaceEcef faces Eye (false: on the far side of the globe). */
	GEOSYNC50_API bool Faces(const FVector& SurfaceEcef, const FVector& EyeEcef);
	/** North-south and east-west size of a box in metres. */
	GEOSYNC50_API void SizeOf(const FGeoBounds& Bounds, double AtLatitudeDeg, double& OutNorthSouthM, double& OutEastWestM);
	/** The longer side of a box in metres. */
	GEOSYNC50_API double LongerSideOf(const FGeoBounds& Bounds);

	/** Degrees into [-180, 180). */
	GEOSYNC50_API double WrapDegrees(double Degrees);
	/** Rotation taking unit vector From onto unit vector To; identity when they are (nearly) the same. */
	GEOSYNC50_API FQuat4d Between(const FVector& From, const FVector& To);
}
