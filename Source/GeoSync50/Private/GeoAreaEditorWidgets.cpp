#include "GeoAreaEditorWidgets.h"

#include "Blueprint/WidgetLayoutLibrary.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "GeoAreaCatalog.h"
#include "GeoAreaEditorSettings.h"
#include "GeoAreaMarkerLayer.h"
#include "GeoAreaRectangle.h"
#include "GeoGlobeOverlayPainter.h"
#include "GeoMgrs.h"
#include "GeoMgrsLibrary.h"
#include "GeoSyncLog.h"
#include "HAL/PlatformTime.h"

#define LOCTEXT_NAMESPACE "GeoAreaEditor"

namespace
{
	constexpr int32 DetailDecimals = 6;   // latitude and longitude in the detail panel
	constexpr int32 CursorDecimals = 5;   // the readout under the cursor
	constexpr float SlideEasePower = 3.f; // ease-out of the detail panel's slide
	const TCHAR* const NoValue = TEXT("—");

	FText Degrees(double Value, int32 Decimals)
	{
		FNumberFormattingOptions Options = FNumberFormattingOptions::DefaultNoGrouping();
		Options.MinimumFractionalDigits = Options.MaximumFractionalDigits = Decimals;
		return FText::AsNumber(Value, &Options);
	}

	FGeoAreaLook LookOf(const UGeoAreaEditorModel& Model, const FString& Key)
	{
		const FGeoTrainingArea* Area = Model.Find(Key);
		return FGeoAreaLook{Model.ShownName(Key), Area && Area->bDraft, Key == Model.GetSelectedKey()};
	}
}

UWidget* UGeoAreaEditorWidget::Shell(UWidget* Widget) const
{
	// DwoCanvas puts a bound frame's background in a wrapper (ListPanel_Bg: Border > ListPanel: VerticalBox).
	// Hiding or sliding must move the whole frame, so climb to the child of the root panel.
	UWidget* Root = GetRootWidget();
	while (Widget && Widget->GetParent() && Widget->GetParent() != Root)
	{
		Widget = Widget->GetParent();
	}
	return Widget;
}

UGeoAreaEditorModel* UGeoAreaEditorWidget::GetModel() const
{
	return Catalog ? Catalog->GetModel() : nullptr;
}

void UGeoAreaEditorWidget::NativeConstruct()
{
	Super::NativeConstruct();
	// The screen itself takes the clicks that reach the globe; the panels stop clicks on their background.
	SetVisibility(ESlateVisibility::Visible);
	SetIsFocusable(true);
	ListPanel->SetVisibility(ESlateVisibility::Visible);
	Shell(DetailPanel)->SetVisibility(ESlateVisibility::Collapsed);
	MarkerLayer->SetVisibility(ESlateVisibility::SelfHitTestInvisible);
	DragRect->SetVisibility(ESlateVisibility::Collapsed);
	Shell(ToastBox)->SetVisibility(ESlateVisibility::Collapsed);
	Shell(ConfirmBox)->SetVisibility(ESlateVisibility::Collapsed);
	CursorText->SetText(FText::GetEmpty());
	RefreshButton->SetVisibility(ESlateVisibility::Collapsed);

	CreateButton->OnClicked.AddUniqueDynamic(this, &UGeoAreaEditorWidget::OnCreateClicked);
	PrimaryButton->OnClicked.AddUniqueDynamic(this, &UGeoAreaEditorWidget::OnPrimaryClicked);
	DeleteButton->OnClicked.AddUniqueDynamic(this, &UGeoAreaEditorWidget::OnDeleteClicked);
	ConfirmYesButton->OnClicked.AddUniqueDynamic(this, &UGeoAreaEditorWidget::OnConfirmYesClicked);
	ConfirmNoButton->OnClicked.AddUniqueDynamic(this, &UGeoAreaEditorWidget::OnConfirmNoClicked);
	DragToggleButton->OnClicked.AddUniqueDynamic(this, &UGeoAreaEditorWidget::OnDragToggleClicked);
	CloseDetailButton->OnClicked.AddUniqueDynamic(this, &UGeoAreaEditorWidget::OnCloseDetailClicked);
	BackButton->OnClicked.AddUniqueDynamic(this, &UGeoAreaEditorWidget::OnBackClicked);
	RefreshButton->OnClicked.AddUniqueDynamic(this, &UGeoAreaEditorWidget::OnRefreshClicked);
	NameInput->OnTextChanged.AddUniqueDynamic(this, &UGeoAreaEditorWidget::OnNameChanged);
	NameInput->OnTextCommitted.AddUniqueDynamic(this, &UGeoAreaEditorWidget::OnNameCommitted);
}

