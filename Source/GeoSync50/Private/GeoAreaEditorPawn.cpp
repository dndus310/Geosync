#include "GeoAreaEditorPawn.h"

#include "Camera/CameraComponent.h"
#include "CesiumGeoreference.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/DirectionalLight.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"

namespace
{
	// WGS84
	constexpr double WgsA = 6378137.0;
	constexpr double WgsB = 6356752.314245179;
	constexpr double WgsE2 = 1.0 - (WgsB * WgsB) / (WgsA * WgsA);

	FVector ToEcef(double LatDeg, double LonDeg, double HeightM)
	{
		const double Lat = FMath::DegreesToRadians(LatDeg), Lon = FMath::DegreesToRadians(LonDeg);
		const double SinLat = FMath::Sin(Lat), CosLat = FMath::Cos(Lat);
		const double N = WgsA / FMath::Sqrt(1.0 - WgsE2 * SinLat * SinLat);
		return FVector((N + HeightM) * CosLat * FMath::Cos(Lon), (N + HeightM) * CosLat * FMath::Sin(Lon), (N * (1.0 - WgsE2) + HeightM) * SinLat);
	}

	/** Geodetic latitude and longitude of the ellipsoid point under an ECEF position (Bowring, a few iterations). */
	void FromEcef(const FVector& P, double& OutLatDeg, double& OutLonDeg)
	{
		const double Pxy = FMath::Sqrt(P.X * P.X + P.Y * P.Y);
		double Lat = FMath::Atan2(P.Z, Pxy * (1.0 - WgsE2));
		for (int32 I = 0; I < 4; ++I)
		{
			const double SinLat = FMath::Sin(Lat), CosLat = FMath::Cos(Lat);
			const double N = WgsA / FMath::Sqrt(1.0 - WgsE2 * SinLat * SinLat);
			const double H = FMath::Abs(CosLat) > 1e-9 ? Pxy / CosLat - N : FMath::Abs(P.Z) - WgsB;
			Lat = FMath::Atan2(P.Z, Pxy * (1.0 - WgsE2 * N / (N + H)));
		}
		OutLatDeg = FMath::RadiansToDegrees(Lat);
		OutLonDeg = FMath::RadiansToDegrees(FMath::Atan2(P.Y, P.X));
	}

	/** Local frame on the ellipsoid: geodetic up, east, north. */
	void LocalFrame(double LatDeg, double LonDeg, FVector& Up, FVector& East, FVector& North)
	{
		const double Lat = FMath::DegreesToRadians(LatDeg), Lon = FMath::DegreesToRadians(LonDeg);
		Up = FVector(FMath::Cos(Lat) * FMath::Cos(Lon), FMath::Cos(Lat) * FMath::Sin(Lon), FMath::Sin(Lat));
		East = FVector(-FMath::Sin(Lon), FMath::Cos(Lon), 0.0);
		North = FVector(-FMath::Sin(Lat) * FMath::Cos(Lon), -FMath::Sin(Lat) * FMath::Sin(Lon), FMath::Cos(Lat));
	}

	double WrapDegrees(double D)
	{
		D = FMath::Fmod(D + 180.0, 360.0);
		return (D < 0.0 ? D + 360.0 : D) - 180.0;
	}

	/** Rotation taking unit vector From onto unit vector To; identity when they are (nearly) the same. */
	FQuat4d Between(const FVector& From, const FVector& To)
	{
		if (FVector::DotProduct(From, To) > 1.0 - 1e-15)
		{
			return FQuat4d::Identity;
		}
		return FQuat4d::FindBetweenNormals(From, To);
	}

	constexpr double MaxLatitude = 89.5;
	constexpr double SpinDamping = 2.5;      // 1/s: a flick slows down over about a second
	constexpr double ZoomEase = 9.0;         // 1/s: the range reaches the wheel's goal in about 0.3 s
	constexpr double OrientationEase = 8.0;  // 1/s: back to north and straight down
}

