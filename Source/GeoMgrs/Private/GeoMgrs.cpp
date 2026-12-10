// GeographicLib first, before any Unreal header, so Unreal macros never touch its templates.
#include <GeographicLib/Geocentric.hpp>
#include <GeographicLib/LocalCartesian.hpp>
#include <GeographicLib/MGRS.hpp>
#include <GeographicLib/UTMUPS.hpp>

#include <cmath>
#include <string>

#include "GeoMgrs.h"
#include "GeoMgrsFix.h"
#include "GeoMgrsLibrary.h"
#include "Modules/ModuleManager.h"
#include "Serialization/Archive.h"

IMPLEMENT_MODULE(FDefaultModuleImpl, GeoMgrs);

namespace
{
	void SetError(FString* OutError, const char* What)
	{
		if (OutError)
		{
			*OutError = UTF8_TO_TCHAR(What);
		}
	}

	// Cesium for Unreal at the georeference origin: +X east, +Y south, +Z up, centimetres.
	constexpr double CmPerM = 100.0;
}

struct FGeoFrameImpl
{
	GeographicLib::LocalCartesian Local;

	explicit FGeoFrameImpl(const FGeoOrigin& O)
		: Local(O.LatitudeDeg, O.LongitudeDeg, O.HeightM, GeographicLib::Geocentric::WGS84())
	{
	}
};

FGeoFrame::FGeoFrame()
	: FGeoFrame(FGeoOrigin())
{
}

FGeoFrame::FGeoFrame(const FGeoOrigin& InOrigin)
	: Origin(InOrigin)
	, Impl(MakeShared<FGeoFrameImpl>(InOrigin))
{
}

FVector FGeoFrame::UnrealToLonLatHeight(const FVector& UnrealCm) const
{
	const double East = UnrealCm.X / CmPerM;
	const double North = -UnrealCm.Y / CmPerM;
	const double Up = UnrealCm.Z / CmPerM;
	double Lat = 0.0, Lon = 0.0, H = 0.0;
	Impl->Local.Reverse(East, North, Up, Lat, Lon, H);
	return FVector(Lon, Lat, H);
}

FVector FGeoFrame::LonLatHeightToUnreal(const FVector& LonLatHeight) const
{
	double East = 0.0, North = 0.0, Up = 0.0;
	Impl->Local.Forward(LonLatHeight.Y, LonLatHeight.X, LonLatHeight.Z, East, North, Up);
	return FVector(East * CmPerM, -North * CmPerM, Up * CmPerM);
}

bool GeoMgrs::GeodeticToUtm(double LatitudeDeg, double LongitudeDeg, FGeoUtm& Out, FString* OutError)
{
	try
	{
		int Zone = 0;
		bool bNorth = true;
		double X = 0.0, Y = 0.0, Gamma = 0.0, K = 1.0;
		GeographicLib::UTMUPS::Forward(LatitudeDeg, LongitudeDeg, Zone, bNorth, X, Y, Gamma, K);
		if (Zone == GeographicLib::UTMUPS::UPS)
		{
			SetError(OutError, "position is in a polar (UPS) region, not UTM");
			return false;
		}
		Out.Zone = Zone;
		Out.bNorth = bNorth;
		Out.EastingM = X;
		Out.NorthingM = Y;
		Out.ConvergenceDeg = Gamma;
		Out.Scale = K;
		return true;
	}
	catch (const std::exception& E)
	{
		SetError(OutError, E.what());
		return false;
	}
}

bool GeoMgrs::UtmToGeodetic(int32 Zone, bool bNorth, double EastingM, double NorthingM, double& OutLatitudeDeg, double& OutLongitudeDeg, FString* OutError)
{
	try
	{
		GeographicLib::UTMUPS::Reverse(Zone, bNorth, EastingM, NorthingM, OutLatitudeDeg, OutLongitudeDeg);
		return true;
	}
	catch (const std::exception& E)
	{
		SetError(OutError, E.what());
		return false;
	}
}