void UGeoAreaEditorWidget::NativeDestruct()
{
	if (Catalog)
	{
		Catalog->OnAreasChanged.RemoveAll(this);
		Catalog->OnStateChanged.RemoveAll(this);
		Catalog->OnNotice.RemoveAll(this);
	}
	Super::NativeDestruct();
}

void UGeoAreaEditorWidget::Init(const FGeoAreaEditorScreenParts& Parts)
{
	Catalog = Parts.Catalog;
	Camera = Parts.Camera;
	Projector = Parts.Projector;
	Navigator = Parts.Navigator;
	ItemClass = Parts.ItemClass;
	Markers = NewObject<UGeoAreaMarkerLayer>(this);
	Markers->Init(this, MarkerLayer, Parts.MarkerClass, FOnGeoAreaPicked::CreateUObject(this, &UGeoAreaEditorWidget::PickArea));

	Catalog->OnAreasChanged.AddUObject(this, &UGeoAreaEditorWidget::HandleAreasChanged);
	Catalog->OnStateChanged.AddUObject(this, &UGeoAreaEditorWidget::HandleStateChanged);
	Catalog->OnNotice.AddUObject(this, &UGeoAreaEditorWidget::HandleNotice);
	RebuildList();
	RefreshStatus();
	RefreshDetail();
}

// ---------------------------------------------------------------- catalog -> screen

void UGeoAreaEditorWidget::HandleAreasChanged(EGeoAreaChange What, const FString& Key)
{
	const UGeoAreaEditorModel& Model = *GetModel();
	switch (What)
	{
	case EGeoAreaChange::List:
		RebuildList();
		RefreshDetail();
		break;
	case EGeoAreaChange::Name:
	case EGeoAreaChange::Item:
		RefreshRow(Key);
		Markers->Refresh(Model, Key);
		if (Key == Model.GetSelectedKey())
		{
			RefreshDetail();
		}
		break;
	case EGeoAreaChange::Location:
		if (Key == Model.GetSelectedKey())
		{
			RefreshDetail();
		}
		break;
	case EGeoAreaChange::Selection:
		for (const auto& Pair : Rows)
		{
			RefreshRow(Pair.Key);
		}
		Markers->RefreshAll(Model);
		RefreshDetail();
		if (Model.GetSelectedKey().IsEmpty())
		{
			CloseDetail();  // nothing left to show
		}
		break;
	}
}

void UGeoAreaEditorWidget::HandleStateChanged()
{
	RefreshStatus();
	RefreshButtons();
}

void UGeoAreaEditorWidget::HandleNotice(EGeoAreaNotice Kind, const FText& Text)
{
	if (Kind == EGeoAreaNotice::NameError)
	{
		NameErrorText->SetText(Text);
	}
	else
	{
		ShowToast(Text, UGeoAreaEditorSettings::Get().Timing.ToastSeconds);
	}
}

void UGeoAreaEditorWidget::RefreshStatus()
{
	ListStatusText->SetText(Catalog->GetListStatus());
	RefreshButton->SetVisibility(Catalog->OffersRetry() ? ESlateVisibility::Visible : ESlateVisibility::Collapsed);
}

void UGeoAreaEditorWidget::RebuildList()
{
	const UGeoAreaEditorModel& Model = *GetModel();
	AreaList->ClearChildren();
	TMap<FString, TObjectPtr<UGeoAreaListItemWidget>> Old = MoveTemp(Rows);
	Rows.Reset();
	for (const FGeoTrainingArea& Area : Model.GetItems())
	{
		const FString Key = Area.Key();
		UGeoAreaListItemWidget* Row = nullptr;
		if (TObjectPtr<UGeoAreaListItemWidget>* Existing = Old.Find(Key))
		{
			Row = *Existing;
		}
		else if (ItemClass)
		{
			Row = CreateWidget<UGeoAreaListItemWidget>(this, ItemClass);
			Row->Setup(Key, FOnGeoAreaPicked::CreateUObject(this, &UGeoAreaEditorWidget::PickArea));
		}
		if (Row)
		{
			AreaList->AddChild(Row);
			Rows.Add(Key, Row);
			RefreshRow(Key);
		}
	}
	Markers->DropMissing(Model);
}

void UGeoAreaEditorWidget::RefreshRow(const FString& Key)
{
	if (TObjectPtr<UGeoAreaListItemWidget>* Row = Rows.Find(Key))
	{
		(*Row)->Show(LookOf(*GetModel(), Key));
	}
}