AGeoAreaEditorPawn::AGeoAreaEditorPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetFieldOfView(60.f);
	// Fixed exposure: auto exposure brightened the sunlit globe against black space until the colours washed out.
	FPostProcessSettings& PP = Camera->PostProcessSettings;
	PP.bOverride_AutoExposureMethod = true;
	PP.AutoExposureMethod = AEM_Manual;
	PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PP.AutoExposureApplyPhysicalCameraExposure = false;
	PP.bOverride_AutoExposureBias = true;
	PP.AutoExposureBias = ExposureBias;
	RootComponent = Camera;
}

void AGeoAreaEditorPawn::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<ACesiumGeoreference> It(GetWorld()); It; ++It)
	{
		Georeference = *It;
		break;
	}
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		Sun = *It;  // follows the camera: the part of the globe in view is always lit (no night side)
		break;
	}
	// Less haze than the default atmosphere, so the ground keeps its colours from space (like Google Earth).
	const TCHAR* Cmd = FCommandLine::Get();
	float Haze = 0.15f, Bias = ExposureBias;
	FParse::Value(Cmd, TEXT("-geoareahaze="), Haze);
	if (FParse::Value(Cmd, TEXT("-geoareaev="), Bias))
	{
		Camera->PostProcessSettings.AutoExposureBias = Bias;
	}
	for (TObjectIterator<USkyAtmosphereComponent> It; It; ++It)
	{
		if (It->GetWorld() == GetWorld() && Haze != 1.f)
		{
			It->SetAerialPespectiveViewDistanceScale(Haze);
		}
	}
	GoalRange = Range;
	ApplyView();
}

double AGeoAreaEditorPawn::MaxTiltFor(double InRange) const
{
	// Like Google Earth: no tilt with the whole globe in view, up to 70 degrees close to the ground.
	constexpr double Near = 50000.0, Far = 3000000.0, MaxTilt = 70.0;
	if (InRange <= Near)
	{
		return MaxTilt;
	}
	if (InRange >= Far)
	{
		return 0.0;
	}
	return MaxTilt * (FMath::Loge(Far) - FMath::Loge(InRange)) / (FMath::Loge(Far) - FMath::Loge(Near));
}

bool AGeoAreaEditorPawn::IsMoving() const
{
	return IsFlying() || bGrabbing || !SpinVelocity.IsNearlyZero(1e-6) || !FMath::IsNearlyEqual(Range, GoalRange, Range * 1e-4) || bEaseOrientation;
}

void AGeoAreaEditorPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	const double Dt = FMath::Min(double(DeltaSeconds), 0.1);

	if (IsFlying())
	{
		FlyTime = FMath::Min(FlyTime + DeltaSeconds, FlyDuration);
		const double S = FMath::InterpEaseInOut(0.0, 1.0, double(FlyTime / FlyDuration), 2.0);
		const FQuat4d Whole = Between(FlyFromDir, FlyToDir);
		const FVector Dir = FQuat4d::Slerp(FQuat4d::Identity, Whole, S).RotateVector(FlyFromDir);
		FromEcef(Dir * WgsA, Latitude, Longitude);
		// Range on a curve in log space: rises towards the peak on long flights, never crawls near the ground.
		const double L0 = FMath::Loge(FlyRange[0]), L1 = FMath::Loge(FlyRange[1]), L2 = FMath::Loge(FlyRange[2]);
		Range = FMath::Exp((1.0 - S) * (1.0 - S) * L0 + 2.0 * S * (1.0 - S) * L1 + S * S * L2);
		Heading = WrapDegrees(FlyHeading[0] + WrapDegrees(FlyHeading[1] - FlyHeading[0]) * S);
		Tilt = FMath::Lerp(FlyTilt[0], FlyTilt[1], S);
		if (FlyTime >= FlyDuration)
		{
			// Land exactly: the slerp runs on directions from the earth's centre, which are not geodetic.
			Range = FlyRange[2];
			Latitude = FlyGoal[0];
			Longitude = FlyGoal[1];
		}
		GoalRange = Range;
	}
	else
	{
		if (!bGrabbing && !SpinVelocity.IsNearlyZero(1e-6))
		{
			const double Rate = SpinVelocity.Size();
			RotateRig(FQuat4d(SpinVelocity / Rate, Rate * Dt));
			SpinVelocity *= FMath::Exp(-SpinDamping * Dt);
			if (SpinVelocity.Size() < 2e-4)
			{
				SpinVelocity = FVector::ZeroVector;
			}
		}
		if (!FMath::IsNearlyEqual(Range, GoalRange, Range * 1e-4))
		{
			const double K = 1.0 - FMath::Exp(-ZoomEase * Dt);
			Range = FMath::Exp(FMath::Lerp(FMath::Loge(Range), FMath::Loge(GoalRange), K));
			Tilt = FMath::Min(Tilt, MaxTiltFor(Range));
			FVector Hit;
			if (bZoomAnchored && HitAtPixel(ZoomAnchorPx, Hit))
			{
				// The point under the cursor stays under the cursor.
				RotateRig(Between(Hit.GetSafeNormal(), ZoomAnchorDir));
			}
		}
		else
		{
			Range = GoalRange;
			bZoomAnchored = false;
		}
		if (bEaseOrientation)
		{
			const double K = 1.0 - FMath::Exp(-OrientationEase * Dt);
			const double DH = WrapDegrees(GoalHeading - Heading);
			Heading = WrapDegrees(Heading + DH * K);
			Tilt = FMath::Lerp(Tilt, GoalTilt, K);
			if (FMath::Abs(DH) < 0.05 && FMath::Abs(Tilt - GoalTilt) < 0.05)
			{
				Heading = GoalHeading;
				Tilt = GoalTilt;
				bEaseOrientation = false;
			}
		}
	}
	Tilt = FMath::Clamp(Tilt, 0.0, MaxTiltFor(Range));
	ApplyView();
}

AGeoAreaEditorPawn::FView AGeoAreaEditorPawn::ComputeView() const
{
	FVector Up, East, North;
	LocalFrame(Latitude, Longitude, Up, East, North);
	const double H = FMath::DegreesToRadians(Heading), T = FMath::DegreesToRadians(Tilt);
	const FVector Ahead = North * FMath::Cos(H) + East * FMath::Sin(H);  // screen up when looking straight down
	const FVector ToEye = Up * FMath::Cos(T) - Ahead * FMath::Sin(T);
	FView V;
	V.Eye = ToEcef(Latitude, Longitude, 0.0) + ToEye * Range;
	V.Forward = -ToEye;
	V.Up = Ahead * FMath::Cos(T) + Up * FMath::Sin(T);
	V.Right = FVector::CrossProduct(V.Forward, V.Up);  // ECEF is right-handed: looking down with north up, east is right
	return V;
}

void AGeoAreaEditorPawn::ApplyView()
{
	if (!Georeference)
	{
		return;
	}
	const FView V = ComputeView();
	const FVector Eye = Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(V.Eye);
	const FVector Forward = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(V.Forward).GetSafeNormal();
	const FVector Up = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(V.Up).GetSafeNormal();
	SetActorLocationAndRotation(Eye, FRotationMatrix::MakeFromXZ(Forward, Up).Rotator());
	if (Sun)
	{
		// Light from over the viewer's shoulder (tilted 25 degrees towards the top of the screen).
		Sun->SetActorRotation((Forward - Up * 0.47).GetSafeNormal().Rotation());
	}
}

FVector2D AGeoAreaEditorPawn::ViewportSize() const
{
	int32 W = 0, H = 0;
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->GetViewportSize(W, H);
	}
	return FVector2D(W, H);
}

