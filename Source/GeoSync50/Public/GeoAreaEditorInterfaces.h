#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "GeoEllipsoid.h"
#include "GeoAreaEditorInterfaces.generated.h"

/**
 * What the area editor's screen needs from the rest of the game, as narrow interfaces: the screen does not know
 * the pawn or the player controller classes, and each can be replaced (or faked in a test) on its own.
 */

/** Viewport pixels <-> ground (the WGS84 ellipsoid). */
UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UGeoGlobeProjector : public UInterface
{
	GENERATED_BODY()
};

class GEOSYNC50_API IGeoGlobeProjector
{
	GENERATED_BODY()

public:
	/** Ground point under a viewport pixel; false over the sky. */
	virtual bool PixelToGeo(const FVector2D& Px, FGeoLatLon& Out) const = 0;
	/** Viewport pixel of a ground point; false when it is behind the globe or the camera. */
	virtual bool GeoToPixel(const FGeoLatLon& At, FVector2D& OutPx) const = 0;
	virtual FVector2D GetViewportSizePx() const = 0;
};

/** The globe camera's controls, moved like Google Earth. Pixels are viewport pixels. */
UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UGeoGlobeCamera : public UInterface
{
	GENERATED_BODY()
};

class GEOSYNC50_API IGeoGlobeCamera
{
	GENERATED_BODY()

public:
	/** Button down: grabs the ground point under the pixel (or the sky). */
	virtual void BeginGrab(const FVector2D& Px) = 0;
	/** The cursor moved while grabbing: the grabbed point stays under it. */
	virtual void DragGrab(const FVector2D& Px) = 0;
	/** Button up: a flick keeps the globe turning. */
	virtual void EndGrab() = 0;
	/** Wheel steps at a pixel (positive zooms in), smooth and towards that point. */
	virtual void ZoomAt(const FVector2D& Px, float WheelSteps) = 0;
	/** Heading and tilt by a drag. */
	virtual void TurnByPixels(const FVector2D& DeltaPx) = 0;
	/** Heading back to north (and tilt to straight down when bUntilt). */
	virtual void ResetNorth(bool bUntilt) = 0;
	virtual void ShowWholeGlobe() = 0;
	/** Stops inertia, zoom and flight where they are. */
	virtual void StopMotion() = 0;
	/** Flies to a point and height; Seconds < 0 picks a duration from the distance. */
	virtual void FlyTo(const FGeoLatLon& To, double AltitudeM, float Seconds = -1.f) = 0;

	virtual bool IsFlying() const = 0;
	virtual bool IsMoving() const = 0;
	/** The point the camera looks at. */
	virtual FGeoLatLon GetTarget() const = 0;
	/** Height of the camera above the ellipsoid, metres. */
	virtual double GetAltitudeM() const = 0;
	/** Distance from the camera to the point it looks at, metres. */
	virtual double GetRangeM() const = 0;
	virtual double GetHeading() const = 0;
	virtual double GetTilt() const = 0;
};

/** Where the area editor can send the player. */
UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UGeoAreaEditorNavigator : public UInterface
{
	GENERATED_BODY()
};

class GEOSYNC50_API IGeoAreaEditorNavigator
{
	GENERATED_BODY()

public:
	/** Back to the lobby the player came from; false when there is none. */
	virtual bool ReturnToLobby() = 0;
	/** Opens the terrain editor level for a saved area; false when that level does not exist yet. */
	virtual bool OpenTerrainEditor(const FString& AreaId) = 0;
};