void UGeoAreaEditorWidget::RefreshDetail()
{
	const UGeoAreaEditorModel& Model = *GetModel();
	if (const FGeoTrainingArea* Area = Model.GetSelected())
	{
		const FString Key = Area->Key();
		const FString Shown = Model.ShownName(Key);
		if (NameInput->GetText().ToString() != Shown)
		{
			TGuardValue<bool> Guard(bSuppressNameEvent, true);
			NameInput->SetText(FText::FromString(Shown));
		}
		NameErrorText->SetText(Model.ValidateName(Key, Shown));
		AuthorText->SetText(FText::FromString(Area->Author.IsEmpty() ? NoValue : Area->Author));
		CreatedText->SetText(Catalog->DateOf(*Area));
		if (Area->bHasLocation)
		{
			MgrsText->SetText(FText::FromString(GeoMgrs::SpaceOut(Area->Mgrs)));
			LatText->SetText(Degrees(Area->CenterLat, DetailDecimals));
			LonText->SetText(Degrees(Area->CenterLon, DetailDecimals));
		}
		else
		{
			MgrsText->SetText(LOCTEXT("NoLocation", "사각 드래그로 위치를 정해 주세요"));
			LatText->SetText(FText::FromString(NoValue));
			LonText->SetText(FText::FromString(NoValue));
		}
	}
	// An item deleted elsewhere keeps what the panel showed; the buttons say why nothing works any more.
	RefreshButtons();
}

void UGeoAreaEditorWidget::RefreshButtons()
{
	const FGeoAreaEditorStyle& Style = UGeoAreaEditorSettings::Get().Style;
	const FGeoAreaActions Actions = Catalog->GetActions();
	PrimaryButton->SetIsEnabled(Actions.bCanSubmit);
	DeleteButton->SetIsEnabled(Actions.bCanDelete);
	DragToggleButton->SetIsEnabled(Actions.bCanDraw);
	NameInput->SetIsEnabled(Actions.bCanRename);
	CreateButton->SetIsEnabled(Actions.bCanAdd);
	if (Actions.bHasSelection)
	{
		PrimaryButtonText->SetText(Actions.SubmitLabel);
	}
	if (Actions.Notice.IsSet())
	{
		DetailNoticeText->SetText(Actions.Notice.GetValue());
		PrimaryButton->SetToolTipText(Actions.Notice.GetValue());
	}
	if (!Actions.bHasSelection || !Actions.bSubmitCreates)
	{
		bDragMode = false;  // only a draft is drawn
	}
	DragToggleText->SetText(bDragMode ? LOCTEXT("DragOn", "사각 드래그 켜짐") : LOCTEXT("DragOff", "사각 드래그"));
	GeoAreaWidgets::PaintButton(DragToggleButton, bDragMode ? Style.ToggleOn : Style.ToggleOff);
	SetCursor(bDragMode ? EMouseCursor::Crosshairs : EMouseCursor::Default);
}

// ---------------------------------------------------------------- panel slide, toast, confirm

void UGeoAreaEditorWidget::OpenDetail()
{
	if (bDetailOpen)
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: detail already open, contents switched"));
		return;
	}
	bDetailOpen = true;
	Shell(DetailPanel)->SetVisibility(ESlateVisibility::Visible);
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: detail slides in"));
}

void UGeoAreaEditorWidget::CloseDetail()
{
	if (!bDetailOpen)
	{
		return;
	}
	bDetailOpen = false;
	bDragMode = false;
	RefreshButtons();
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: detail slides out"));
}

void UGeoAreaEditorWidget::ShowToast(const FText& Text, float Seconds)
{
	ToastText->SetText(Text);
	Shell(ToastBox)->SetVisibility(ESlateVisibility::HitTestInvisible);
	ToastUntil = FPlatformTime::Seconds() + Seconds;
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: toast '%s'"), *Text.ToString());
}

void UGeoAreaEditorWidget::ShowConfirm(EConfirm What, const FText& Text, const FText& YesText)
{
	Confirm = What;
	ConfirmText->SetText(Text);
	ConfirmYesText->SetText(YesText);
	Shell(ConfirmBox)->SetVisibility(ESlateVisibility::Visible);
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: confirm '%s'"), *Text.ToString());
}

bool UGeoAreaEditorWidget::IsConfirmOpen() const
{
	return Shell(ConfirmBox)->GetVisibility() != ESlateVisibility::Collapsed;
}

FString UGeoAreaEditorWidget::GetToast() const
{
	return Shell(ToastBox)->GetVisibility() == ESlateVisibility::Collapsed ? FString() : ToastText->GetText().ToString();
}

bool UGeoAreaEditorWidget::IsPrimaryEnabled() const
{
	return PrimaryButton->GetIsEnabled();
}

