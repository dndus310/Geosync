#pragma once

#include "CoreMinimal.h"
#include "GeoAreaEditorSettings.h"
#include "InputCoreTypes.h"

class IGeoGlobeCamera;

/**
 * What one press-drag-release on the globe does. The screen picks a tool when a button goes down and forwards
 * the pointer to it until the button comes up; a new gesture is a new tool, and the screen's mouse handlers
 * do not change.
 */
class GEOSYNC50_API FGeoPointerTool
{
public:
	virtual ~FGeoPointerTool() = default;

	virtual void Press(const FVector2D& Px) = 0;
	virtual void Drag(const FVector2D& Px) = 0;
	virtual void Release(const FVector2D& Px) = 0;
	/** The gesture was abandoned (Escape). */
	virtual void Cancel() {}
};

/** Left drag: the ground under the cursor follows it, and a flick keeps the globe turning. */
class GEOSYNC50_API FGeoGrabTool : public FGeoPointerTool
{
public:
	explicit FGeoGrabTool(IGeoGlobeCamera& InCamera) : Camera(InCamera) {}
	virtual void Press(const FVector2D& Px) override;
	virtual void Drag(const FVector2D& Px) override;
	virtual void Release(const FVector2D& Px) override;
	virtual void Cancel() override;

private:
	IGeoGlobeCamera& Camera;
};

/** Right, middle or Ctrl+left drag: heading and tilt. */
class GEOSYNC50_API FGeoTurnTool : public FGeoPointerTool
{
public:
	explicit FGeoTurnTool(IGeoGlobeCamera& InCamera) : Camera(InCamera) {}
	virtual void Press(const FVector2D& Px) override;
	virtual void Drag(const FVector2D& Px) override;
	virtual void Release(const FVector2D& Px) override {}

private:
	IGeoGlobeCamera& Camera;
	FVector2D LastPx = FVector2D::ZeroVector;
};

/** Who is told about a rectangle being drawn. */
class GEOSYNC50_API IGeoRectangleSink
{
public:
	virtual ~IGeoRectangleSink() = default;
	/** The rectangle so far (also at the press, with both corners equal). */
	virtual void RectangleDrawn(const FVector2D& FromPx, const FVector2D& ToPx) = 0;
	virtual void RectangleFinished(const FVector2D& FromPx, const FVector2D& ToPx) = 0;
	virtual void RectangleCancelled() = 0;
};

/** Left drag while the rectangle drag is on: draws a training area's rectangle. */
class GEOSYNC50_API FGeoRectangleTool : public FGeoPointerTool
{
public:
	explicit FGeoRectangleTool(IGeoRectangleSink& InSink) : Sink(InSink) {}
	virtual void Press(const FVector2D& Px) override;
	virtual void Drag(const FVector2D& Px) override;
	virtual void Release(const FVector2D& Px) override;
	virtual void Cancel() override;

private:
	IGeoRectangleSink& Sink;
	FVector2D PressPx = FVector2D::ZeroVector;
};

/** Which tool a press starts. */
namespace GeoPointerTools
{
	/** Buttons that act on the globe at all. */
	GEOSYNC50_API bool IsGlobeButton(const FKey& Button);
	/** Right, middle, or left with Ctrl. */
	GEOSYNC50_API bool IsTurnGesture(const FKey& Button, bool bControlDown);
	GEOSYNC50_API TSharedPtr<FGeoPointerTool> ForPress(const FKey& Button, bool bControlDown, bool bRectangleMode,
		IGeoGlobeCamera& Camera, IGeoRectangleSink& RectangleSink);
}

/** What the camera keys do (UGeoAreaEditorSettings::CameraKeys maps keys to these). */
namespace GeoGlobeCommands
{
	/** ViewCentrePx: where key zooms aim. */
	GEOSYNC50_API void Run(EGeoGlobeCommand Command, IGeoGlobeCamera& Camera, const FVector2D& ViewCentrePx, const FGeoGlobeCameraTuning& Tuning);
}
