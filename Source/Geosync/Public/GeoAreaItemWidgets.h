#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GeoAreaItemWidgets.generated.h"

class UButton;
class UGeoAreaEditorModel;
class UTextBlock;

/**
 * The C++ parents of the area editor's small Widget Blueprints. The layout comes from Design/AreaEditor.dwocanvas.json
 * through DwoCanvas (canvas-import makes WBP_AreaListItem and WBP_AreaMarker under /Game/UI/AreaEditor with these
 * classes as parents); the behaviour is here. Widget names in the design match the BindWidget fields.
 */

DECLARE_DELEGATE_OneParam(FOnGeoAreaPicked, const FString& /*Key*/);

/** How one area is shown by its row and its marker. */
struct FGeoAreaLook
{
	FString Name;
	bool bDraft = false;
	bool bSelected = false;
};

namespace GeoAreaWidgets
{
	/**
	 * Recolours a DwoCanvas button (an sRGB colour, as in the design file). Its state brushes carry the design
	 * colour, so the background tint (a multiply) cannot lighten a dark fill: the brushes themselves get the colour.
	 */
	GEOSYNC_API void PaintButton(UButton* Button, const FColor& Color);

	/** How the list row and the marker of one area look now (its shown name, draft or not, selected or not). */
	GEOSYNC_API FGeoAreaLook LookOf(const UGeoAreaEditorModel& Model, const FString& Key);
}

/** One row of the left list. */
UCLASS(Abstract)
class GEOSYNC_API UGeoAreaListItemWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(const FString& InKey, FOnGeoAreaPicked InOnPicked);
	void Show(const FGeoAreaLook& Look);
	const FString& GetKey() const { return Key; }
	FString GetShownName() const;

protected:
	virtual void NativeConstruct() override;

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> ItemButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> ItemName;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> ItemState;

private:
	UFUNCTION() void HandleClicked();

	FString Key;
	FOnGeoAreaPicked OnPicked;
};

/** A marker on the globe: speech-bubble icon and the area's name. */
UCLASS(Abstract)
class GEOSYNC_API UGeoAreaMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(const FString& InKey, FOnGeoAreaPicked InOnPicked);
	/** Saved = active (full opacity), draft = dimmed, selected = highlighted and drawn last. */
	void Show(const FGeoAreaLook& Look);
	const FString& GetKey() const { return Key; }
	/** The full name (the label may be shortened with an ellipsis). */
	FString GetShownName() const;
	bool IsDimmed() const { return bDimmed; }

protected:
	virtual void NativeConstruct() override;

	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> MarkerButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> MarkerName;
	/** Border or Image, whichever the design made: tinted by state. */
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UWidget> MarkerIcon;

private:
	UFUNCTION() void HandleClicked();

	FString Key;
	FOnGeoAreaPicked OnPicked;
	bool bDimmed = false;
};
