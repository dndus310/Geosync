#pragma once

#include "CoreMinimal.h"
#include "Blueprint/UserWidget.h"
#include "GeoAreaEditorModel.h"
#include "GeoAreaEditorWidgets.generated.h"

class AGeoAreaEditorPawn;
class UBorder;
class UButton;
class UCanvasPanel;
class UEditableTextBox;
class UGeoAreaServerSubsystem;
class UScrollBox;
class UTextBlock;

/**
 * The C++ parents of the area editor's Widget Blueprints. The layout comes from Design/AreaEditor.dwocanvas.json
 * through DwoCanvas (canvas-import makes WBP_AreaEditor, WBP_AreaListItem, WBP_AreaMarker under /Game/UI/AreaEditor
 * with these classes as parents); the behaviour is here. Widget names in the design match the BindWidget fields.
 */

DECLARE_DELEGATE_OneParam(FOnGeoAreaPicked, const FString& /*Key*/);

/** One row of the left list. */
UCLASS(Abstract)
class GEOSYNC50_API UGeoAreaListItemWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(const FString& InKey, FOnGeoAreaPicked InOnPicked);
	void Show(const FString& Name, bool bDraft, bool bSelected);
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
class GEOSYNC50_API UGeoAreaMarkerWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	void Setup(const FString& InKey, FOnGeoAreaPicked InOnPicked);
	/** Saved = active (full opacity), draft = dimmed (40%), selected = highlighted and drawn last. */
	void Show(const FString& Name, bool bDraft, bool bSelected);
	const FString& GetKey() const { return Key; }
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

/** The whole area editor screen. */
UCLASS(Abstract)
class GEOSYNC50_API UGeoAreaEditorWidget : public UUserWidget
{
	GENERATED_BODY()

public:
	/** Called by the controller after CreateWidget. */
	void Init(AGeoAreaEditorPawn* InPawn, TSubclassOf<UGeoAreaListItemWidget> InItemClass, TSubclassOf<UGeoAreaMarkerWidget> InMarkerClass);

	UGeoAreaEditorModel* GetModel() const { return Model; }
	bool IsListLoaded() const { return bListLoaded; }
	/** The first list request has an answer: the list, or that the server cannot be reached. */
	bool HasListAnswer() const { return bListLoaded || bListFailed; }
	/** What the detail panel says under the buttons (why 생성하기 is off, for a draft). */
	FString GetDetailNotice() const;
	bool IsBusy() const { return bRequestInFlight; }
	bool IsDetailOpen() const { return bDetailOpen; }
	bool IsDetailSliding() const { return SlideAlpha != (bDetailOpen ? 1.f : 0.f); }
	bool IsDragMode() const { return bDragMode; }
	FString GetPrimaryLabel() const;
	bool IsPrimaryEnabled() const;
	FString GetToast() const;

	// --- What the buttons do (also called by the -geoarea* test options) ---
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

	/** Viewport pixels <-> ground (WGS84 ellipsoid). */
	bool ScreenToGeo(const FVector2D& Px, double& OutLat, double& OutLon) const;
	bool GeoToScreen(double Lat, double Lon, FVector2D& OutPx) const;

	/** Name shown by the list row, the name box and the marker of the selected item (for the E-7 check). */
	FString DescribeShownNames(const FString& Key) const;
	/** Marker widgets currently drawn: key -> dimmed. */
	TMap<FString, bool> DescribeVisibleMarkers() const;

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

	void OnModelChanged(EGeoAreaChange What, const FString& Key);
	void RebuildList();
	void RefreshRow(const FString& Key);
	void RefreshDetail();
	void RefreshButtons();
	void OpenDetail();
	void CloseDetail();
	void ShowToast(const FText& Text, float Seconds = 3.f);
	void ShowConfirm(EConfirm What, const FText& Text, const FText& YesText);
	void Poll();
	void RequestList(bool bForce);
	void CommitRename();
	void FinishRectangle(const FVector2D& FromPx, const FVector2D& ToPx);
	enum class ERectFit : uint8 { Ok, OffGlobe, BadPlace };
	/** Ground bounds and size of a screen rectangle (8 edge samples and the centre). */
	ERectFit MeasureRect(const FVector2D& FromPx, const FVector2D& ToPx, double& OutCLat, double& OutCLon,
		double& OutSouth, double& OutWest, double& OutNorth, double& OutEast, double& OutNsM, double& OutEwM) const;
	void UpdateMarkers();
	void SetDragRectVisual(const FVector2D& FromPx, const FVector2D& ToPx, bool bVisible);
	float ViewportScale() const;
	FVector2D EventToPx(const FGeometry& Geometry, const FPointerEvent& Event) const;
	bool IsFacing(double Lat, double Lon) const;
	/** The outermost widget DwoCanvas made for a bound frame (its background wrapper included). */
	UWidget* Shell(UWidget* Widget) const;

	UPROPERTY(Transient) TObjectPtr<UGeoAreaEditorModel> Model;
	UPROPERTY(Transient) TObjectPtr<AGeoAreaEditorPawn> Pawn;
	UPROPERTY(Transient) TObjectPtr<UGeoAreaServerSubsystem> Server;
	// UPROPERTY: in a packaged game nothing else holds these Widget Blueprint classes until a row or marker exists,
	// so the first garbage collection freed them and the next CreateWidget (or the TSubclassOf check) crashed.
	UPROPERTY(Transient) TSubclassOf<UGeoAreaListItemWidget> ItemClass;
	UPROPERTY(Transient) TSubclassOf<UGeoAreaMarkerWidget> MarkerClass;
	UPROPERTY(Transient) TMap<FString, TObjectPtr<UGeoAreaListItemWidget>> Rows;
	UPROPERTY(Transient) TMap<FString, TObjectPtr<UGeoAreaMarkerWidget>> Markers;

	UPROPERTY(Transient, VisibleInstanceOnly, Category = "State") bool bListLoaded = false;
	UPROPERTY(Transient, VisibleInstanceOnly, Category = "State") bool bRequestInFlight = false;
	bool bPollInFlight = false;
	bool bListFailed = false;  // the last list request got no answer
	UPROPERTY(Transient, VisibleInstanceOnly, Category = "State") bool bConnectionLost = false;
	double NextPollTime = 0.0;
	UPROPERTY(Transient, VisibleInstanceOnly, Category = "State") bool bDetailOpen = false;
	UPROPERTY(Transient, VisibleInstanceOnly, Category = "State") float SlideAlpha = 0.f;
	UPROPERTY(Transient, VisibleInstanceOnly, Category = "State") bool bDragMode = false;
	bool bOrbiting = false;  // left drag: the ground under the cursor follows it
	bool bTurning = false;   // right, middle or Ctrl+left drag: heading and tilt
	FKey PressButton;
	/** Live size label while drawing a rectangle. */
	FText RectSizeText;
	bool bRectSizeOk = true;
	bool bDrawingRect = false;
	bool bSuppressNameEvent = false;
	FVector2D PressPx = FVector2D::ZeroVector;
	FVector2D LastPx = FVector2D::ZeroVector;
	double ToastUntil = 0.0;
	EConfirm Confirm = EConfirm::None;
	/** Set when the open item was deleted on another PC: the panel says so and its buttons are off. */
	UPROPERTY(Transient, VisibleInstanceOnly, Category = "State") FString RemovedKey;
	FString Today;
	FString Author;
};
