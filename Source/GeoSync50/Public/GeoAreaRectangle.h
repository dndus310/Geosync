#pragma once

#include "CoreMinimal.h"
#include "GeoAreaEditorSettings.h"
#include "GeoTrainingArea.h"

class IGeoGlobeProjector;

/** Whether a rectangle drawn on the screen can be a training area. */
enum class EGeoRectFit : uint8
{
	Ok,
	OffGlobe,  // a corner or edge is over the sky
	BadPlace,  // outside the latitudes MGRS covers, or wrapped around the globe
	TooSmall,
	TooBig
};

/** What a screen rectangle covers on the ground. */
struct FGeoRectMeasure
{
	EGeoRectFit Fit = EGeoRectFit::OffGlobe;
	FGeoLatLon Center;
	FGeoBounds Bounds;
	double NorthSouthM = 0.0;
	double EastWestM = 0.0;

	bool Ok() const { return Fit == EGeoRectFit::Ok; }
};

/**
 * The rules of a training area's rectangle: measures a screen rectangle on the ground, says whether it is
 * allowed (FGeoAreaRectRules) and in which words, and turns an allowed one into a placement. Knows the screen
 * only as a projector, and nothing about widgets.
 */
class GEOSYNC50_API FGeoAreaRectangle
{
public:
	FGeoAreaRectangle(const FGeoAreaRectRules& InRules, const IGeoGlobeProjector& InProjector)
		: Rules(InRules), Projector(InProjector) {}

	/** Far enough apart to be a drag (not a click). */
	bool IsDrag(const FVector2D& FromPx, const FVector2D& ToPx) const;
	FGeoRectMeasure Measure(const FVector2D& FromPx, const FVector2D& ToPx) const;

	/** The size readout shown while drawing: "12.3 × 4.5 km", with the reason when it is not allowed. */
	FText LiveLabel(const FGeoRectMeasure& Measure) const;
	/** The allowed range, shown before the drag has a size: "한 변 0.5~20 km". */
	FText RangeHint() const;
	/** Shown when the drag is turned on. */
	FText DrawHint() const;
	/** Why a finished rectangle was not accepted (empty for an allowed one). */
	FText Refusal(const FGeoRectMeasure& Measure) const;

	/**
	 * Centre -> MGRS reference -> centre of that MGRS cell, so the panel's MGRS and lat/lon name the same point;
	 * the bounds grow to hold it. False where MGRS has no reference.
	 */
	bool Place(const FGeoRectMeasure& Measure, FGeoAreaPlacement& Out) const;

private:
	FText SizeText(const FGeoRectMeasure& Measure) const;
	FText MinKm() const;
	FText MaxKm() const;

	const FGeoAreaRectRules& Rules;
	const IGeoGlobeProjector& Projector;
};
