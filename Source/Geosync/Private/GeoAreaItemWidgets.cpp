#include "GeoAreaItemWidgets.h"

#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/Image.h"
#include "Components/TextBlock.h"
#include "GeoAreaEditorModel.h"
#include "GeoAreaEditorSettings.h"

#define LOCTEXT_NAMESPACE "GeoAreaEditor"

namespace
{
	const TCHAR* const Ellipsis = TEXT("…");

	FLinearColor Scaled(const FLinearColor& Color, float Scale)
	{
		return FLinearColor(FMath::Min(Color.R * Scale, 1.f), FMath::Min(Color.G * Scale, 1.f), FMath::Min(Color.B * Scale, 1.f), Color.A);
	}
}

FGeoAreaLook GeoAreaWidgets::LookOf(const UGeoAreaEditorModel& Model, const FString& Key)
{
	const FGeoTrainingArea* Area = Model.Find(Key);
	return FGeoAreaLook{Model.ShownName(Key), Area && Area->bDraft, Key == Model.GetSelectedKey()};
}

void GeoAreaWidgets::PaintButton(UButton* Button, const FColor& Color)
{
	const FGeoAreaEditorStyle& Look = UGeoAreaEditorSettings::Get().Style;
	const FLinearColor Normal = FLinearColor::FromSRGBColor(Color);
	FButtonStyle Style = Button->GetStyle();
	Style.Normal.TintColor = FSlateColor(Normal);
	Style.Hovered.TintColor = FSlateColor(Scaled(Normal, Look.HoveredScale));
	Style.Pressed.TintColor = FSlateColor(Scaled(Normal, Look.PressedScale));
	Button->SetStyle(Style);
}

// ---------------------------------------------------------------- list row

void UGeoAreaListItemWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (ItemButton)
	{
		ItemButton->OnClicked.AddUniqueDynamic(this, &UGeoAreaListItemWidget::HandleClicked);
	}
}

void UGeoAreaListItemWidget::Setup(const FString& InKey, FOnGeoAreaPicked InOnPicked)
{
	Key = InKey;
	OnPicked = MoveTemp(InOnPicked);
}

void UGeoAreaListItemWidget::Show(const FGeoAreaLook& Look)
{
	const FGeoAreaEditorStyle& Style = UGeoAreaEditorSettings::Get().Style;
	ItemName->SetText(FText::FromString(Look.Name));
	ItemState->SetText(Look.bDraft ? LOCTEXT("Unsaved", "저장 안 됨") : FText::GetEmpty());
	ItemState->SetVisibility(Look.bDraft ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	GeoAreaWidgets::PaintButton(ItemButton, Look.bSelected ? Style.RowSelected : Style.RowNormal);
}

FString UGeoAreaListItemWidget::GetShownName() const
{
	return ItemName ? ItemName->GetText().ToString() : FString();
}

void UGeoAreaListItemWidget::HandleClicked()
{
	OnPicked.ExecuteIfBound(Key);
}

// ---------------------------------------------------------------- marker

void UGeoAreaMarkerWidget::NativeConstruct()
{
	Super::NativeConstruct();
	if (MarkerButton)
	{
		MarkerButton->OnClicked.AddUniqueDynamic(this, &UGeoAreaMarkerWidget::HandleClicked);
	}
}

void UGeoAreaMarkerWidget::Setup(const FString& InKey, FOnGeoAreaPicked InOnPicked)
{
	Key = InKey;
	OnPicked = MoveTemp(InOnPicked);
}

void UGeoAreaMarkerWidget::Show(const FGeoAreaLook& Look)
{
	const UGeoAreaEditorSettings& Settings = UGeoAreaEditorSettings::Get();
	const FGeoAreaEditorStyle& Style = Settings.Style;
	const int32 MaxChars = FMath::Max(Settings.Naming.MarkerMaxChars, 1);
	MarkerName->SetText(FText::FromString(Look.Name.Len() > MaxChars ? Look.Name.Left(MaxChars - 1) + Ellipsis : Look.Name));
	SetToolTipText(FText::FromString(Look.Name));
	bDimmed = Look.bDraft;
	SetRenderOpacity(Look.bDraft ? Style.MarkerDraftOpacity : 1.f);
	MarkerName->SetColorAndOpacity(FSlateColor(Look.bDraft ? Style.MarkerDraftText : FLinearColor::White));
	const FLinearColor Icon = Look.bSelected ? Style.MarkerSelected : (Look.bDraft ? Style.MarkerDraft : Style.MarkerActive);
	if (UBorder* AsBorder = Cast<UBorder>(MarkerIcon))
	{
		AsBorder->SetBrushColor(Icon);
	}
	else if (UImage* AsImage = Cast<UImage>(MarkerIcon))
	{
		AsImage->SetColorAndOpacity(Icon);
	}
}

FString UGeoAreaMarkerWidget::GetShownName() const
{
	return GetToolTipText().ToString();
}

void UGeoAreaMarkerWidget::HandleClicked()
{
	OnPicked.ExecuteIfBound(Key);
}

#undef LOCTEXT_NAMESPACE