FString UGeoAreaEditorWidget::GetDetailNotice() const
{
	return DetailNoticeText ? DetailNoticeText->GetText().ToString() : FString();
}

FString UGeoAreaEditorWidget::GetPrimaryLabel() const
{
	return PrimaryButtonText->GetText().ToString();
}

// ---------------------------------------------------------------- buttons

void UGeoAreaEditorWidget::PressCreate()
{
	if (!Catalog->AddDraft().IsEmpty())
	{
		OpenDetail();
	}
}

void UGeoAreaEditorWidget::PickArea(const FString& Key)
{
	const FGeoTrainingArea* Area = GetModel()->Find(Key);
	if (!Area)
	{
		return;
	}
	Catalog->Select(Key);
	OpenDetail();
	if (Area->bHasLocation && Camera)
	{
		// A height that shows the whole area.
		const UGeoAreaEditorSettings& Settings = UGeoAreaEditorSettings::Get();
		const double AltitudeM = FMath::Clamp(GeoEllipsoid::LongerSideOf(Area->Bounds()) * Settings.Focus.ExtentFactor,
			Settings.Focus.MinAltitudeM, Settings.Focus.MaxAltitudeM);
		Camera->FlyTo(Area->Center(), AltitudeM, Settings.Timing.PickFlySeconds);
	}
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: picked %s '%s'"), *Key, *GetModel()->ShownName(Key));
}

void UGeoAreaEditorWidget::PressPrimary()
{
	const FGeoAreaActions Actions = Catalog->GetActions();
	if (!Actions.bCanSubmit)
	{
		return;
	}
	if (Actions.bSubmitCreates)
	{
		Catalog->CreateSelected();
		return;
	}
	const FGeoTrainingArea* Area = GetModel()->GetSelected();
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: edit %s '%s'"), *Area->Id, *Area->Name);
	if (!Navigator || !Navigator->OpenTerrainEditor(Area->Id))
	{
		ShowToast(LOCTEXT("NoTerrainLevel", "지형편집레벨은 아직 준비되지 않았습니다."), UGeoAreaEditorSettings::Get().Timing.ToastSeconds);
	}
}

void UGeoAreaEditorWidget::PressDelete()
{
	if (!Catalog->GetActions().bCanDelete)
	{
		return;
	}
	if (!Catalog->DeleteNeedsConfirm())
	{
		Catalog->DeleteSelected();
		return;
	}
	ShowConfirm(EConfirm::Delete,
		FText::Format(LOCTEXT("ConfirmDelete", "'{0}'을(를) 삭제할까요? 되돌릴 수 없습니다."), FText::FromString(GetModel()->GetSelected()->Name)),
		LOCTEXT("DeleteYes", "삭제"));
}

void UGeoAreaEditorWidget::PressConfirmNo()
{
	Confirm = EConfirm::None;
	Shell(ConfirmBox)->SetVisibility(ESlateVisibility::Collapsed);
}

void UGeoAreaEditorWidget::PressConfirmYes()
{
	const EConfirm What = Confirm;
	PressConfirmNo();
	if (What == EConfirm::Leave)
	{
		LeaveForLobby();
	}
	else if (What == EConfirm::Delete && Catalog->DeleteNeedsConfirm())
	{
		Catalog->DeleteSelected();
	}
}

void UGeoAreaEditorWidget::PressDragToggle()
{
	if (!Catalog->GetActions().bCanDraw)
	{
		return;
	}
	bDragMode = !bDragMode;
	RectangleCancelled();
	RefreshButtons();
	if (bDragMode)
	{
		// From too far or too near an allowed rectangle cannot be drawn on screen: go to a height where it can
		// (the centre of the screen stays).
		const UGeoAreaEditorSettings& Settings = UGeoAreaEditorSettings::Get();
		const FGeoAreaRectRules& Rules = Settings.Rectangle;
		if (Camera && (Camera->GetAltitudeM() > Rules.DrawAltitudeMaxM || Camera->GetAltitudeM() < Rules.DrawAltitudeMinM))
		{
			Camera->FlyTo(Camera->GetTarget(), Rules.DrawAltitudeM);
		}
		if (Projector)
		{
			ShowToast(MakeRectangle().DrawHint(), Settings.Timing.LongToastSeconds);
		}
	}
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: rectangle drag %s"), bDragMode ? TEXT("on") : TEXT("off"));
}

void UGeoAreaEditorWidget::PressCloseDetail()
{
	CloseDetail();
	Catalog->Select(FString());
}

void UGeoAreaEditorWidget::PressBack()
{
	const int32 Drafts = GetModel()->NumDrafts();
	if (Drafts > 0)
	{
		ShowConfirm(EConfirm::Leave, FText::Format(LOCTEXT("ConfirmLeave", "저장하지 않은 훈련지역 {0}개가 사라집니다. 나갈까요?"), Drafts),
			LOCTEXT("LeaveYes", "나가기"));
		return;
	}
	LeaveForLobby();
}

