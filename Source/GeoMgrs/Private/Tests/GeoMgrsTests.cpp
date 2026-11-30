#include "CoreMinimal.h"
#include "GeoMgrs.h"
#include "GeoMgrsFix.h"
#include "Misc/AutomationTest.h"
#include "Serialization/BitReader.h"
#include "Serialization/BitWriter.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	struct FGeoMgrsVector
	{
		const TCHAR* Name;
		double Lat;
		double Lon;
		int32 Zone;
		double Easting;
		double Northing;
		const TCHAR* Mgrs10;
		bool bMgrsSafe;
	};

	struct FGeoFrameVector
	{
		double X, Y, Z;
		double Lon, Lat, H;
	};

#include "GeoMgrsVectors.inl"

	// Snyder's series (the reference) and GeographicLib's Krueger series agree to a few mm in Korea.
	constexpr double UtmToleranceM = 0.01;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGeoMgrsUtmVectorsTest, "GeoSync50.Mgrs.UtmAndMgrsMatchReference",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter)
bool FGeoMgrsUtmVectorsTest::RunTest(const FString& Parameters)
{
	double MaxErr = 0.0;
	int32 Compared = 0;
	for (const FGeoMgrsVector& V : GMgrsVectors)
	{
		FGeoUtm Utm;
		FString Error;
		if (!TestTrue(FString::Printf(TEXT("%s converts"), V.Name), GeoMgrs::GeodeticToUtm(V.Lat, V.Lon, Utm, &Error)))
		{
			AddError(Error);
			continue;
		}
		TestEqual(FString::Printf(TEXT("%s zone"), V.Name), Utm.Zone, V.Zone);
		const double Err = FMath::Max(FMath::Abs(Utm.EastingM - V.Easting), FMath::Abs(Utm.NorthingM - V.Northing));
		MaxErr = FMath::Max(MaxErr, Err);
		TestTrue(FString::Printf(TEXT("%s UTM within %.3f m (got %.4f)"), V.Name, UtmToleranceM, Err), Err <= UtmToleranceM);

		FString Text;
		TestTrue(TEXT("format"), GeoMgrs::FormatMgrs(Utm.Zone, Utm.bNorth, Utm.EastingM, Utm.NorthingM, 10, Text));
		if (V.bMgrsSafe)
		{
			TestEqual(FString::Printf(TEXT("%s MGRS"), V.Name), Text, FString(V.Mgrs10));
			++Compared;
		}
		else
		{
			// Near a square edge only the grid zone and 100 km square must agree.
			TestEqual(FString::Printf(TEXT("%s MGRS square"), V.Name), Text.Left(5), FString(V.Mgrs10).Left(5));
		}
	}
	AddInfo(FString::Printf(TEXT("max UTM difference vs reference: %.4f m; full MGRS compared: %d"), MaxErr, Compared));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGeoMgrsRoundTripTest, "GeoSync50.Mgrs.RoundTripAndTruncation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter)
bool FGeoMgrsRoundTripTest::RunTest(const FString& Parameters)
{
	// Text -> centre of square -> text is stable.
	for (const FGeoMgrsVector& V : GMgrsVectors)
	{
		int32 Zone = 0, Digits = 0;
		bool bNorth = true;
		double E = 0.0, N = 0.0;
		if (!TestTrue(TEXT("parse"), GeoMgrs::ParseMgrs(V.Mgrs10, Zone, bNorth, E, N, Digits)))
		{
			continue;
		}
		TestEqual(TEXT("digits"), Digits, 10);
		FString Again;
		GeoMgrs::FormatMgrs(Zone, bNorth, E, N, 10, Again);
		TestEqual(FString::Printf(TEXT("%s round trip"), V.Name), Again, FString(V.Mgrs10));
	}

	// Truncation, never rounding: 321424.99 m must stay ...21424.
	FString Text;
	GeoMgrs::FormatMgrs(52, true, 321424.99, 4159640.99, 10, Text);
	TestEqual(TEXT("truncates"), Text, FString(TEXT("52SCG2142459640")));
	GeoMgrs::FormatMgrs(52, true, 321424.99, 4159640.99, 8, Text);
	TestEqual(TEXT("truncates at 10 m"), Text, FString(TEXT("52SCG21425964")));

	// Spaces and lower case are accepted.
	int32 Zone = 0, Digits = 0;
	bool bNorth = true;
	double E = 0.0, N = 0.0;
	TestTrue(TEXT("spaced lower-case parse"), GeoMgrs::ParseMgrs(TEXT("52s cg 21424 59640"), Zone, bNorth, E, N, Digits));
	TestEqual(TEXT("centre easting"), E, 321424.5);
	TestEqual(TEXT("display"), GeoMgrs::SpaceOut(TEXT("52SCG2142459640")), FString(TEXT("52S CG 21424 59640")));

	// Garbage is refused, not thrown.
	FString Error;
	TestFalse(TEXT("garbage refused"), GeoMgrs::ParseMgrs(TEXT("hello"), Zone, bNorth, E, N, Digits, &Error));
	TestFalse(TEXT("error text"), Error.IsEmpty());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGeoFrameVectorsTest, "GeoSync50.Frame.UnrealToGeodeticMatchesReference",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter)
bool FGeoFrameVectorsTest::RunTest(const FString& Parameters)
{
	const FGeoFrame Frame(FGeoOrigin{37.5665, 126.9780, 0.0});
	for (const FGeoFrameVector& V : GFrameVectors)
	{
		const FVector Ue(V.X, V.Y, V.Z);
		const FVector Llh = Frame.UnrealToLonLatHeight(Ue);
		// 1e-9 deg is about 0.1 mm.
		TestTrue(FString::Printf(TEXT("lon at %s"), *Ue.ToString()), FMath::Abs(Llh.X - V.Lon) < 1e-9);
		TestTrue(FString::Printf(TEXT("lat at %s"), *Ue.ToString()), FMath::Abs(Llh.Y - V.Lat) < 1e-9);
		TestTrue(FString::Printf(TEXT("h at %s"), *Ue.ToString()), FMath::Abs(Llh.Z - V.H) < 1e-4);

		const FVector Back = Frame.LonLatHeightToUnreal(Llh);
		TestTrue(FString::Printf(TEXT("round trip at %s (%.6f cm)"), *Ue.ToString(), (Back - Ue).Size()), (Back - Ue).Size() < 0.01);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FGeoMgrsFixTest, "GeoSync50.Fix.MakeAndNetSerialize",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ServerContext | EAutomationTestFlags::EngineFilter)
bool FGeoMgrsFixTest::RunTest(const FString& Parameters)
{
	const FGeoFrame Frame(FGeoOrigin{37.5665, 126.9780, 0.0});

	// Origin: Seoul City Hall, reference 52SCG2142459640.
	FGeoMgrsFix Fix;
	TestTrue(TEXT("make"), FGeoMgrsFix::Make(Frame, FVector::ZeroVector, 0.0, 1234, Fix));
	TestEqual(TEXT("origin MGRS"), Fix.ToMgrsString(10), FString(TEXT("52SCG2142459640")));
	TestEqual(TEXT("display"), Fix.ToDisplayString(10), FString(TEXT("52S CG 21424 59640")));

	// Geoid: H = h - N, 0.1 m units.
	FGeoMgrsFix WithGeoid;
	FGeoMgrsFix::Make(Frame, FVector(0, 0, 5000.0), 23.4, 0, WithGeoid);
	// 50 m above the origin's ellipsoid point, N = 23.4 m -> H = 26.6 m.
	TestEqual(TEXT("elevation dm"), WithGeoid.ElevationDm, 266);

	// Wire format: 100 bits, lossless.
	FBitWriter Writer(0, true);
	bool bOk = false;
	Fix.ElevationDm = -1234;
	Fix.NetSerialize(Writer, nullptr, bOk);
	TestTrue(TEXT("write ok"), bOk);
	TestEqual(TEXT("bits"), static_cast<int32>(Writer.GetNumBits()), 100);
	FBitReader Reader(Writer.GetData(), Writer.GetNumBits());
	FGeoMgrsFix Read;
	Read.NetSerialize(Reader, nullptr, bOk);
	TestTrue(TEXT("read ok"), bOk && !Reader.IsError());
	TestTrue(TEXT("lossless"), Read == Fix);
	TestEqual(TEXT("same text after the wire"), Read.ToMgrsString(10), Fix.ToMgrsString(10));

	// An invalid fix costs one bit.
	FBitWriter Small(0, true);
	FGeoMgrsFix Empty;
	Empty.NetSerialize(Small, nullptr, bOk);
	TestEqual(TEXT("invalid is 1 bit"), static_cast<int32>(Small.GetNumBits()), 1);
	return true;
}

#endif
