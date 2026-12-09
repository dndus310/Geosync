#pragma once

#include "CoreMinimal.h"
#include "GeoAreaEditorSettings.h"
#include "GeoEllipsoid.h"
#include "Layout/Geometry.h"

class FSlateWindowElementList;
class IGeoGlobeProjector;
struct FSlateFontInfo;

/**
 * Draws on top of the globe, in one widget's paint pass: lines that follow the ground (the latitude/longitude
 * grid, an area's bounds) and the size label of a rectangle being drawn. Holds nothing between frames.
 */
class GEOSYNC50_API FGeoGlobeOverlayPainter
{
public:
	FGeoGlobeOverlayPainter(const IGeoGlobeProjector& InProjector, const FGeometry& InGeometry, FSlateWindowElementList& InElements,
		float InViewportScale, double InMaxPixelCoordinate)
		: Projector(InProjector), Geometry(InGeometry), Elements(InElements), ViewportScale(InViewportScale), MaxPixelCoordinate(InMaxPixelCoordinate) {}

	/** A line through Count + 1 ground points; the parts behind the globe or far off the screen are left out. */
	void GroundLine(int32 Layer, int32 Count, TFunctionRef<FGeoLatLon(int32)> PointAt, const FLinearColor& Color, float Thickness) const;
	/** Latitude/longitude grid around the point the camera looks at: coarse from far away, fine when close. */
	void Grid(int32 Layer, const FGeoGlobeGridStyle& Style, const FGeoLatLon& LookAt, double CameraAltitudeM) const;
	void Bounds(int32 Layer, const FGeoBounds& Box, int32 StepsPerSide, const FLinearColor& Color, float Thickness) const;
	/** A rectangle's outline in viewport pixels. */
	void ScreenBox(int32 Layer, const FVector2D& FromPx, const FVector2D& ToPx, const FLinearColor& Color, float Thickness) const;
	/**
	 * A label on a dark box next to a screen rectangle's lower right corner, kept inside the widget and left of
	 * RightLimit (widget units). Uses Layer and Layer + 1.
	 */
	void Label(int32 Layer, const FText& Text, const FSlateFontInfo& Font, const FVector2D& FromPx, const FVector2D& ToPx,
		float RightLimit, const FLinearColor& TextColor, const FGeoAreaEditorStyle& Style) const;

private:
	const IGeoGlobeProjector& Projector;
	const FGeometry& Geometry;
	FSlateWindowElementList& Elements;
	float ViewportScale;
	double MaxPixelCoordinate;
};