void UGeoAreaEditorWidget::LeaveForLobby()
{
	if (!Navigator || !Navigator->ReturnToLobby())
	{
		ShowToast(LOCTEXT("NoLobby", "돌아갈 로비가 없습니다."), UGeoAreaEditorSettings::Get().Timing.ToastSeconds);
	}
}

void UGeoAreaEditorWidget::PressRefresh()
{
	Catalog->Reload();
}

// ---------------------------------------------------------------- name

void UGeoAreaEditorWidget::OnNameChanged(const FText& Text)
{
	if (!bSuppressNameEvent)
	{
		Catalog->TypeName(Text.ToString());
	}
}

void UGeoAreaEditorWidget::OnNameCommitted(const FText& Text, ETextCommit::Type CommitMethod)
{
	if (!bSuppressNameEvent && CommitMethod != ETextCommit::OnCleared)
	{
		Catalog->CommitName();
	}
}

void UGeoAreaEditorWidget::TypeName(const FString& Name, bool bCommit)
{
	// UEditableTextBox::SetText does not broadcast OnTextChanged (typing does), so call the same handler.
	NameInput->SetText(FText::FromString(Name));
	OnNameChanged(NameInput->GetText());
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: typed '%s' -> %s"), *Name, *DescribeShownNames(GetModel()->GetSelectedKey()));
	if (bCommit)
	{
		Catalog->CommitName();
	}
}

FString UGeoAreaEditorWidget::DescribeShownNames(const FString& Key) const
{
	const TObjectPtr<UGeoAreaListItemWidget>* Row = Rows.Find(Key);
	return FString::Printf(TEXT("list='%s' panel='%s' marker='%s'"),
		Row ? *(*Row)->GetShownName() : TEXT("-"), *NameInput->GetText().ToString(), *Markers->DescribeName(Key));
}

TMap<FString, bool> UGeoAreaEditorWidget::DescribeVisibleMarkers() const
{
	return Markers->DescribeVisible();
}

// ---------------------------------------------------------------- pixels

float UGeoAreaEditorWidget::ViewportScale() const
{
	const float Scale = UWidgetLayoutLibrary::GetViewportScale(const_cast<UGeoAreaEditorWidget*>(this));
	return Scale > 0.f ? Scale : 1.f;
}

FVector2D UGeoAreaEditorWidget::EventToPx(const FGeometry& Geometry, const FPointerEvent& Event) const
{
	return Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()) * ViewportScale();
}

bool UGeoAreaEditorWidget::IsOverPanel(const FVector2D& ScreenPosition) const
{
	for (const UWidget* Panel : {Shell(ListPanel), Shell(DetailPanel)})
	{
		if (Panel && Panel->GetVisibility() != ESlateVisibility::Collapsed && Panel->GetCachedGeometry().IsUnderLocation(ScreenPosition))
		{
			return true;
		}
	}
	return false;
}

// ---------------------------------------------------------------- rectangle drag

FGeoAreaRectangle UGeoAreaEditorWidget::MakeRectangle() const
{
	return FGeoAreaRectangle(UGeoAreaEditorSettings::Get().Rectangle, *Projector);
}

void UGeoAreaEditorWidget::SetDragRectVisual(const FVector2D& FromPx, const FVector2D& ToPx, bool bVisible)
{
	DragRect->SetVisibility(bVisible ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	if (!bVisible)
	{
		return;
	}
	if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(DragRect->Slot))
	{
		const float Scale = ViewportScale();
		CanvasSlot->SetAnchors(FAnchors(0.f, 0.f));
		CanvasSlot->SetAlignment(FVector2D::ZeroVector);
		CanvasSlot->SetPosition(FVector2D::Min(FromPx, ToPx) / Scale);
		CanvasSlot->SetSize((ToPx - FromPx).GetAbs() / Scale);
		CanvasSlot->SetZOrder(UGeoAreaEditorSettings::Get().Style.DragRectZ);
	}
}

void UGeoAreaEditorWidget::RectangleDrawn(const FVector2D& FromPx, const FVector2D& ToPx)
{
	if (!bDrawingRect)
	{
		RectSizeText = FText::GetEmpty();
	}
	bDrawingRect = true;
	RectFromPx = FromPx;
	RectToPx = ToPx;
	SetDragRectVisual(FromPx, ToPx, true);
}

