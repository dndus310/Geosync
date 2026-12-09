#include "GeoAreaMarkerLayer.h"

#include "Blueprint/UserWidget.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "GeoAreaEditorInterfaces.h"
#include "GeoAreaEditorModel.h"
#include "GeoAreaEditorSettings.h"

namespace
{
	/** The bubble's tip (bottom centre) sits on the point. */
	const FVector2D TipAlignment(0.5, 1.0);
	const TCHAR* const NoMarker = TEXT("-");

	FGeoAreaLook LookOf(const UGeoAreaEditorModel& Model, const FString& Key)
	{
		const FGeoTrainingArea* Area = Model.Find(Key);
		return FGeoAreaLook{Model.ShownName(Key), Area && Area->bDraft, Key == Model.GetSelectedKey()};
	}
}

void UGeoAreaMarkerLayer::Init(UUserWidget* InOwner, UCanvasPanel* InCanvas, TSubclassOf<UGeoAreaMarkerWidget> InMarkerClass, FOnGeoAreaPicked InOnPicked)
{
	Owner = InOwner;
	Canvas = InCanvas;
	MarkerClass = InMarkerClass;
	OnPicked = MoveTemp(InOnPicked);
}

void UGeoAreaMarkerLayer::DropMissing(const UGeoAreaEditorModel& Model)
{
	for (auto It = Markers.CreateIterator(); It; ++It)
	{
		if (!Model.Find(It.Key()))
		{
			It.Value()->RemoveFromParent();
			It.RemoveCurrent();
		}
	}
}

void UGeoAreaMarkerLayer::Refresh(const UGeoAreaEditorModel& Model, const FString& Key)
{
	if (const TObjectPtr<UGeoAreaMarkerWidget>* Marker = Markers.Find(Key))
	{
		(*Marker)->Show(LookOf(Model, Key));
	}
}

void UGeoAreaMarkerLayer::RefreshAll(const UGeoAreaEditorModel& Model)
{
	for (const auto& Pair : Markers)
	{
		Pair.Value->Show(LookOf(Model, Pair.Key));
	}
}

UGeoAreaMarkerWidget* UGeoAreaMarkerLayer::Make(const UGeoAreaEditorModel& Model, const FString& Key)
{
	UGeoAreaMarkerWidget* Marker = CreateWidget<UGeoAreaMarkerWidget>(Owner, MarkerClass);
	Marker->Setup(Key, OnPicked);
	UCanvasPanelSlot* CanvasSlot = Canvas->AddChildToCanvas(Marker);
	CanvasSlot->SetAutoSize(true);
	CanvasSlot->SetAnchors(FAnchors(0.f, 0.f));
	CanvasSlot->SetAlignment(TipAlignment);
	Markers.Add(Key, Marker);
	Marker->Show(LookOf(Model, Key));
	return Marker;
}

void UGeoAreaMarkerLayer::Place(const UGeoAreaEditorModel& Model, const IGeoGlobeProjector& Projector, float ViewportScale)
{
	if (!MarkerClass || !Canvas || !Owner)
	{
		return;
	}
	const FGeoAreaEditorStyle& Style = UGeoAreaEditorSettings::Get().Style;
	for (const FGeoTrainingArea& Area : Model.GetItems())
	{
		const FString Key = Area.Key();
		const TObjectPtr<UGeoAreaMarkerWidget>* Found = Markers.Find(Key);
		if (!Area.bHasLocation)
		{
			if (Found)
			{
				(*Found)->SetVisibility(ESlateVisibility::Collapsed);
			}
			continue;
		}
		UGeoAreaMarkerWidget* Marker = Found ? Found->Get() : Make(Model, Key);
		FVector2D Px;
		if (!Projector.GeoToPixel(Area.Center(), Px))
		{
			Marker->SetVisibility(ESlateVisibility::Collapsed);  // behind the globe or behind the camera
			continue;
		}
		Marker->SetVisibility(ESlateVisibility::Visible);
		if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Marker->Slot))
		{
			CanvasSlot->SetPosition(Px / ViewportScale);
			CanvasSlot->SetZOrder(Key == Model.GetSelectedKey() ? Style.SelectedMarkerZ : (Area.bDraft ? Style.DraftMarkerZ : Style.SavedMarkerZ));
		}
	}
}

FString UGeoAreaMarkerLayer::DescribeName(const FString& Key) const
{
	const TObjectPtr<UGeoAreaMarkerWidget>* Marker = Markers.Find(Key);
	return Marker ? (*Marker)->GetShownName() : FString(NoMarker);
}

TMap<FString, bool> UGeoAreaMarkerLayer::DescribeVisible() const
{
	TMap<FString, bool> Out;
	for (const auto& Pair : Markers)
	{
		if (Pair.Value->GetVisibility() != ESlateVisibility::Collapsed)
		{
			Out.Add(Pair.Key, Pair.Value->IsDimmed());
		}
	}
	return Out;
}
