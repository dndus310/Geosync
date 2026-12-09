#include "GeoGlobeCameraRig.h"

namespace
{
	constexpr double StillSpin = 1e-6;            // rad/s below which the globe counts as not spinning
	constexpr double RangeReachedFraction = 1e-4; // the zoom has arrived within this fraction of the range
	constexpr double MinDragSeconds = 1e-3;
	constexpr double FlickBlend = 0.5;            // how much the latest move counts in the flick velocity
	constexpr double FlightEaseExponent = 2.0;
	constexpr double MinViewportPx = 2.0;
}

FGeoGlobeCameraRig::FGeoGlobeCameraRig(const FGeoGlobeCameraTuning& InTuning)
	: Tuning(InTuning)
	, FovDeg(InTuning.FieldOfViewDeg)
	, Target{InTuning.StartLatitude, InTuning.StartLongitude}
	, Range(InTuning.GlobeRangeM)
	, GoalRange(InTuning.GlobeRangeM)
{
}

void FGeoGlobeCameraRig::SetViewport(const FVector2D& SizePx, double HorizontalFovDeg)
{
	ViewportPx = SizePx;
	FovDeg = HorizontalFovDeg;
}

double FGeoGlobeCameraRig::MaxTiltFor(double InRange) const
{
	if (InRange <= Tuning.FullTiltBelowM)
	{
		return Tuning.MaxTilt;
	}
	if (InRange >= Tuning.NoTiltAboveM)
	{
		return 0.0;
	}
	const double Far = FMath::Loge(Tuning.NoTiltAboveM), Near = FMath::Loge(Tuning.FullTiltBelowM);
	return Tuning.MaxTilt * (Far - FMath::Loge(InRange)) / (Far - Near);
}

bool FGeoGlobeCameraRig::IsMoving() const
{
	return IsFlying() || bGrabbing || !SpinVelocity.IsNearlyZero(StillSpin)
		|| !FMath::IsNearlyEqual(Range, GoalRange, Range * RangeReachedFraction) || bEaseOrientation;
}

void FGeoGlobeCameraRig::Tick(double DeltaSeconds)
{
	if (IsFlying())
	{
		TickFlight(DeltaSeconds);
	}
	else
	{
		const double Dt = FMath::Min(DeltaSeconds, Tuning.MaxFrameSeconds);
		TickSpin(Dt);
		TickZoom(Dt);
		TickOrientation(Dt);
	}
	Tilt = FMath::Clamp(Tilt, 0.0, MaxTiltFor(Range));
}

void FGeoGlobeCameraRig::TickFlight(double DeltaSeconds)
{
	FlyTime = FMath::Min(FlyTime + DeltaSeconds, FlyDuration);
	const double S = FMath::InterpEaseInOut(0.0, 1.0, FlyTime / FlyDuration, FlightEaseExponent);
	const FQuat4d Whole = GeoEllipsoid::Between(Flight.FromDir, Flight.ToDir);
	const FVector Dir = FQuat4d::Slerp(FQuat4d::Identity, Whole, S).RotateVector(Flight.FromDir);
	Target = GeoEllipsoid::FromEcef(Dir * GeoEllipsoid::SemiMajorM);
	// Range on a curve in log space: rises towards the peak on long flights, never crawls near the ground.
	const double L0 = FMath::Loge(Flight.RangeFrom), L1 = FMath::Loge(Flight.RangePeak), L2 = FMath::Loge(Flight.RangeTo);
	Range = FMath::Exp((1.0 - S) * (1.0 - S) * L0 + 2.0 * S * (1.0 - S) * L1 + S * S * L2);
	Heading = GeoEllipsoid::WrapDegrees(Flight.HeadingFrom + GeoEllipsoid::WrapDegrees(Flight.HeadingTo - Flight.HeadingFrom) * S);
	Tilt = FMath::Lerp(Flight.TiltFrom, Flight.TiltTo, S);
	if (FlyTime >= FlyDuration)
	{
		// Land exactly: the slerp runs on directions from the earth's centre, which are not geodetic.
		Range = Flight.RangeTo;
		Target = Flight.Goal;
	}
	GoalRange = Range;
}

