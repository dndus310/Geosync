#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "UObject/ScriptInterface.h"
#include "GeoAreaEditorInterfaces.h"
#include "GeoAreaEditorModel.h"
#include "GeoAreaItemWidgets.h"
#include "GeoGlobePointerTools.h"
#include "GeoAreaEditorWidgets.generated.h"

class FGeoAreaRectangle;
class UButton;
class UCanvasPanel;
class UEditableTextBox;
class UGeoAreaCatalog;
class UGeoAreaMarkerLayer;
class UScrollBox;
class UTextBlock;
enum class EGeoAreaNotice : uint8;

/** Everything the area editor's screen works with. The player controller puts it together. */
struct FGeoAreaEditorScreenParts
{
	/** The areas and what can be done with them. */
	TObjectPtr<UGeoAreaCatalog> Catalog;
	TScriptInterface<IGeoGlobeCamera> Camera;
	TScriptInterface<IGeoGlobeProjector> Projector;
	TScriptInterface<IGeoAreaEditorNavigator> Navigator;
	TSubclassOf<UGeoAreaListItemWidget> ItemClass;
	TSubclassOf<UGeoAreaMarkerWidget> MarkerClass;
};

/**
 * The whole area editor screen: the C++ parent of WBP_AreaEditor (made by DwoCanvas from
 * Design/AreaEditor.dwocanvas.json; widget names in the design match the BindWidget fields).
 *
 * A view: it shows what UGeoAreaCatalog holds and allows, forwards button presses to it, and turns the mouse
 * into camera moves (IGeoGlobeCamera, through pointer tools) or a rectangle (FGeoAreaRectangle). It knows the
 * pawn, the player controller and the server only as interfaces.
 */
UCLASS(Abstract)
class GEOSYNC50_API UGeoAreaEditorWidget : public UUserWidget, public IGeoRectangleSink
{
	GENERATED_BODY()

public:
	/** Called by the controller after CreateWidget. */
	void Init(const FGeoAreaEditorScreenParts& Parts);

	UGeoAreaCatalog* GetCatalog() const { return Catalog; }
	UGeoAreaEditorModel* GetModel() const;
	bool IsDetailOpen() const { return bDetailOpen; }
	bool IsDetailSliding() const { return SlideAlpha != (bDetailOpen ? 1.f : 0.f); }
	bool IsDragMode() const { return bDragMode; }
	/** What the detail panel says under the buttons (why 생성하기 is off, for a draft). */
	FString GetDetailNotice() const;
	FString GetPrimaryLabel() const;
	bool IsPrimaryEnabled() const;
	FString GetToast() const;

	// --- What the buttons do (also called by the scripted test, GeoAreaEditorScript) ---
	void PressCreate();
	void PressPrimary();
	void PressDelete();
	void PressConfirmYes();
	void PressConfirmNo();
	void PressDragToggle();
	void PressCloseDetail();
	void PressBack();
	void PressRefresh();
	void PickArea(const FString& Key);
	/** Types a name into the name box as if typed (fires the same change handler). */
	void TypeName(const FString& Name, bool bCommit);
	/** A whole rectangle drag in viewport pixels, through the same code as the mouse. */
	bool DragRectangle(const FVector2D& FromPx, const FVector2D& ToPx);
	/** One mouse wheel step at a viewport pixel, as the wheel handler does (tests). */
	void WheelAt(const FVector2D& Px, float Delta);
	/** A left-button drag of the globe from one viewport pixel to another in Steps moves, as the mouse does (tests). */
	void GrabDrag(const FVector2D& FromPx, const FVector2D& ToPx, int32 Steps);
	/** Shows (or ends) a rectangle being drawn from FromPx to ToPx, as a held mouse button does, with its live size label (tests). */
	void PreviewRect(const FVector2D& FromPx, const FVector2D& ToPx, bool bShow);
	/** The size readout shown while drawing a rectangle from FromPx to ToPx (tests and the live label). */
	FText DescribeRectSize(const FVector2D& FromPx, const FVector2D& ToPx, bool& bOutOk) const;

	/** Name shown by the list row, the name box and the marker of an item (for the E-7 check). */
	FString DescribeShownNames(const FString& Key) const;
	/** Marker widgets currently drawn: key -> dimmed. */
	TMap<FString, bool> DescribeVisibleMarkers() const;