FVector AGeoAreaEditorPawn::PixelRay(const FView& V, const FVector2D& Px) const
{
	const FVector2D Size = ViewportSize();
	if (Size.X < 2.0 || Size.Y < 2.0)
	{
		return V.Forward;
	}
	// The engine keeps the horizontal field of view and scales the vertical one with the aspect ratio.
	const double TanX = FMath::Tan(FMath::DegreesToRadians(Camera->FieldOfView * 0.5));
	const double X = (2.0 * Px.X / Size.X - 1.0) * TanX;
	const double Y = (1.0 - 2.0 * Px.Y / Size.Y) * TanX * Size.Y / Size.X;
	return (V.Forward + V.Right * X + V.Up * Y).GetSafeNormal();
}

bool AGeoAreaEditorPawn::HitAtPixel(const FVector2D& Px, FVector& OutEcef) const
{
	const FView V = ComputeView();
	const FVector D = PixelRay(V, Px);
	// Ray against the ellipsoid scaled to the unit sphere.
	const FVector Os(V.Eye.X / WgsA, V.Eye.Y / WgsA, V.Eye.Z / WgsB);
	const FVector Ds(D.X / WgsA, D.Y / WgsA, D.Z / WgsB);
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
	OutEcef = V.Eye + D * T;
	return true;
}

void AGeoAreaEditorPawn::RotateRig(const FQuat4d& Rotation)
{
	FVector Up, East, North;
	LocalFrame(Latitude, Longitude, Up, East, North);
	const double H = FMath::DegreesToRadians(Heading);
	const FVector Ahead = Rotation.RotateVector(North * FMath::Cos(H) + East * FMath::Sin(H));
	FromEcef(Rotation.RotateVector(ToEcef(Latitude, Longitude, 0.0)), Latitude, Longitude);
	Latitude = FMath::Clamp(Latitude, -MaxLatitude, MaxLatitude);
	// Keep the view turned the same way: the rotated "ahead" measured against the new point's north.
	LocalFrame(Latitude, Longitude, Up, East, North);
	Heading = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Ahead, East), FVector::DotProduct(Ahead, North)));
}

void AGeoAreaEditorPawn::StopMotion()
{
	SpinVelocity = FVector::ZeroVector;
	FlyTime = FlyDuration = 0.f;
	GoalRange = Range;
	bZoomAnchored = false;
	bEaseOrientation = false;
}

void AGeoAreaEditorPawn::BeginGrab(const FVector2D& Px)
{
	StopMotion();
	FVector Hit;
	bGrabSky = !HitAtPixel(Px, Hit);
	GrabDir = bGrabSky ? FVector::ZeroVector : Hit.GetSafeNormal();
	bGrabbing = true;
	LastGrabPx = Px;
	LastGrabTime = FPlatformTime::Seconds();
}

void AGeoAreaEditorPawn::DragGrab(const FVector2D& Px)
{
	if (!bGrabbing || Px.Equals(LastGrabPx))
	{
		return;
	}
	const double Now = FPlatformTime::Seconds();
	const double Dt = FMath::Max(Now - LastGrabTime, 1e-3);
	FQuat4d Q = FQuat4d::Identity;
	FVector Hit;
	if (!bGrabSky && HitAtPixel(Px, Hit))
	{
		// Turn the camera rig so that the grabbed ground point is under the cursor again.
		Q = Between(Hit.GetSafeNormal(), GrabDir);
	}
	else
	{
		// Off the globe: turn by pixels, about as fast as the ground moves at the screen centre.
		const FView V = ComputeView();
		const FVector2D Size = ViewportSize();
		const double RadPerPx = FMath::Min(FMath::DegreesToRadians(Camera->FieldOfView) / FMath::Max(Size.X, 1.0) * Range / WgsA, 0.01);
		const FVector2D D = Px - LastGrabPx;
		Q = FQuat4d(V.Up, -D.X * RadPerPx) * FQuat4d(V.Right, -D.Y * RadPerPx);
	}
	RotateRig(Q);
	FVector Axis;
	double Angle = 0.0;
	Q.ToAxisAndAngle(Axis, Angle);
	// Velocity of the last few moves, for the flick at release.
	SpinVelocity = FMath::Lerp(SpinVelocity, Axis * (Angle / Dt), 0.5);
	LastGrabPx = Px;
	LastGrabTime = Now;
}