void FGeoGlobeCameraRig::TickSpin(double Dt)
{
	if (bGrabbing || SpinVelocity.IsNearlyZero(StillSpin))
	{
		return;
	}
	const double Rate = SpinVelocity.Size();
	RotateRig(FQuat4d(SpinVelocity / Rate, Rate * Dt));
	SpinVelocity *= FMath::Exp(-Tuning.SpinDamping * Dt);
	if (SpinVelocity.Size() < Tuning.SpinStopsBelow)
	{
		SpinVelocity = FVector::ZeroVector;
	}
}

void FGeoGlobeCameraRig::TickZoom(double Dt)
{
	if (FMath::IsNearlyEqual(Range, GoalRange, Range * RangeReachedFraction))
	{
		Range = GoalRange;
		bZoomAnchored = false;
		return;
	}
	const double K = 1.0 - FMath::Exp(-Tuning.ZoomEase * Dt);
	Range = FMath::Exp(FMath::Lerp(FMath::Loge(Range), FMath::Loge(GoalRange), K));
	Tilt = FMath::Min(Tilt, MaxTiltFor(Range));
	FVector Hit;
	if (bZoomAnchored && HitAtPixel(ZoomAnchorPx, Hit))
	{
		// The point under the cursor stays under the cursor.
		RotateRig(GeoEllipsoid::Between(Hit.GetSafeNormal(), ZoomAnchorDir));
	}
}

void FGeoGlobeCameraRig::TickOrientation(double Dt)
{
	if (!bEaseOrientation)
	{
		return;
	}
	const double K = 1.0 - FMath::Exp(-Tuning.OrientationEase * Dt);
	const double DH = GeoEllipsoid::WrapDegrees(GoalHeading - Heading);
	Heading = GeoEllipsoid::WrapDegrees(Heading + DH * K);
	Tilt = FMath::Lerp(Tilt, GoalTilt, K);
	if (FMath::Abs(DH) < Tuning.OrientationSnapDeg && FMath::Abs(Tilt - GoalTilt) < Tuning.OrientationSnapDeg)
	{
		Heading = GoalHeading;
		Tilt = GoalTilt;
		bEaseOrientation = false;
	}
}

FGeoGlobeCameraRig::FView FGeoGlobeCameraRig::ComputeView() const
{
	FVector Up, East, North;
	GeoEllipsoid::LocalFrame(Target.Lat, Target.Lon, Up, East, North);
	const double H = FMath::DegreesToRadians(Heading), T = FMath::DegreesToRadians(Tilt);
	const FVector Ahead = North * FMath::Cos(H) + East * FMath::Sin(H);  // screen up when looking straight down
	const FVector ToEye = Up * FMath::Cos(T) - Ahead * FMath::Sin(T);
	FView V;
	V.Eye = GeoEllipsoid::ToEcef(Target.Lat, Target.Lon, 0.0) + ToEye * Range;
	V.Forward = -ToEye;
	V.Up = Ahead * FMath::Cos(T) + Up * FMath::Sin(T);
	V.Right = FVector::CrossProduct(V.Forward, V.Up);  // ECEF is right-handed: looking down with north up, east is right
	return V;
}

FVector FGeoGlobeCameraRig::PixelRay(const FView& V, const FVector2D& Px) const
{
	if (ViewportPx.X < MinViewportPx || ViewportPx.Y < MinViewportPx)
	{
		return V.Forward;
	}
	// The engine keeps the horizontal field of view and scales the vertical one with the aspect ratio.
	const double TanX = FMath::Tan(FMath::DegreesToRadians(FovDeg * 0.5));
	const double X = (2.0 * Px.X / ViewportPx.X - 1.0) * TanX;
	const double Y = (1.0 - 2.0 * Px.Y / ViewportPx.Y) * TanX * ViewportPx.Y / ViewportPx.X;
	return (V.Forward + V.Right * X + V.Up * Y).GetSafeNormal();
}

