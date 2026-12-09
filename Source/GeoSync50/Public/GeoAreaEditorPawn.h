#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "GeoAreaEditorPawn.generated.h"

class ACesiumGeoreference;
class UCameraComponent;

/**
 * Globe camera of the area editor: looks straight down at (Latitude, Longitude) from AltitudeM above the
 * WGS84 ellipsoid, north up. Left drag on the globe moves the point under the camera, the wheel changes the
 * altitude, FlyTo moves there over a second. Input comes from the editor widget (it owns the mouse).
 */
UCLASS()
class GEOSYNC50_API AGeoAreaEditorPawn : public APawn
{
	GENERATED_BODY()

public:
	AGeoAreaEditorPawn();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	/** Moves the view by a mouse drag in viewport pixels (the ground follows the cursor). */
	void OrbitByPixels(const FVector2D& DeltaPx, float ViewportHeightPx);
	/** Wheel steps: positive zooms in. */
	void Zoom(float WheelDelta);
	void FlyTo(double InLatitude, double InLongitude, double InAltitudeM, float Seconds = 1.f);
	bool IsFlying() const { return FlyTime < FlyDuration; }

	double GetLatitude() const { return Latitude; }
	double GetLongitude() const { return Longitude; }
	double GetAltitudeM() const { return AltitudeM; }
	ACesiumGeoreference* GetGeoreference() const { return Georeference; }

	static constexpr double MinAltitudeM = 300.0;
	static constexpr double MaxAltitudeM = 25000000.0;

private:
	void ApplyView();

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(Transient)
	TObjectPtr<ACesiumGeoreference> Georeference;

	UPROPERTY(Transient)
	TObjectPtr<class ADirectionalLight> Sun;

	// Starts over the Korean peninsula, high enough to see it whole.
	UPROPERTY(VisibleInstanceOnly, Category = "Camera") double Latitude = 36.5;
	UPROPERTY(VisibleInstanceOnly, Category = "Camera") double Longitude = 127.8;
	UPROPERTY(VisibleInstanceOnly, Category = "Camera") double AltitudeM = 1500000.0;

	double FlyFrom[3] = {0, 0, 0};
	double FlyGoal[3] = {0, 0, 0};
	float FlyTime = 0.f;
	float FlyDuration = 0.f;
};
