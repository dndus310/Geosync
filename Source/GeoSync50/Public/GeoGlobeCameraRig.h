#pragma once

#include "CoreMinimal.h"
#include "GeoAreaEditorSettings.h"
#include "GeoEllipsoid.h"

/**
 * The globe camera's state and motion, with no engine objects: the camera looks at a target point on the WGS84
 * ellipsoid from Range metres away, turned by Heading (0 = north up) and tilted by Tilt (0 = straight down).
 * All maths is in earth-centred coordinates (ECEF, metres). The owner feeds it the viewport and the time and
 * reads the view back (AGeoAreaEditorPawn turns that into an actor transform).
 *  - Grab: the ground point under the cursor stays under it while dragging; a flick keeps turning and slows down.
 *  - Zoom: smooth, towards the point under the cursor.
 *  - Turn: heading and tilt about the screen centre (tilt is limited when far away).
 *  - FlyTo: along the great circle, rising for long flights.
 */
class GEOSYNC50_API FGeoGlobeCameraRig
{
public:
	/** Camera position and axes, ECEF. */
	struct FView
	{
		FVector Eye, Forward, Right, Up;
	};

	/** Without an argument: the defaults (the engine constructs the owning pawn that way for its own bookkeeping). */
	explicit FGeoGlobeCameraRig(const FGeoGlobeCameraTuning& InTuning = FGeoGlobeCameraTuning());

	/** The viewport in pixels and the camera's horizontal field of view; call before input and Tick. */
	void SetViewport(const FVector2D& SizePx, double HorizontalFovDeg);
	void Tick(double DeltaSeconds);

	void BeginGrab(const FVector2D& Px, double NowSeconds);
	void DragGrab(const FVector2D& Px, double NowSeconds);
	void EndGrab(double NowSeconds);
	void ZoomAt(const FVector2D& Px, double WheelSteps);
	void TurnByPixels(const FVector2D& DeltaPx);
	void ResetNorth(bool bUntilt);
	void ShowWholeGlobe();
	void StopMotion();
	void FlyTo(const FGeoLatLon& To, double RangeM, double Seconds);

	bool IsFlying() const { return FlyTime < FlyDuration; }
	bool IsMoving() const;
	FGeoLatLon GetTarget() const { return Target; }
	double GetRangeM() const { return Range; }
	double GetAltitudeM() const { return Range * FMath::Cos(FMath::DegreesToRadians(Tilt)); }
	double GetHeading() const { return Heading; }
	double GetTilt() const { return Tilt; }

	FView ComputeView() const;
	/** Ray through a viewport pixel against the ellipsoid; false when it misses (sky). */
	bool HitAtPixel(const FVector2D& Px, FVector& OutEcef) const;

private:
	FVector PixelRay(const FView& View, const FVector2D& Px) const;
	/** Turns the whole rig about the earth's centre (target point and heading). */
	void RotateRig(const FQuat4d& Rotation);
	double MaxTiltFor(double InRange) const;
	void TickFlight(double DeltaSeconds);
	void TickSpin(double Dt);
	void TickZoom(double Dt);
	void TickOrientation(double Dt);
	void CancelFlight() { FlyTime = FlyDuration = 0.0; }

	FGeoGlobeCameraTuning Tuning;
	FVector2D ViewportPx = FVector2D::ZeroVector;
	double FovDeg = 60.0;

	FGeoLatLon Target;
	double Range = 0.0;
	double Heading = 0.0;
	double Tilt = 0.0;

	// Smooth zoom: Range eases towards GoalRange; the anchor keeps the point under the cursor in place.
	double GoalRange = 0.0;
	bool bZoomAnchored = false;
	FVector2D ZoomAnchorPx = FVector2D::ZeroVector;
	FVector ZoomAnchorDir = FVector::ZeroVector;  // unit ECEF direction of the anchored ground point

	// Grab and inertia.
	bool bGrabbing = false;
	bool bGrabSky = false;
	FVector GrabDir = FVector::ZeroVector;
	FVector2D LastGrabPx = FVector2D::ZeroVector;
	double LastGrabTime = 0.0;
	FVector SpinVelocity = FVector::ZeroVector;  // ECEF axis * radians per second

	// Heading and tilt ease towards their goals after ResetNorth.
	bool bEaseOrientation = false;
	double GoalHeading = 0.0;
	double GoalTilt = 0.0;

	// Flight: start and end of the target point, range, heading and tilt.
	struct FFlight
	{
		FVector FromDir = FVector::ZeroVector, ToDir = FVector::ZeroVector;
		FGeoLatLon Goal;
		double RangeFrom = 0.0, RangePeak = 0.0, RangeTo = 0.0;
		double HeadingFrom = 0.0, HeadingTo = 0.0;
		double TiltFrom = 0.0, TiltTo = 0.0;
	} Flight;
	double FlyTime = 0.0;
	double FlyDuration = 0.0;
};
