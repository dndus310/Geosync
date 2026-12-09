#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GeoAreaEditorSettings.h"
#include "GeoGlobeImagery.generated.h"

class ACesium3DTileset;
class UCesiumRasterOverlay;

/**
 * The pictures draped over the area editor's globe: one Cesium overlay per FGeoImageryLayer whose folder has
 * tiles (imagery.json and {z}/{x}/{y} pictures from Tools/make_earth_imagery.py or make_detail_imagery.py),
 * read from disk with file:/// so nothing goes over the network. A layer that covers only part of the earth
 * is switched on and off with the camera's distance.
 */
UCLASS()
class GEOSYNC50_API UGeoGlobeImagery : public UObject
{
	GENERATED_BODY()

public:
	/** Adds every layer that has tiles to Globe. */
	void Build(ACesium3DTileset* Globe, const TArray<FGeoImageryLayer>& Layers);
	/** Call with the camera's distance to the point it looks at: shows and hides the partial layers. */
	void UpdateForCamera(double CameraRangeM);
	/** Names of the layers that were added, in drawing order. */
	const TArray<FString>& GetLayerNames() const { return LayerNames; }

private:
	/** A layer shown only from near. */
	struct FRangedLayer
	{
		TWeakObjectPtr<UCesiumRasterOverlay> Overlay;
		FString Name;
		double SizeM = 0.0;       // the layer's longer side
		double ShowWithinM = 0.0;
		double HideBeyondM = 0.0;
		bool bShown = true;
	};

	UCesiumRasterOverlay* AddLayer(ACesium3DTileset* Globe, const FGeoImageryLayer& Layer);

	UPROPERTY(Transient) TArray<TObjectPtr<UCesiumRasterOverlay>> Overlays;
	TArray<FRangedLayer> Ranged;
	TArray<FString> LayerNames;
};
