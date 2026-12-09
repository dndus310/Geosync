#include "GeoGlobePointerTools.h"

#include "GeoAreaEditorInterfaces.h"

void FGeoGrabTool::Press(const FVector2D& Px)
{
	Camera.BeginGrab(Px);
}

void FGeoGrabTool::Drag(const FVector2D& Px)
{
	Camera.DragGrab(Px);
}

void FGeoGrabTool::Release(const FVector2D& Px)
{
	Camera.DragGrab(Px);
	Camera.EndGrab();
}

void FGeoGrabTool::Cancel()
{
	Camera.EndGrab();
	Camera.StopMotion();
}

void FGeoTurnTool::Press(const FVector2D& Px)
{
	LastPx = Px;
	Camera.StopMotion();
}

void FGeoTurnTool::Drag(const FVector2D& Px)
{
	Camera.TurnByPixels(Px - LastPx);
	LastPx = Px;
}

void FGeoRectangleTool::Press(const FVector2D& Px)
{
	PressPx = Px;
	Sink.RectangleDrawn(PressPx, PressPx);
}

void FGeoRectangleTool::Drag(const FVector2D& Px)
{
	Sink.RectangleDrawn(PressPx, Px);
}

void FGeoRectangleTool::Release(const FVector2D& Px)
{
	Sink.RectangleFinished(PressPx, Px);
}

void FGeoRectangleTool::Cancel()
{
	Sink.RectangleCancelled();
}

bool GeoPointerTools::IsGlobeButton(const FKey& Button)
{
	return Button == EKeys::LeftMouseButton || Button == EKeys::RightMouseButton || Button == EKeys::MiddleMouseButton;
}

bool GeoPointerTools::IsTurnGesture(const FKey& Button, bool bControlDown)
{
	return Button != EKeys::LeftMouseButton || bControlDown;
}

TSharedPtr<FGeoPointerTool> GeoPointerTools::ForPress(const FKey& Button, bool bControlDown, bool bRectangleMode,
	IGeoGlobeCamera& Camera, IGeoRectangleSink& RectangleSink)
{
	if (!IsGlobeButton(Button))
	{
		return nullptr;
	}
	if (IsTurnGesture(Button, bControlDown))
	{
		return MakeShared<FGeoTurnTool>(Camera);
	}
	if (bRectangleMode)
	{
		return MakeShared<FGeoRectangleTool>(RectangleSink);
	}
	return MakeShared<FGeoGrabTool>(Camera);
}

void GeoGlobeCommands::Run(EGeoGlobeCommand Command, IGeoGlobeCamera& Camera, const FVector2D& ViewCentrePx, const FGeoGlobeCameraTuning& Tuning)
{
	switch (Command)
	{
	case EGeoGlobeCommand::NorthUp: Camera.ResetNorth(false); break;
	case EGeoGlobeCommand::NorthUpAndDown: Camera.ResetNorth(true); break;
	case EGeoGlobeCommand::WholeGlobe: Camera.ShowWholeGlobe(); break;
	case EGeoGlobeCommand::ZoomIn: Camera.ZoomAt(ViewCentrePx, Tuning.KeyZoomSteps); break;
	case EGeoGlobeCommand::ZoomOut: Camera.ZoomAt(ViewCentrePx, -Tuning.KeyZoomSteps); break;
	}
}
