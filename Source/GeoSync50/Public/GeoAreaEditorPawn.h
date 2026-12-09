#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "GeoAreaEditorInterfaces.h"
#include "GeoGlobeCameraRig.h"
#include "GeoAreaEditorPawn.generated.h"

class ACesiumGeoreference;
class ADirectionalLight;
class UCameraComponent;

/**
 * The area editor's camera in the level: puts FGeoGlobeCameraRig's view (ECEF) into the world through the
 * map's georeference, sets the picture up (exposure, haze, sun over the viewer's shoulder), and answers the
 * screen's questions about pixels and ground. The motion itself is in the rig; the screen drives it through
 * IGeoGlobeCamera and never sees this class.
 */
UCLASS()
class GEOSYNC50_API AGeoAreaEditorPawn : public APawn, public IGeoGlobeCamera, public IGeoGlobeProjector
{
	GENERATED_BODY()

public:
	AGeoAreaEditorPawn();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	// IGeoGlobeCamera
	virtual void BeginGrab(const FVector2D& Px) override;
	virtual void DragGrab(const FVector2D& Px) override;
	virtual void EndGrab() override;
	virtual void ZoomAt(const FVector2D& Px, float WheelSteps) override;
	virtual void TurnByPixels(const FVector2D& DeltaPx) override;
	virtual void ResetNorth(bool bUntilt) override;
	virtual void ShowWholeGlobe() override;
	virtual void StopMotion() override;
	virtual void FlyTo(const FGeoLatLon& To, double AltitudeM, float Seconds = -1.f) override;
	virtual bool IsFlying() const override { return Rig.IsFlying(); }
	virtual bool IsMoving() const override { return Rig.IsMoving(); }
	virtual FGeoLatLon GetTarget() const override { return Rig.GetTarget(); }
	virtual double GetAltitudeM() const override { return Rig.GetAltitudeM(); }
	virtual double GetRangeM() const override { return Rig.GetRangeM(); }
	virtual double GetHeading() const override { return Rig.GetHeading(); }
	virtual double GetTilt() const override { return Rig.GetTilt(); }

	// IGeoGlobeProjector
	virtual bool PixelToGeo(const FVector2D& Px, FGeoLatLon& Out) const override;
	virtual bool GeoToPixel(const FGeoLatLon& At, FVector2D& OutPx) const override;
	virtual FVector2D GetViewportSizePx() const override;

private:
	void SetUpPicture();
	/** Gives the rig the current viewport before it is asked about pixels. */
	void SyncViewport();
	void ApplyView();

	UPROPERTY(VisibleAnywhere, Category = "Camera")
	TObjectPtr<UCameraComponent> Camera;

	UPROPERTY(Transient)
	TObjectPtr<ACesiumGeoreference> Georeference;

	/** Follows the camera: the part of the globe in view is always lit (no night side). */
	UPROPERTY(Transient)
	TObjectPtr<ADirectionalLight> Sun;

	FGeoGlobeCameraRig Rig;
};