	// IGeoRectangleSink
	virtual void RectangleDrawn(const FVector2D& FromPx, const FVector2D& ToPx) override;
	virtual void RectangleFinished(const FVector2D& FromPx, const FVector2D& ToPx) override;
	virtual void RectangleCancelled() override;

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
	virtual void NativeTick(const FGeometry& MyGeometry, float InDeltaTime) override;
	virtual FReply NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent) override;
	virtual FReply NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent) override;
	virtual int32 NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
		FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const override;

	// Left panel
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UWidget> ListPanel;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UScrollBox> AreaList;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> ListStatusText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> CreateButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> BackButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> RefreshButton;

	// Right panel
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UWidget> DetailPanel;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> CloseDetailButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UEditableTextBox> NameInput;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> NameErrorText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> AuthorText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> CreatedText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> MgrsText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> LatText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> LonText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> DetailNoticeText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> DeleteButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> DragToggleButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> DragToggleText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> PrimaryButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> PrimaryButtonText;

	// Over the globe
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UCanvasPanel> MarkerLayer;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UWidget> DragRect;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UWidget> ToastBox;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> ToastText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> CursorText;

	// Confirm dialog (delete, leaving with drafts)
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UWidget> ConfirmBox;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> ConfirmText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> ConfirmYesButton;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UTextBlock> ConfirmYesText;
	UPROPERTY(meta = (BindWidget)) TObjectPtr<UButton> ConfirmNoButton;

private:
	enum class EConfirm : uint8 { None, Delete, Leave };

	UFUNCTION() void OnCreateClicked() { PressCreate(); }
	UFUNCTION() void OnPrimaryClicked() { PressPrimary(); }
	UFUNCTION() void OnDeleteClicked() { PressDelete(); }
	UFUNCTION() void OnConfirmYesClicked() { PressConfirmYes(); }
	UFUNCTION() void OnConfirmNoClicked() { PressConfirmNo(); }
	UFUNCTION() void OnDragToggleClicked() { PressDragToggle(); }
	UFUNCTION() void OnCloseDetailClicked() { PressCloseDetail(); }
	UFUNCTION() void OnBackClicked() { PressBack(); }
	UFUNCTION() void OnRefreshClicked() { PressRefresh(); }
	UFUNCTION() void OnNameChanged(const FText& Text);
	UFUNCTION() void OnNameCommitted(const FText& Text, ETextCommit::Type CommitMethod);

	// Catalog -> screen
	void HandleAreasChanged(EGeoAreaChange What, const FString& Key);
	void HandleStateChanged();
	void HandleNotice(EGeoAreaNotice Kind, const FText& Text);
	void RebuildList();
	void RefreshRow(const FString& Key);
	void RefreshDetail();
	void RefreshButtons();
	void RefreshStatus();

	void OpenDetail();
	void CloseDetail();
	void ShowToast(const FText& Text, float Seconds);
	void ShowConfirm(EConfirm What, const FText& Text, const FText& YesText);
	bool IsConfirmOpen() const;
	void LeaveForLobby();

	FGeoAreaRectangle MakeRectangle() const;
	void FinishRectangle(const FVector2D& FromPx, const FVector2D& ToPx);
	void SetDragRectVisual(const FVector2D& FromPx, const FVector2D& ToPx, bool bVisible);
	void EndTool(bool bCancel, const FVector2D& Px);

	void TickSlide(float DeltaSeconds);
	void TickToast();
	void TickRectLabel();
	void ShowCursorReadout(const FVector2D& Px);

	float ViewportScale() const;
	FVector2D EventToPx(const FGeometry& Geometry, const FPointerEvent& Event) const;
	/** Whether a screen position is on one of the panels (their background stops clicks on the globe). */
	bool IsOverPanel(const FVector2D& ScreenPosition) const;
	/** The outermost widget DwoCanvas made for a bound frame (its background wrapper included). */
	UWidget* Shell(UWidget* Widget) const;

	UPROPERTY(Transient) TObjectPtr<UGeoAreaCatalog> Catalog;
	UPROPERTY(Transient) TScriptInterface<IGeoGlobeCamera> Camera;
	UPROPERTY(Transient) TScriptInterface<IGeoGlobeProjector> Projector;
	UPROPERTY(Transient) TScriptInterface<IGeoAreaEditorNavigator> Navigator;
	UPROPERTY(Transient) TObjectPtr<UGeoAreaMarkerLayer> Markers;
	// UPROPERTY: in a packaged game nothing else holds this Widget Blueprint class until a row exists, so the
	// first garbage collection freed it and the next CreateWidget (or the TSubclassOf check) crashed.
	UPROPERTY(Transient) TSubclassOf<UGeoAreaListItemWidget> ItemClass;
	UPROPERTY(Transient) TMap<FString, TObjectPtr<UGeoAreaListItemWidget>> Rows;

	UPROPERTY(Transient, VisibleInstanceOnly, Category = "State") bool bDetailOpen = false;
	UPROPERTY(Transient, VisibleInstanceOnly, Category = "State") float SlideAlpha = 0.f;
	UPROPERTY(Transient, VisibleInstanceOnly, Category = "State") bool bDragMode = false;

	/** The gesture in progress (button down until up). */
	TSharedPtr<FGeoPointerTool> ActiveTool;
	FKey PressButton;

	/** The rectangle being drawn, and its live size label. */
	bool bDrawingRect = false;
	FVector2D RectFromPx = FVector2D::ZeroVector;
	FVector2D RectToPx = FVector2D::ZeroVector;
	FText RectSizeText;
	bool bRectSizeOk = true;

	bool bSuppressNameEvent = false;
	double ToastUntil = 0.0;
	EConfirm Confirm = EConfirm::None;
};