bool GeoMgrs::FormatMgrs(int32 Zone, bool bNorth, double EastingM, double NorthingM, int32 Digits, FString& Out, FString* OutError)
{
	if (Digits < 0 || Digits > 10 || (Digits % 2) != 0)
	{
		SetError(OutError, "digits must be 0, 2, 4, 6, 8 or 10");
		return false;
	}
	try
	{
		std::string Text;
		GeographicLib::MGRS::Forward(Zone, bNorth, EastingM, NorthingM, Digits / 2, Text);
		Out = UTF8_TO_TCHAR(Text.c_str());
		return true;
	}
	catch (const std::exception& E)
	{
		SetError(OutError, E.what());
		return false;
	}
}

bool GeoMgrs::ParseMgrs(const FString& Mgrs, int32& OutZone, bool& bOutNorth, double& OutEastingM, double& OutNorthingM, int32& OutDigits, FString* OutError)
{
	FString Compact = Mgrs.Replace(TEXT(" "), TEXT("")).ToUpper();
	try
	{
		int Zone = 0, Prec = 0;
		bool bNorth = true;
		double X = 0.0, Y = 0.0;
		GeographicLib::MGRS::Reverse(std::string(TCHAR_TO_UTF8(*Compact)), Zone, bNorth, X, Y, Prec, true);
		if (Zone == GeographicLib::UTMUPS::UPS || Zone == GeographicLib::UTMUPS::INVALID)
		{
			SetError(OutError, "not a UTM MGRS reference");
			return false;
		}
		OutZone = Zone;
		bOutNorth = bNorth;
		OutEastingM = X;
		OutNorthingM = Y;
		OutDigits = Prec * 2;
		return true;
	}
	catch (const std::exception& E)
	{
		SetError(OutError, E.what());
		return false;
	}
}

FString GeoMgrs::SpaceOut(const FString& Mgrs)
{
	// Zone digits, band letter, two square letters, then easting and northing halves.
	int32 I = 0;
	while (I < Mgrs.Len() && FChar::IsDigit(Mgrs[I]))
	{
		++I;
	}
	if (I == 0 || Mgrs.Len() < I + 3)
	{
		return Mgrs;
	}
	const FString Gzd = Mgrs.Left(I + 1);
	const FString Square = Mgrs.Mid(I + 1, 2);
	const FString Numbers = Mgrs.Mid(I + 3);
	if (Numbers.IsEmpty())
	{
		return Gzd + TEXT(" ") + Square;
	}
	const int32 Half = Numbers.Len() / 2;
	return FString::Printf(TEXT("%s %s %s %s"), *Gzd, *Square, *Numbers.Left(Half), *Numbers.Mid(Half));
}

// ---------------------------------------------------------------------------------------------
// FGeoMgrsFix

FString FGeoMgrsFix::ToMgrsString(int32 Digits) const
{
	if (!bValid)
	{
		return FString();
	}
	// +0.5 m puts the point inside the 1 m square, so truncation can never fall into a neighbour.
	FString Text;
	if (!GeoMgrs::FormatMgrs(Zone, bNorth, EastingM + 0.5, NorthingM + 0.5, Digits, Text))
	{
		return FString();
	}
	return Text;
}

FString FGeoMgrsFix::ToDisplayString(int32 Digits) const
{
	return GeoMgrs::SpaceOut(ToMgrsString(Digits));
}

namespace
{
	void SerializeUnsigned(FArchive& Ar, uint32& Value, int32 Bits)
	{
		uint32 Packed = Ar.IsLoading() ? 0u : (Value & ((Bits >= 32) ? 0xFFFFFFFFu : ((1u << Bits) - 1u)));
		Ar.SerializeBits(&Packed, Bits);
		Value = Packed;
	}
}

