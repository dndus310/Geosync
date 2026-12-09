#include "GeoAreaEditorSettings.h"

UGeoAreaEditorSettings::UGeoAreaEditorSettings()
{
	// Google Earth's keys.
	CameraKeys.Add(EKeys::N, EGeoGlobeCommand::NorthUp);
	CameraKeys.Add(EKeys::U, EGeoGlobeCommand::NorthUpAndDown);
	CameraKeys.Add(EKeys::R, EGeoGlobeCommand::NorthUpAndDown);
	CameraKeys.Add(EKeys::Home, EGeoGlobeCommand::WholeGlobe);
	CameraKeys.Add(EKeys::PageUp, EGeoGlobeCommand::ZoomIn);
	CameraKeys.Add(EKeys::Add, EGeoGlobeCommand::ZoomIn);
	CameraKeys.Add(EKeys::PageDown, EGeoGlobeCommand::ZoomOut);
	CameraKeys.Add(EKeys::Subtract, EGeoGlobeCommand::ZoomOut);

	FGeoImageryLayer Earth;
	Earth.Name = TEXT("Earth");
	Earth.Folder = TEXT("Imagery/Earth");
	Earth.MaterialLayerKey = TEXT("Overlay0");
	Earth.FolderOption = TEXT("geoareaimagery");
	ImageryLayers.Add(Earth);

	FGeoImageryLayer Detail;
	Detail.Name = TEXT("Detail");
	Detail.Folder = TEXT("Imagery/Korea");
	Detail.MaterialLayerKey = TEXT("Overlay1");
	Detail.FolderOption = TEXT("geoareadetail");
	Detail.ShowWithinSizes = 6.0;
	Detail.HideBeyondSizes = 8.0;
	ImageryLayers.Add(Detail);
}
