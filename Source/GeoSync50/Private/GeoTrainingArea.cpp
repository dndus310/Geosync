#include "GeoTrainingArea.h"

void FGeoTrainingArea::Place(const FGeoAreaPlacement& Placement)
{
	CenterLat = Placement.Center.Lat;
	CenterLon = Placement.Center.Lon;
	Mgrs = Placement.Mgrs;
	South = Placement.Bounds.South;
	West = Placement.Bounds.West;
	North = Placement.Bounds.North;
	East = Placement.Bounds.East;
	bHasLocation = true;
}

FString FGeoTrainingArea::NameKey(const FString& Name)
{
	return Name.TrimStartAndEnd().ToLower();
}