bool FGeoGlobeCameraRig::HitAtPixel(const FVector2D& Px, FVector& OutEcef) const
{
	const FView V = ComputeView();
	return GeoEllipsoid::RayHit(V.Eye, PixelRay(V, Px), OutEcef);
}

void FGeoGlobeCameraRig::RotateRig(const FQuat4d& Rotation)
{
	FVector Up, East, North;
	GeoEllipsoid::LocalFrame(Target.Lat, Target.Lon, Up, East, North);
	const double H = FMath::DegreesToRadians(Heading);
	const FVector Ahead = Rotation.RotateVector(North * FMath::Cos(H) + East * FMath::Sin(H));
	Target = GeoEllipsoid::FromEcef(Rotation.RotateVector(GeoEllipsoid::ToEcef(Target.Lat, Target.Lon, 0.0)));
	Target.Lat = FMath::Clamp(Target.Lat, -Tuning.MaxLatitude, Tuning.MaxLatitude);
	// Keep the view turned the same way: the rotated "ahead" measured against the new point's north.
	GeoEllipsoid::LocalFrame(Target.Lat, Target.Lon, Up, East, North);
	Heading = FMath::RadiansToDegrees(FMath::Atan2(FVector::DotProduct(Ahead, East), FVector::DotProduct(Ahead, North)));
}

void FGeoGlobeCameraRig::StopMotion()
{
	SpinVelocity = FVector::ZeroVector;
	CancelFlight();
	GoalRange = Range;
	bZoomAnchored = false;
	bEaseOrientation = false;
}

void FGeoGlobeCameraRig::BeginGrab(const FVector2D& Px, double NowSeconds)
{
	StopMotion();
	FVector Hit;
	bGrabSky = !HitAtPixel(Px, Hit);
	GrabDir = bGrabSky ? FVector::ZeroVector : Hit.GetSafeNormal();
	bGrabbing = true;
	LastGrabPx = Px;
	LastGrabTime = NowSeconds;
}

void FGeoGlobeCameraRig::DragGrab(const FVector2D& Px, double NowSeconds)
{
	if (!bGrabbing || Px.Equals(LastGrabPx))
	{
		return;
	}
	const double Dt = FMath::Max(NowSeconds - LastGrabTime, MinDragSeconds);
	FQuat4d Q = FQuat4d::Identity;
	FVector Hit;
	if (!bGrabSky && HitAtPixel(Px, Hit))
	{
		// Turn the rig so that the grabbed ground point is under the cursor again.
		Q = GeoEllipsoid::Between(Hit.GetSafeNormal(), GrabDir);
	}
	else
	{
		// Off the globe: turn by pixels, about as fast as the ground moves at the screen centre.
		const FView V = ComputeView();
		const double RadPerPx = FMath::Min(FMath::DegreesToRadians(FovDeg) / FMath::Max(ViewportPx.X, 1.0) * Range / GeoEllipsoid::SemiMajorM,
			Tuning.SkyDragMaxRadPerPx);
		const FVector2D D = Px - LastGrabPx;
		Q = FQuat4d(V.Up, -D.X * RadPerPx) * FQuat4d(V.Right, -D.Y * RadPerPx);
	}
	RotateRig(Q);
	FVector Axis;
	double Angle = 0.0;
	Q.ToAxisAndAngle(Axis, Angle);
	// Velocity of the last few moves, for the flick at release.
	SpinVelocity = FMath::Lerp(SpinVelocity, Axis * (Angle / Dt), FlickBlend);
	LastGrabPx = Px;
	LastGrabTime = NowSeconds;
}

void FGeoGlobeCameraRig::EndGrab(double NowSeconds)
{
	if (!bGrabbing)
	{
		return;
	}
	bGrabbing = false;
	if (NowSeconds - LastGrabTime > Tuning.FlickTimeout)
	{
		SpinVelocity = FVector::ZeroVector;  // the mouse stopped before the button came up: no flick
	}
	if (SpinVelocity.Size() > Tuning.MaxSpin)
	{
		SpinVelocity = SpinVelocity.GetSafeNormal() * Tuning.MaxSpin;
	}
}