void UGeoAreaEditorWidget::RectangleFinished(const FVector2D& FromPx, const FVector2D& ToPx)
{
	bDrawingRect = false;
	RectSizeText = FText::GetEmpty();
	FinishRectangle(FromPx, ToPx);
}

void UGeoAreaEditorWidget::RectangleCancelled()
{
	bDrawingRect = false;
	SetDragRectVisual(FVector2D::ZeroVector, FVector2D::ZeroVector, false);
}

FText UGeoAreaEditorWidget::DescribeRectSize(const FVector2D& FromPx, const FVector2D& ToPx, bool& bOutOk) const
{
	bOutOk = false;
	if (!Projector)
	{
		return FText::GetEmpty();
	}
	const FGeoAreaRectangle Rectangle = MakeRectangle();
	const FGeoRectMeasure Measure = Rectangle.Measure(FromPx, ToPx);
	bOutOk = Measure.Ok();
	return Rectangle.LiveLabel(Measure);
}

void UGeoAreaEditorWidget::FinishRectangle(const FVector2D& FromPx, const FVector2D& ToPx)
{
	if (!Projector)
	{
		return;
	}
	const FGeoAreaRectangle Rectangle = MakeRectangle();
	if (!Rectangle.IsDrag(FromPx, ToPx))
	{
		SetDragRectVisual(FromPx, ToPx, false);
		return;  // a click, not a drag
	}
	if (!Catalog->GetActions().bSubmitCreates)
	{
		return;  // only a draft is placed
	}
	const FGeoAreaEditorTiming& Timing = UGeoAreaEditorSettings::Get().Timing;
	FGeoRectMeasure Measure = Rectangle.Measure(FromPx, ToPx);
	FGeoAreaPlacement Placement;
	if (Measure.Ok() && !Rectangle.Place(Measure, Placement))
	{
		Measure.Fit = EGeoRectFit::BadPlace;  // MGRS has no reference there
	}
	if (!Measure.Ok())
	{
		// The rectangle and marker stay where they were. The size refusals explain more, so they stay longer.
		const bool bSizeRefusal = Measure.Fit == EGeoRectFit::TooSmall || Measure.Fit == EGeoRectFit::TooBig;
		ShowToast(Rectangle.Refusal(Measure), bSizeRefusal ? Timing.LongToastSeconds : Timing.ToastSeconds);
		return;
	}
	Catalog->PlaceSelectedDraft(Placement);
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: rectangle (%.0f,%.0f)-(%.0f,%.0f) centre lat=%.7f lon=%.7f -> %s -> lat=%.7f lon=%.7f, %.2f x %.2f km"),
		FromPx.X, FromPx.Y, ToPx.X, ToPx.Y, Measure.Center.Lat, Measure.Center.Lon, *GeoMgrs::SpaceOut(Placement.Mgrs),
		Placement.Center.Lat, Placement.Center.Lon, Measure.EastWestM / 1000.0, Measure.NorthSouthM / 1000.0);
}

bool UGeoAreaEditorWidget::DragRectangle(const FVector2D& FromPx, const FVector2D& ToPx)
{
	if (!bDragMode)
	{
		return false;
	}
	SetDragRectVisual(FromPx, ToPx, true);
	FinishRectangle(FromPx, ToPx);
	return true;
}

void UGeoAreaEditorWidget::PreviewRect(const FVector2D& FromPx, const FVector2D& ToPx, bool bShow)
{
	bDrawingRect = bShow;
	RectFromPx = FromPx;
	RectToPx = ToPx;
	RectSizeText = FText::GetEmpty();
	SetDragRectVisual(FromPx, ToPx, bShow);
}

// ---------------------------------------------------------------- mouse and keys

FReply UGeoAreaEditorWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FKey Button = InMouseEvent.GetEffectingButton();
	if (!GeoPointerTools::IsGlobeButton(Button) || ActiveTool || bDrawingRect || IsConfirmOpen() || !Camera)
	{
		return FReply::Unhandled();
	}
	if (IsOverPanel(InMouseEvent.GetScreenSpacePosition()))
	{
		return FReply::Handled();  // the panel's background: not a click on the globe
	}
	ActiveTool = GeoPointerTools::ForPress(Button, InMouseEvent.IsControlDown(), bDragMode, *Camera, *this);
	PressButton = Button;
	ActiveTool->Press(EventToPx(InGeometry, InMouseEvent));
	return FReply::Handled().CaptureMouse(TakeWidget()).SetUserFocus(TakeWidget());
}

FReply UGeoAreaEditorWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FVector2D Px = EventToPx(InGeometry, InMouseEvent);
	if (ActiveTool)
	{
		ActiveTool->Drag(Px);
	}
	ShowCursorReadout(Px);
	return ActiveTool ? FReply::Handled() : FReply::Unhandled();
}