bool FGeoMgrsFix::NetSerialize(FArchive& Ar, UPackageMap* Map, bool& bOutSuccess)
{
	// 1 + 6 + 1 + 20 + 24 + 16 + 32 = 100 bits.
	uint32 Valid = bValid ? 1u : 0u;
	SerializeUnsigned(Ar, Valid, 1);
	bValid = Valid != 0;
	if (bValid)
	{
		uint32 Z = Zone;
		uint32 N = bNorth ? 1u : 0u;
		uint32 E = static_cast<uint32>(FMath::Clamp(EastingM, 0, (1 << 20) - 1));
		uint32 No = static_cast<uint32>(FMath::Clamp(NorthingM, 0, (1 << 24) - 1));
		uint32 El = static_cast<uint32>(static_cast<uint16>(static_cast<int16>(FMath::Clamp(ElevationDm, -32768, 32767))));
		uint32 T = static_cast<uint32>(ServerTimeMs);
		SerializeUnsigned(Ar, Z, 6);
		SerializeUnsigned(Ar, N, 1);
		SerializeUnsigned(Ar, E, 20);
		SerializeUnsigned(Ar, No, 24);
		SerializeUnsigned(Ar, El, 16);
		SerializeUnsigned(Ar, T, 32);
		if (Ar.IsLoading())
		{
			Zone = static_cast<uint8>(Z);
			bNorth = N != 0;
			EastingM = static_cast<int32>(E);
			NorthingM = static_cast<int32>(No);
			ElevationDm = static_cast<int16>(static_cast<uint16>(El));
			ServerTimeMs = static_cast<int32>(T);
		}
	}
	else if (Ar.IsLoading())
	{
		*this = FGeoMgrsFix();
	}
	bOutSuccess = !Ar.IsError();
	return true;
}

bool FGeoMgrsFix::Make(const FGeoFrame& Frame, const FVector& UnrealCm, double GeoidUndulationM, int32 InServerTimeMs, FGeoMgrsFix& Out, FString* OutError)
{
	Out = FGeoMgrsFix();
	const FVector Llh = Frame.UnrealToLonLatHeight(UnrealCm);
	FGeoUtm Utm;
	if (!GeoMgrs::GeodeticToUtm(Llh.Y, Llh.X, Utm, OutError))
	{
		return false;
	}
	Out.bValid = true;
	Out.Zone = static_cast<uint8>(Utm.Zone);
	Out.bNorth = Utm.bNorth;
	Out.EastingM = static_cast<int32>(FMath::FloorToDouble(Utm.EastingM));
	Out.NorthingM = static_cast<int32>(FMath::FloorToDouble(Utm.NorthingM));
	Out.ElevationDm = FMath::Clamp(static_cast<int32>(FMath::RoundToDouble((Llh.Z - GeoidUndulationM) * FGeoMgrsFix::ElevationUnitsPerMetre)), -32768, 32767);
	Out.ServerTimeMs = InServerTimeMs;
	return true;
}

// ---------------------------------------------------------------------------------------------
// UGeoMgrsLibrary

FVector UGeoMgrsLibrary::UnrealToLonLatHeight(FVector UnrealCm, double OriginLatitude, double OriginLongitude, double OriginHeight)
{
	return FGeoFrame(FGeoOrigin{OriginLatitude, OriginLongitude, OriginHeight}).UnrealToLonLatHeight(UnrealCm);
}

FVector UGeoMgrsLibrary::LonLatHeightToUnreal(FVector LonLatHeight, double OriginLatitude, double OriginLongitude, double OriginHeight)
{
	return FGeoFrame(FGeoOrigin{OriginLatitude, OriginLongitude, OriginHeight}).LonLatHeightToUnreal(LonLatHeight);
}

FString UGeoMgrsLibrary::LonLatToMgrs(double Longitude, double Latitude, int32 Digits)
{
	FGeoUtm Utm;
	FString Text;
	if (!GeoMgrs::GeodeticToUtm(Latitude, Longitude, Utm) || !GeoMgrs::FormatMgrs(Utm.Zone, Utm.bNorth, Utm.EastingM, Utm.NorthingM, Digits, Text))
	{
		return FString();
	}
	return Text;
}

bool UGeoMgrsLibrary::LonLatToUtm(double Longitude, double Latitude, int32& Zone, double& Easting, double& Northing, double& ConvergenceDeg)
{
	FGeoUtm Utm;
	if (!GeoMgrs::GeodeticToUtm(Latitude, Longitude, Utm))
	{
		return false;
	}
	Zone = Utm.Zone;
	Easting = Utm.EastingM;
	Northing = Utm.NorthingM;
	ConvergenceDeg = Utm.ConvergenceDeg;
	return true;
}

bool UGeoMgrsLibrary::MgrsToLonLat(const FString& Mgrs, double& Longitude, double& Latitude)
{
	int32 Zone = 0, Digits = 0;
	bool bNorth = true;
	double E = 0.0, N = 0.0;
	return GeoMgrs::ParseMgrs(Mgrs, Zone, bNorth, E, N, Digits) && GeoMgrs::UtmToGeodetic(Zone, bNorth, E, N, Latitude, Longitude);
}
