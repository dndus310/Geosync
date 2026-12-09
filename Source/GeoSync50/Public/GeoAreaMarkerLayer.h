#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GeoAreaItemWidgets.h"
#include "GeoAreaMarkerLayer.generated.h"

class IGeoGlobeProjector;
class UCanvasPanel;
class UGeoAreaEditorModel;
class UUserWidget;

/**
 * The markers of the areas on the globe: one widget per area with a location, kept on the area's ground point
 * every frame and hidden while that point is behind the globe.
 */
UCLASS()
class GEOSYNC50_API UGeoAreaMarkerLayer : public UObject
{
	GENERATED_BODY()

public:
	void Init(UUserWidget* InOwner, UCanvasPanel* InCanvas, TSubclassOf<UGeoAreaMarkerWidget> InMarkerClass, FOnGeoAreaPicked InOnPicked);

	/** Drops the markers of areas that are gone (new ones are made by Place). */
	void DropMissing(const UGeoAreaEditorModel& Model);
	/** One marker's name and state. */
	void Refresh(const UGeoAreaEditorModel& Model, const FString& Key);
	void RefreshAll(const UGeoAreaEditorModel& Model);
	/** Every frame: creates missing markers and moves each to its area's pixel. */
	void Place(const UGeoAreaEditorModel& Model, const IGeoGlobeProjector& Projector, float ViewportScale);

	/** The name on an area's marker; "-" when it has none (tests). */
	FString DescribeName(const FString& Key) const;
	/** Markers currently drawn: key -> dimmed (tests). */
	TMap<FString, bool> DescribeVisible() const;

private:
	UGeoAreaMarkerWidget* Make(const UGeoAreaEditorModel& Model, const FString& Key);

	UPROPERTY(Transient) TObjectPtr<UUserWidget> Owner;
	UPROPERTY(Transient) TObjectPtr<UCanvasPanel> Canvas;
	// UPROPERTY: in a packaged game nothing else holds this Widget Blueprint class until a marker exists, so the
	// first garbage collection freed it and the next CreateWidget crashed.
	UPROPERTY(Transient) TSubclassOf<UGeoAreaMarkerWidget> MarkerClass;
	UPROPERTY(Transient) TMap<FString, TObjectPtr<UGeoAreaMarkerWidget>> Markers;
	FOnGeoAreaPicked OnPicked;
};