void UGeoAreaEditorWidget::ShowCursorReadout(const FVector2D& Px)
{
	FGeoLatLon At;
	if (!Projector || !Projector->PixelToGeo(Px, At))
	{
		CursorText->SetText(FText::GetEmpty());
		return;
	}
	const FString Mgrs = GeoMgrs::SpaceOut(UGeoMgrsLibrary::LonLatToMgrs(At.Lon, At.Lat, UGeoAreaEditorSettings::Get().Rectangle.MgrsDigits));
	CursorText->SetText(FText::Format(LOCTEXT("Cursor", "위도 {0}  경도 {1}  ·  {2}"),
		Degrees(At.Lat, CursorDecimals), Degrees(At.Lon, CursorDecimals), FText::FromString(Mgrs)));
}

void UGeoAreaEditorWidget::EndTool(bool bCancel, const FVector2D& Px)
{
	// Out of the member first: finishing a gesture can start things that look at ActiveTool.
	const TSharedPtr<FGeoPointerTool> Tool = MoveTemp(ActiveTool);
	ActiveTool.Reset();
	if (!Tool)
	{
		return;
	}
	if (bCancel)
	{
		Tool->Cancel();
	}
	else
	{
		Tool->Release(Px);
	}
}

FReply UGeoAreaEditorWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() != PressButton || !ActiveTool)
	{
		return FReply::Unhandled();
	}
	EndTool(false, EventToPx(InGeometry, InMouseEvent));
	return FReply::Handled().ReleaseMouseCapture();
}

FReply UGeoAreaEditorWidget::NativeOnMouseButtonDoubleClick(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	// Like Google Earth: a double click flies in towards that point (right button: out).
	const FKey Button = InMouseEvent.GetEffectingButton();
	if (bDragMode || !Camera || (Button != EKeys::LeftMouseButton && Button != EKeys::RightMouseButton))
	{
		return NativeOnMouseButtonDown(InGeometry, InMouseEvent);
	}
	const float Steps = UGeoAreaEditorSettings::Get().Camera.DoubleClickSteps;
	Camera->ZoomAt(EventToPx(InGeometry, InMouseEvent), Button == EKeys::LeftMouseButton ? Steps : -Steps);
	return FReply::Handled();
}

FReply UGeoAreaEditorWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	WheelAt(EventToPx(InGeometry, InMouseEvent), InMouseEvent.GetWheelDelta());
	return FReply::Handled();
}

void UGeoAreaEditorWidget::WheelAt(const FVector2D& Px, float Delta)
{
	if (Camera)
	{
		Camera->ZoomAt(Px, Delta);
	}
}

void UGeoAreaEditorWidget::GrabDrag(const FVector2D& FromPx, const FVector2D& ToPx, int32 Steps)
{
	if (!Camera)
	{
		return;
	}
	const int32 Moves = FMath::Max(Steps, 1);
	FGeoGrabTool Grab(*Camera);
	Grab.Press(FromPx);
	for (int32 I = 1; I < Moves; ++I)
	{
		Grab.Drag(FMath::Lerp(FromPx, ToPx, double(I) / Moves));
	}
	Grab.Release(ToPx);
}

FReply UGeoAreaEditorWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const UGeoAreaEditorSettings& Settings = UGeoAreaEditorSettings::Get();
	const FKey Key = InKeyEvent.GetKey();
	if (Camera && Projector && !InKeyEvent.IsControlDown() && !InKeyEvent.IsAltDown())
	{
		if (const EGeoGlobeCommand* Command = Settings.CameraKeys.Find(Key))
		{
			GeoGlobeCommands::Run(*Command, *Camera, Projector->GetViewportSizePx() * 0.5, Settings.Camera);
			return FReply::Handled();
		}
	}
	if (Key == EKeys::Escape)
	{
		if (bDrawingRect)
		{
			if (ActiveTool)
			{
				EndTool(true, FVector2D::ZeroVector);
			}
			else
			{
				RectangleCancelled();
			}
			return FReply::Handled().ReleaseMouseCapture();
		}
		if (bDragMode)
		{
			PressDragToggle();
			return FReply::Handled();
		}
	}
	return Super::NativeOnKeyDown(InGeometry, InKeyEvent);
}

// ---------------------------------------------------------------- per frame