void FGeoGlobeCameraRig::ZoomAt(const FVector2D& Px, double WheelSteps)
{
	CancelFlight();
	SpinVelocity = FVector::ZeroVector;
	GoalRange = FMath::Clamp(GoalRange * FMath::Pow(Tuning.ZoomPerStep, WheelSteps), Tuning.MinRangeM, Tuning.MaxRangeM);
	FVector Hit;
	bZoomAnchored = HitAtPixel(Px, Hit);
	if (bZoomAnchored)
	{
		ZoomAnchorPx = Px;
		ZoomAnchorDir = Hit.GetSafeNormal();
	}
}

void FGeoGlobeCameraRig::TurnByPixels(const FVector2D& DeltaPx)
{
	CancelFlight();
	SpinVelocity = FVector::ZeroVector;
	bEaseOrientation = false;
	Heading = GeoEllipsoid::WrapDegrees(Heading - DeltaPx.X * Tuning.TurnDegPerPx);
	Tilt = FMath::Clamp(Tilt - DeltaPx.Y * Tuning.TiltDegPerPx, 0.0, MaxTiltFor(Range));
}

void FGeoGlobeCameraRig::ResetNorth(bool bUntilt)
{
	CancelFlight();
	bEaseOrientation = true;
	GoalHeading = 0.0;
	GoalTilt = bUntilt ? 0.0 : Tilt;
}

void FGeoGlobeCameraRig::ShowWholeGlobe()
{
	FlyTo(Target, Tuning.GlobeRangeM, Tuning.WholeGlobeSeconds);
}

void FGeoGlobeCameraRig::FlyTo(const FGeoLatLon& To, double RangeM, double Seconds)
{
	StopMotion();
	Flight.FromDir = GeoEllipsoid::ToEcef(Target.Lat, Target.Lon, 0.0).GetSafeNormal();
	Flight.Goal = FGeoLatLon{FMath::Clamp(To.Lat, -Tuning.MaxLatitude, Tuning.MaxLatitude), GeoEllipsoid::WrapDegrees(To.Lon)};
	Flight.ToDir = GeoEllipsoid::ToEcef(Flight.Goal.Lat, Flight.Goal.Lon, 0.0).GetSafeNormal();
	const double AngleRad = FMath::Acos(FMath::Clamp(FVector::DotProduct(Flight.FromDir, Flight.ToDir), -1.0, 1.0));
	Flight.RangeFrom = Range;
	Flight.RangeTo = FMath::Clamp(RangeM, Tuning.MinRangeM, Tuning.MaxRangeM);
	// Rise on long flights so the way there is visible (never above the whole-globe view): the curve in TickFlight
	// passes halfway through the peak. Short flights go straight in log space.
	const double Peak = FMath::Min(AngleRad * GeoEllipsoid::SemiMajorM * Tuning.FlyPeakFactor, Tuning.GlobeRangeM);
	const double MidLog = 0.5 * (FMath::Loge(Flight.RangeFrom) + FMath::Loge(Flight.RangeTo));
	Flight.RangePeak = Peak > FMath::Max(Flight.RangeFrom, Flight.RangeTo) ? FMath::Exp(2.0 * FMath::Loge(Peak) - MidLog) : FMath::Exp(MidLog);
	Flight.HeadingFrom = Heading;
	Flight.HeadingTo = 0.0;
	Flight.TiltFrom = Tilt;
	Flight.TiltTo = 0.0;
	FlyDuration = Seconds > 0.0 ? Seconds
		: FMath::Clamp(Tuning.FlyMinSeconds + AngleRad * Tuning.FlySecondsPerRadian
			+ FMath::Abs(FMath::Loge(Flight.RangeTo / Flight.RangeFrom)) * Tuning.FlySecondsPerLogRange, Tuning.FlyMinSeconds, Tuning.FlyMaxSeconds);
	FlyTime = 0.0;
}
