#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "GeoAreaEditorPawn.generated.h"

class ACesiumGeoreference;
class UCameraComponent;

/**
 * Globe camera of the area editor, moved like Google Earth. The camera looks at a target point on the WGS84
 * ellipsoid (Latitude, Longitude) from Range metres away, turned by Heading (0 = north up) and tilted by Tilt
 * (0 = straight down). Input comes from the editor widget (it owns the mouse):
 *  - Grab: the ground point under the cursor stays under the cursor while dragging; it keeps turning after a
 *    flick and slows down (inertia).
 *  - Zoom: smooth, towards the point under the cursor.
 *  - Turn: heading and tilt around the screen centre (tilt is limited when far away).
 *  - FlyTo: along the great circle, rising for long flights.
 * All maths is in earth-centred coordinates (ECEF, metres); the georeference only converts the final view.
 */
UCLASS()
class GEOSYNC50_API AGeoAreaEditorPawn : public APawn
{
	GENERATED_BODY()

public:
	AGeoAreaEditorPawn();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Left button down at a viewport pixel: grabs the ground point under it (or the sky). */
	void BeginGrab(const FVector2D& Px);
	/** The cursor moved while grabbing. */
	void DragGrab(const FVector2D& Px);
	/** Button up: a flick keeps the globe turning. */
	void EndGrab();
	/** Mouse wheel steps at a viewport pixel (positive zooms in), smooth and towards that point. */
	void ZoomAt(const FVector2D& Px, float WheelSteps);
	/** Turn (heading) and tilt by a drag in viewport pixels. */
	void TurnByPixels(const FVector2D& DeltaPx);
	/** Heading back to north (and tilt to straight down when bUntilt). */
	void ResetNorth(bool bUntilt);
	/** The whole globe above the current point. */
	void ShowWholeGlobe();
	/** Stops inertia, zoom and flight where they are. */
	void StopMotion();

	void FlyTo(double InLatitude, double InLongitude, double InAltitudeM, float Seconds = -1.f);
	bool IsFlying() const { return FlyTime < FlyDuration; }
	bool IsMoving() const;

	double GetLatitude() const { return Latitude; }
	double GetLongitude() const { return Longitude; }
	/** Height of the camera above the ellipsoid, metres. */
	double GetAltitudeM() const { return Range * FMath::Cos(FMath::DegreesToRadians(Tilt)); }
	double GetRangeM() const { return Range; }
	double GetHeading() const { return Heading; }
	double GetTilt() const { return Tilt; }
	ACesiumGeoreference* GetGeoreference() const { return Georeference; }

	static constexpr double MinRangeM = 300.0;
	static constexpr double MaxRangeM = 40000000.0;
	/** Far enough to see the whole globe in a 16:9 window (60 degree horizontal field of view). */
	static constexpr double GlobeRangeM = 20000000.0;
	/** Fixed exposure (manual, EV offset); -geoareaev=<value> overrides it for tuning. */
	static constexpr float ExposureBias = 1.f;

private:
	struct FView
	{
		FVector Eye, Forward, Right, Up;  // ECEF
	};
	FView ComputeView() const;
	void ApplyView();
	/** Ray through a viewport pixel against the ellipsoid; false when it misses (sky). */
	bool HitAtPixel(const FVector2D& Px, FVector& OutEcef) const;
	FVector PixelRay(const FView& V, const FVector2D& Px) const;
	FVector2D ViewportSize() const;
	/** Turns the whole camera rig about the earth's centre (target point and heading). */
	void RotateRig(const FQuat4d& Rotation);
	double MaxTiltFor(double InRange) const;

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(Transient)
	TObjectPtr<ACesiumGeoreference> Georeference;

	UPROPERTY(Transient)
	TObjectPtr<class ADirectionalLight> Sun;

	// Starts over the Korean peninsula, far enough to see the whole globe.
	UPROPERTY(VisibleInstanceOnly, Category = "Camera") double Latitude = 36.5;
	UPROPERTY(VisibleInstanceOnly, Category = "Camera") double Longitude = 127.8;
	UPROPERTY(VisibleInstanceOnly, Category = "Camera") double Range = GlobeRangeM;
	UPROPERTY(VisibleInstanceOnly, Category = "Camera") double Heading = 0.0;
	UPROPERTY(VisibleInstanceOnly, Category = "Camera") double Tilt = 0.0;

	// Smooth zoom: Range eases towards GoalRange; the anchor keeps the point under the cursor in place.
	double GoalRange = GlobeRangeM;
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
	FVector FlyFromDir = FVector::ZeroVector;
	FVector FlyToDir = FVector::ZeroVector;
	double FlyGoal[2] = {0, 0};  // latitude, longitude
	double FlyRange[3] = {0, 0, 0};  // from, peak, to
	double FlyHeading[2] = {0, 0};
	double FlyTilt[2] = {0, 0};
	float FlyTime = 0.f;
	float FlyDuration = 0.f;
};