void UGeoAreaEditorWidget::TickSlide(float DeltaSeconds)
{
	// Detail panel slide (ease-out); collapsed once fully out.
	const UGeoAreaEditorSettings& Settings = UGeoAreaEditorSettings::Get();
	UWidget* Panel = Shell(DetailPanel);
	const float Target = bDetailOpen ? 1.f : 0.f;
	if (SlideAlpha != Target)
	{
		const float Step = DeltaSeconds / FMath::Max(Settings.Timing.SlideSeconds, KINDA_SMALL_NUMBER);
		SlideAlpha = bDetailOpen ? FMath::Min(1.f, SlideAlpha + Step) : FMath::Max(0.f, SlideAlpha - Step);
		if (!bDetailOpen && SlideAlpha <= 0.f)
		{
			Panel->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	const float Eased = 1.f - FMath::Pow(1.f - SlideAlpha, SlideEasePower);
	const float Width = Panel->GetCachedGeometry().GetLocalSize().X;
	Panel->SetRenderTranslation(FVector2D((1.f - Eased) * (Width > 1.f ? Width + Settings.Style.SlideGap : Settings.Style.SlideFallbackWidth), 0.f));
}

void UGeoAreaEditorWidget::TickToast()
{
	if (ToastUntil > 0.0 && FPlatformTime::Seconds() > ToastUntil)
	{
		ToastUntil = 0.0;
		Shell(ToastBox)->SetVisibility(ESlateVisibility::Collapsed);
	}
}

void UGeoAreaEditorWidget::TickRectLabel()
{
	if (bDrawingRect && Projector)
	{
		const FGeoAreaRectangle Rectangle = MakeRectangle();
		if (Rectangle.IsDrag(RectFromPx, RectToPx))
		{
			RectSizeText = DescribeRectSize(RectFromPx, RectToPx, bRectSizeOk);
		}
		else
		{
			RectSizeText = Rectangle.RangeHint();
			bRectSizeOk = true;
		}
	}
	else if (!bDragMode && DragRect->GetVisibility() != ESlateVisibility::Collapsed)
	{
		SetDragRectVisual(FVector2D::ZeroVector, FVector2D::ZeroVector, false);
	}
}

void UGeoAreaEditorWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);
	TickSlide(InDeltaTime);
	TickToast();
	if (!Catalog)
	{
		return;
	}
	TickRectLabel();
	if (Projector)
	{
		Markers->Place(*GetModel(), *Projector, ViewportScale());
	}
	Catalog->Poll();
}

int32 UGeoAreaEditorWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const UGeoAreaEditorSettings& Settings = UGeoAreaEditorSettings::Get();
	const FGeoAreaEditorStyle& Style = Settings.Style;
	const bool bCanPaint = Projector && Camera && Catalog;
	if (bCanPaint)
	{
		// Under the panels: the grid, and the selected area's bounds on the ground.
		const FGeoGlobeOverlayPainter Painter(*Projector, AllottedGeometry, OutDrawElements, ViewportScale(), Settings.Grid.MaxPixelCoordinate);
		Painter.Grid(LayerId, Settings.Grid, Camera->GetTarget(), Camera->GetAltitudeM());
		const FGeoTrainingArea* Selected = GetModel()->GetSelected();
		if (Selected && Selected->bHasLocation)
		{
			Painter.Bounds(LayerId, Selected->Bounds(), Style.BoundsStepsPerSide, Style.BoundsColor, Style.BoundsThickness);
		}
	}
	const int32 Top = Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
	if (!bCanPaint || !bDrawingRect || RectSizeText.IsEmpty())
	{
		return Top;
	}

	// While drawing a rectangle: its size next to the cursor, in the refusal colour with the allowed range when out of it.
	const FGeoGlobeOverlayPainter Painter(*Projector, AllottedGeometry, OutDrawElements, ViewportScale(), Settings.Grid.MaxPixelCoordinate);
	const FLinearColor Color = bRectSizeOk ? Style.BoundsColor : Style.RefusedColor;
	if (!bRectSizeOk)
	{
		Painter.ScreenBox(Top + 1, RectFromPx, RectToPx, Color, Style.BoundsThickness);
	}
	FSlateFontInfo Font = CursorText->GetFont();
	Font.Size = Style.SizeLabelFontSize;
	float RightLimit = AllottedGeometry.GetLocalSize().X;
	const UWidget* Detail = Shell(DetailPanel);
	if (Detail && Detail->GetVisibility() != ESlateVisibility::Collapsed && SlideAlpha > 0.f)
	{
		// Keep clear of the open panel. Cached geometries are in desktop space (the paint geometry is in window
		// space): convert with our own.
		RightLimit = GetCachedGeometry().AbsoluteToLocal(Detail->GetCachedGeometry().GetAbsolutePosition()).X;
	}
	Painter.Label(Top + 1, RectSizeText, Font, RectFromPx, RectToPx, RightLimit, Color, Style);
	return Top + 2;
}

#undef LOCTEXT_NAMESPACE