void AGeoAreaEditorPawn::EndGrab()
{
	if (!bGrabbing)
	{
		return;
	}
	bGrabbing = false;
	if (FPlatformTime::Seconds() - LastGrabTime > 0.08)
	{
		SpinVelocity = FVector::ZeroVector;  // the mouse stopped before the button came up: no flick
	}
	const double MaxSpin = 2.0;  // rad/s
	if (SpinVelocity.Size() > MaxSpin)
	{
		SpinVelocity = SpinVelocity.GetSafeNormal() * MaxSpin;
	}
}

void AGeoAreaEditorPawn::ZoomAt(const FVector2D& Px, float WheelSteps)
{
	FlyTime = FlyDuration = 0.f;
	SpinVelocity = FVector::ZeroVector;
	GoalRange = FMath::Clamp(GoalRange * FMath::Pow(0.75, double(WheelSteps)), MinRangeM, MaxRangeM);
	FVector Hit;
	bZoomAnchored = HitAtPixel(Px, Hit);
	if (bZoomAnchored)
	{
		ZoomAnchorPx = Px;
		ZoomAnchorDir = Hit.GetSafeNormal();
	}
}

void AGeoAreaEditorPawn::TurnByPixels(const FVector2D& DeltaPx)
{
	FlyTime = FlyDuration = 0.f;
	SpinVelocity = FVector::ZeroVector;
	bEaseOrientation = false;
	Heading = WrapDegrees(Heading - DeltaPx.X * 0.3);
	Tilt = FMath::Clamp(Tilt - DeltaPx.Y * 0.25, 0.0, MaxTiltFor(Range));
}

void AGeoAreaEditorPawn::ResetNorth(bool bUntilt)
{
	FlyTime = FlyDuration = 0.f;
	bEaseOrientation = true;
	GoalHeading = 0.0;
	GoalTilt = bUntilt ? 0.0 : Tilt;
}

void AGeoAreaEditorPawn::ShowWholeGlobe()
{
	FlyTo(Latitude, Longitude, GlobeRangeM, 1.2f);
}

void AGeoAreaEditorPawn::FlyTo(double InLatitude, double InLongitude, double InAltitudeM, float Seconds)
{
	StopMotion();
	FlyFromDir = ToEcef(Latitude, Longitude, 0.0).GetSafeNormal();
	FlyGoal[0] = FMath::Clamp(InLatitude, -MaxLatitude, MaxLatitude);
	FlyGoal[1] = WrapDegrees(InLongitude);
	FlyToDir = ToEcef(FlyGoal[0], FlyGoal[1], 0.0).GetSafeNormal();
	const double AngleRad = FMath::Acos(FMath::Clamp(FVector::DotProduct(FlyFromDir, FlyToDir), -1.0, 1.0));
	FlyRange[0] = Range;
	FlyRange[2] = FMath::Clamp(InAltitudeM, MinRangeM, MaxRangeM);
	// Rise on long flights so the way there is visible (never above the whole-globe view): the curve in Tick passes
	// halfway through the peak. Short flights go straight in log space.
	const double Peak = FMath::Min(AngleRad * WgsA * 1.2, GlobeRangeM);
	const double MidLog = 0.5 * (FMath::Loge(FlyRange[0]) + FMath::Loge(FlyRange[2]));
	FlyRange[1] = Peak > FMath::Max(FlyRange[0], FlyRange[2]) ? FMath::Exp(2.0 * FMath::Loge(Peak) - MidLog) : FMath::Exp(MidLog);
	FlyHeading[0] = Heading;
	FlyHeading[1] = 0.0;
	FlyTilt[0] = Tilt;
	FlyTilt[1] = 0.0;
	FlyDuration = Seconds > 0.f ? Seconds
		: float(FMath::Clamp(1.0 + AngleRad * 0.8 + FMath::Abs(FMath::Loge(FlyRange[2] / FlyRange[0])) * 0.08, 1.0, 3.0));
	FlyTime = 0.f;
}
