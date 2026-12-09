#include "GeoEllipsoid.h"

namespace
{
	constexpr int32 FromEcefIterations = 4;      // Bowring: enough for sub-millimetre latitude
	constexpr double NearPoleCosine = 1e-9;
	constexpr double SameDirectionDot = 1.0 - 1e-15;
	constexpr double MinCosineForSize = 0.1;     // keeps east-west sizes finite next to the poles
}

FVector GeoEllipsoid::ToEcef(double LatDeg, double LonDeg, double HeightM)
{
	const double Lat = FMath::DegreesToRadians(LatDeg), Lon = FMath::DegreesToRadians(LonDeg);
	const double SinLat = FMath::Sin(Lat), CosLat = FMath::Cos(Lat);
	const double N = SemiMajorM / FMath::Sqrt(1.0 - EccentricitySq * SinLat * SinLat);
	return FVector((N + HeightM) * CosLat * FMath::Cos(Lon), (N + HeightM) * CosLat * FMath::Sin(Lon), (N * (1.0 - EccentricitySq) + HeightM) * SinLat);
}

FGeoLatLon GeoEllipsoid::FromEcef(const FVector& P)
{
	const double Pxy = FMath::Sqrt(P.X * P.X + P.Y * P.Y);
	double Lat = FMath::Atan2(P.Z, Pxy * (1.0 - EccentricitySq));
	for (int32 I = 0; I < FromEcefIterations; ++I)
	{
		const double SinLat = FMath::Sin(Lat), CosLat = FMath::Cos(Lat);
		const double N = SemiMajorM / FMath::Sqrt(1.0 - EccentricitySq * SinLat * SinLat);
		const double H = FMath::Abs(CosLat) > NearPoleCosine ? Pxy / CosLat - N : FMath::Abs(P.Z) - SemiMinorM;
		Lat = FMath::Atan2(P.Z, Pxy * (1.0 - EccentricitySq * N / (N + H)));
	}
	return FGeoLatLon{FMath::RadiansToDegrees(Lat), FMath::RadiansToDegrees(FMath::Atan2(P.Y, P.X))};
}

void GeoEllipsoid::LocalFrame(double LatDeg, double LonDeg, FVector& OutUp, FVector& OutEast, FVector& OutNorth)
{
	const double Lat = FMath::DegreesToRadians(LatDeg), Lon = FMath::DegreesToRadians(LonDeg);
	OutUp = FVector(FMath::Cos(Lat) * FMath::Cos(Lon), FMath::Cos(Lat) * FMath::Sin(Lon), FMath::Sin(Lat));
	OutEast = FVector(-FMath::Sin(Lon), FMath::Cos(Lon), 0.0);
	OutNorth = FVector(-FMath::Sin(Lat) * FMath::Cos(Lon), -FMath::Sin(Lat) * FMath::Sin(Lon), FMath::Cos(Lat));
}

bool GeoEllipsoid::RayHit(const FVector& Origin, const FVector& Direction, FVector& OutEcef)
{
	// The ellipsoid scaled to the unit sphere.
	const FVector Os(Origin.X / SemiMajorM, Origin.Y / SemiMajorM, Origin.Z / SemiMinorM);
	const FVector Ds(Direction.X / SemiMajorM, Direction.Y / SemiMajorM, Direction.Z / SemiMinorM);
	const double A = FVector::DotProduct(Ds, Ds);
	const double B = 2.0 * FVector::DotProduct(Os, Ds);
	const double C = FVector::DotProduct(Os, Os) - 1.0;
	const double Disc = B * B - 4.0 * A * C;
	if (Disc < 0.0 || A <= 0.0)
	{
		return false;
	}
	const double T = (-B - FMath::Sqrt(Disc)) / (2.0 * A);
	if (T <= 0.0)
	{
		return false;
	}
	OutEcef = Origin + Direction * T;
	return true;
}

bool GeoEllipsoid::Faces(const FVector& P, const FVector& Eye)
{
	const FVector Normal(P.X / (SemiMajorM * SemiMajorM), P.Y / (SemiMajorM * SemiMajorM), P.Z / (SemiMinorM * SemiMinorM));
	return FVector::DotProduct(Eye - P, Normal) > 0.0;
}

void GeoEllipsoid::SizeOf(const FGeoBounds& Bounds, double AtLatitudeDeg, double& OutNorthSouthM, double& OutEastWestM)
{
	OutNorthSouthM = (Bounds.North - Bounds.South) * MetersPerDegree;
	OutEastWestM = (Bounds.East - Bounds.West) * MetersPerDegree * FMath::Cos(FMath::DegreesToRadians(AtLatitudeDeg));
}

double GeoEllipsoid::LongerSideOf(const FGeoBounds& Bounds)
{
	const double CosLat = FMath::Max(FMath::Cos(FMath::DegreesToRadians(Bounds.Center().Lat)), MinCosineForSize);
	return FMath::Max((Bounds.North - Bounds.South) * MetersPerDegree, (Bounds.East - Bounds.West) * MetersPerDegree * CosLat);
}

double GeoEllipsoid::WrapDegrees(double D)
{
	D = FMath::Fmod(D + 180.0, 360.0);
	return (D < 0.0 ? D + 360.0 : D) - 180.0;
}

FQuat4d GeoEllipsoid::Between(const FVector& From, const FVector& To)
{
	if (FVector::DotProduct(From, To) > SameDirectionDot)
	{
		return FQuat4d::Identity;
	}
	return FQuat4d::FindBetweenNormals(From, To);
}
