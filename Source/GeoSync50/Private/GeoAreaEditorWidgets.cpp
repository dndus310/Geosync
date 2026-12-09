#include "GeoAreaEditorWidgets.h"

#include "CesiumGeoreference.h"
#include "Components/Border.h"
#include "Components/Button.h"
#include "Components/CanvasPanel.h"
#include "Components/CanvasPanelSlot.h"
#include "Components/EditableTextBox.h"
#include "Components/Image.h"
#include "Components/ScrollBox.h"
#include "Components/TextBlock.h"
#include "Blueprint/WidgetLayoutLibrary.h"
#include "GeoAreaEditorController.h"
#include "GeoAreaEditorPawn.h"
#include "GeoAreaServerSubsystem.h"
#include "GeoMgrs.h"
#include "GeoMgrsLibrary.h"
#include "GeoSyncLog.h"
#include "HAL/PlatformProcess.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Rendering/DrawElements.h"

#define LOCTEXT_NAMESPACE "GeoAreaEditor"

namespace
{
	constexpr double WgsA = 6378137.0;
	constexpr double WgsB = 6356752.314245;
	constexpr float PollSeconds = 5.f;
	constexpr float SlideSeconds = 0.25f;
	constexpr float MinDragPx = 8.f;
	constexpr double MinSideM = 500.0;
	constexpr double MaxSideM = 20000.0;

	// Same values as Design/AreaEditor.dwocanvas.json, which are sRGB (as in Figma).
	const FLinearColor RowNormal = FLinearColor::FromSRGBColor(FColor(26, 31, 41));
	const FLinearColor RowSelected = FLinearColor::FromSRGBColor(FColor(41, 92, 168));
	const FLinearColor ToggleOff = FLinearColor::FromSRGBColor(FColor(36, 107, 56));
	const FLinearColor ToggleOn = FLinearColor::FromSRGBColor(FColor(46, 170, 80));
	const FLinearColor MarkerActive(0.18f, 0.55f, 0.95f, 1.f);
	const FLinearColor MarkerSelected(1.0f, 0.75f, 0.15f, 1.f);

	/** Recolours a DwoCanvas button. Its state brushes carry the design colour, so the background tint (a multiply)
	 *  cannot lighten a dark fill: the brushes themselves get the new colour. */
	void PaintButton(UButton* Button, const FLinearColor& Color)
	{
		FButtonStyle Style = Button->GetStyle();
		const FLinearColor Hovered(FMath::Min(Color.R * 1.25f, 1.f), FMath::Min(Color.G * 1.25f, 1.f), FMath::Min(Color.B * 1.25f, 1.f), Color.A);
		Style.Normal.TintColor = FSlateColor(Color);
		Style.Hovered.TintColor = FSlateColor(Hovered);
		Style.Pressed.TintColor = FSlateColor(Color * FLinearColor(0.8f, 0.8f, 0.8f, 1.f));
		Button->SetStyle(Style);
	}

	FText AreaDate(const FGeoTrainingArea& A, const FString& Today)
	{
		return FText::FromString(A.bDraft ? Today : A.CreatedAt.Left(10));
	}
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

void UGeoAreaListItemWidget::Show(const FString& Name, bool bDraft, bool bSelected)
{
	ItemName->SetText(FText::FromString(Name));
	ItemState->SetText(bDraft ? LOCTEXT("Unsaved", "저장 안 됨") : FText::GetEmpty());
	ItemState->SetVisibility(bDraft ? ESlateVisibility::HitTestInvisible : ESlateVisibility::Collapsed);
	PaintButton(ItemButton, bSelected ? RowSelected : RowNormal);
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

void UGeoAreaMarkerWidget::Show(const FString& Name, bool bDraft, bool bSelected)
{
	FString Shown = Name;
	if (Shown.Len() > 16)
	{
		Shown = Shown.Left(15) + TEXT("…");
	}
	MarkerName->SetText(FText::FromString(Shown));
	SetToolTipText(FText::FromString(Name));
	bDimmed = bDraft;
	SetRenderOpacity(bDraft ? 0.4f : 1.f);
	MarkerName->SetColorAndOpacity(FSlateColor(bDraft ? FLinearColor(0.7f, 0.7f, 0.7f) : FLinearColor::White));
	const FLinearColor Icon = bSelected ? MarkerSelected : (bDraft ? FLinearColor(0.5f, 0.5f, 0.5f) : MarkerActive);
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
	// The full name (the label may be shortened with an ellipsis).
	return GetToolTipText().ToString();
}

void UGeoAreaMarkerWidget::HandleClicked()
{
	OnPicked.ExecuteIfBound(Key);
}

// ---------------------------------------------------------------- screen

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
	if (Model)
	{
		Model->OnChanged.RemoveAll(this);
	}
	Super::NativeDestruct();
}

void UGeoAreaEditorWidget::Init(AGeoAreaEditorPawn* InPawn, TSubclassOf<UGeoAreaListItemWidget> InItemClass, TSubclassOf<UGeoAreaMarkerWidget> InMarkerClass)
{
	Pawn = InPawn;
	ItemClass = InItemClass;
	MarkerClass = InMarkerClass;
	Server = GetGameInstance()->GetSubsystem<UGeoAreaServerSubsystem>();
	Model = NewObject<UGeoAreaEditorModel>(this);
	Model->OnChanged.AddUObject(this, &UGeoAreaEditorWidget::OnModelChanged);

	Author = FPlatformProcess::UserName();
	FParse::Value(FCommandLine::Get(), TEXT("-geouser="), Author);
	Today = FDateTime::Now().ToString(TEXT("%Y-%m-%d"));

	ListStatusText->SetText(LOCTEXT("Loading", "불러오는 중…"));
	RequestList(true);
	RefreshDetail();
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: screen up, server %s, author %s"), *Server->GetBaseUrl(), *Author);
}

// ---------------------------------------------------------------- server list

void UGeoAreaEditorWidget::RequestList(bool bForce)
{
	if (bPollInFlight || !Server)
	{
		return;
	}
	bPollInFlight = true;
	NextPollTime = FPlatformTime::Seconds() + PollSeconds;
	TWeakObjectPtr<UGeoAreaEditorWidget> WeakThis(this);
	Server->FetchList(bForce || !bListLoaded ? -1 : Model->GetListRev(),
		[WeakThis](const FGeoAreaResult& Result, int32 ListRev, const TArray<FGeoTrainingArea>& Items)
		{
			UGeoAreaEditorWidget* Self = WeakThis.Get();
			if (!Self)
			{
				return;
			}
			Self->bPollInFlight = false;
			Self->NextPollTime = FPlatformTime::Seconds() + PollSeconds;
			if (Result.NotModified())
			{
				if (Self->bConnectionLost)
				{
					Self->bConnectionLost = false;
					Self->ListStatusText->SetText(FText::Format(LOCTEXT("Count", "훈련지역 {0}개"), Self->Model->GetItems().Num() - Self->Model->NumDrafts()));
					Self->RefreshButtons();
					UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: server reachable again (list unchanged), '%s' %s"),
						*Self->GetPrimaryLabel(), Self->IsPrimaryEnabled() ? TEXT("enabled") : TEXT("disabled"));
				}
				return;
			}
			if (!Result.Ok())
			{
				if (!Self->bListLoaded)
				{
					Self->ListStatusText->SetText(LOCTEXT("NoServer", "훈련지역 서버에 연결할 수 없습니다."));
					Self->RefreshButton->SetVisibility(ESlateVisibility::Visible);
				}
				else
				{
					Self->bConnectionLost = true;
					Self->ListStatusText->SetText(LOCTEXT("Lost", "서버 연결이 끊겼습니다. 다시 연결하는 중…"));
				}
				UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: list request failed (%d), status '%s'"), Result.Code, *Self->ListStatusText->GetText().ToString());
				Self->RefreshButtons();
				return;
			}
			Self->bListLoaded = true;
			Self->bConnectionLost = false;
			Self->RefreshButton->SetVisibility(ESlateVisibility::Collapsed);
			const FString Selected = Self->Model->GetSelectedKey();
			const TArray<FString> Removed = Self->Model->ApplyServerList(ListRev, Items);
			if (!Selected.IsEmpty() && Removed.Contains(Selected))
			{
				Self->RemovedKey = Selected;
				Self->RefreshDetail();
			}
			Self->ListStatusText->SetText(FText::Format(LOCTEXT("Count", "훈련지역 {0}개"), Items.Num()));
			TArray<FString> Names;
			for (const FGeoTrainingArea& A : Items)
			{
				Names.Add(A.Name);
			}
			UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: list rev %d, %d item(s): %s"), ListRev, Items.Num(), *FString::Join(Names, TEXT(" | ")));
			Self->RefreshButtons();
		});
}

void UGeoAreaEditorWidget::Poll()
{
	// Every 5 s; before the first list arrives this is the automatic retry (the server may start later).
	if (FPlatformTime::Seconds() >= NextPollTime)
	{
		RequestList(!bListLoaded);
	}
}

// ---------------------------------------------------------------- model -> screen

void UGeoAreaEditorWidget::OnModelChanged(EGeoAreaChange What, const FString& Key)
{
	switch (What)
	{
	case EGeoAreaChange::List:
		RebuildList();
		RefreshDetail();
		break;
	case EGeoAreaChange::Name:
	case EGeoAreaChange::Item:
		RefreshRow(Key);
		if (TObjectPtr<UGeoAreaMarkerWidget>* Marker = Markers.Find(Key))
		{
			const FGeoTrainingArea* A = Model->Find(Key);
			(*Marker)->Show(Model->ShownName(Key), A && A->bDraft, Key == Model->GetSelectedKey());
		}
		if (Key == Model->GetSelectedKey())
		{
			RefreshDetail();
		}
		break;
	case EGeoAreaChange::Location:
		if (Key == Model->GetSelectedKey())
		{
			RefreshDetail();
		}
		break;
	case EGeoAreaChange::Selection:
		RemovedKey.Reset();
		for (const auto& Pair : Rows)
		{
			RefreshRow(Pair.Key);
		}
		for (const auto& Pair : Markers)
		{
			const FGeoTrainingArea* A = Model->Find(Pair.Key);
			Pair.Value->Show(Model->ShownName(Pair.Key), A && A->bDraft, Pair.Key == Model->GetSelectedKey());
		}
		RefreshDetail();
		break;
	}
}

void UGeoAreaEditorWidget::RebuildList()
{
	AreaList->ClearChildren();
	TMap<FString, TObjectPtr<UGeoAreaListItemWidget>> Old = MoveTemp(Rows);
	Rows.Reset();
	for (const FGeoTrainingArea& A : Model->GetItems())
	{
		const FString Key = A.Key();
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
	// Markers: drop the ones whose item is gone; UpdateMarkers makes new ones.
	for (auto It = Markers.CreateIterator(); It; ++It)
	{
		if (!Model->Find(It.Key()))
		{
			It.Value()->RemoveFromParent();
			It.RemoveCurrent();
		}
	}
}

void UGeoAreaEditorWidget::RefreshRow(const FString& Key)
{
	if (TObjectPtr<UGeoAreaListItemWidget>* Row = Rows.Find(Key))
	{
		const FGeoTrainingArea* A = Model->Find(Key);
		(*Row)->Show(Model->ShownName(Key), A && A->bDraft, Key == Model->GetSelectedKey());
	}
}

void UGeoAreaEditorWidget::RefreshDetail()
{
	const FString Key = Model ? Model->GetSelectedKey() : FString();
	const FGeoTrainingArea* A = Model ? Model->Find(Key) : nullptr;
	if (!A)
	{
		if (!RemovedKey.IsEmpty() && RemovedKey == Key)
		{
			// Keep what the panel showed; say why nothing works any more.
			DetailNoticeText->SetText(LOCTEXT("RemovedElsewhere", "다른 사용자가 삭제한 항목입니다."));
		}
		RefreshButtons();
		return;
	}

	const FString Shown = Model->ShownName(Key);
	if (NameInput->GetText().ToString() != Shown)
	{
		TGuardValue<bool> Guard(bSuppressNameEvent, true);
		NameInput->SetText(FText::FromString(Shown));
	}
	NameErrorText->SetText(Model->ValidateName(Key, Shown));
	AuthorText->SetText(FText::FromString(A->Author.IsEmpty() ? TEXT("—") : A->Author));
	CreatedText->SetText(AreaDate(*A, Today));
	if (A->bHasLocation)
	{
		MgrsText->SetText(FText::FromString(GeoMgrs::SpaceOut(A->Mgrs)));
		LatText->SetText(FText::FromString(FString::Printf(TEXT("%.6f"), A->CenterLat)));
		LonText->SetText(FText::FromString(FString::Printf(TEXT("%.6f"), A->CenterLon)));
	}
	else
	{
		MgrsText->SetText(LOCTEXT("NoLocation", "사각 드래그로 위치를 정해 주세요"));
		LatText->SetText(FText::FromString(TEXT("—")));
		LonText->SetText(FText::FromString(TEXT("—")));
	}
	DetailNoticeText->SetText(A->bDraft ? LOCTEXT("DraftNotice", "저장 안 됨: 생성하기를 눌러야 서버에 올라갑니다.") : FText::GetEmpty());
	PrimaryButtonText->SetText(A->bDraft ? LOCTEXT("Create", "생성하기") : LOCTEXT("Edit", "편집하기"));
	RefreshButtons();
}

void UGeoAreaEditorWidget::RefreshButtons()
{
	const FGeoTrainingArea* A = Model ? Model->GetSelected() : nullptr;
	const bool bRemoved = !RemovedKey.IsEmpty() && Model && RemovedKey == Model->GetSelectedKey();
	const bool bOnline = bListLoaded && !bConnectionLost;
	if (!A || bRemoved)
	{
		PrimaryButton->SetIsEnabled(false);
		DeleteButton->SetIsEnabled(false);
		DragToggleButton->SetIsEnabled(false);
		NameInput->SetIsEnabled(false);
	}
	else
	{
		const bool bNameOk = Model->ValidateName(A->Key(), Model->ShownName(A->Key())).IsEmpty();
		PrimaryButton->SetIsEnabled(!bRequestInFlight && (A->bDraft ? (A->bHasLocation && bNameOk && bOnline) : true));
		DeleteButton->SetIsEnabled(!bRequestInFlight && (A->bDraft || bOnline));
		DragToggleButton->SetIsEnabled(A->bDraft && !bRequestInFlight);
		NameInput->SetIsEnabled(!bRequestInFlight);
	}
	if (!A || !A->bDraft)
	{
		bDragMode = false;
	}
	DragToggleText->SetText(bDragMode ? LOCTEXT("DragOn", "사각 드래그 켜짐") : LOCTEXT("DragOff", "사각 드래그"));
	PaintButton(DragToggleButton, bDragMode ? ToggleOn : ToggleOff);
	SetCursor(bDragMode ? EMouseCursor::Crosshairs : EMouseCursor::Default);
	CreateButton->SetIsEnabled(!bRequestInFlight);
}

// ---------------------------------------------------------------- panel slide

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

// ---------------------------------------------------------------- buttons

void UGeoAreaEditorWidget::PressCreate()
{
	if (bRequestInFlight || !Model)
	{
		return;
	}
	const FString Key = Model->AddDraft(Author, Today);
	OpenDetail();
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: new draft %s '%s'"), *Key, *Model->ShownName(Key));
}

void UGeoAreaEditorWidget::PickArea(const FString& Key)
{
	const FGeoTrainingArea* A = Model ? Model->Find(Key) : nullptr;
	if (!A)
	{
		return;
	}
	Model->Select(Key);
	OpenDetail();
	if (A->bHasLocation && Pawn)
	{
		const double CosLat = FMath::Max(FMath::Cos(FMath::DegreesToRadians(A->CenterLat)), 0.1);
		const double ExtentM = FMath::Max((A->North - A->South) * 111320.0, (A->East - A->West) * 111320.0 * CosLat);
		Pawn->FlyTo(A->CenterLat, A->CenterLon, FMath::Clamp(ExtentM * 2.0, 5000.0, 2000000.0), 1.f);
	}
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: picked %s '%s'"), *Key, *Model->ShownName(Key));
}

void UGeoAreaEditorWidget::PressPrimary()
{
	const FGeoTrainingArea* A = Model ? Model->GetSelected() : nullptr;
	if (!A || bRequestInFlight || !PrimaryButton->GetIsEnabled())
	{
		return;
	}
	if (!A->bDraft)
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: edit %s '%s'"), *A->Id, *A->Name);
		if (AGeoAreaEditorController* PC = Cast<AGeoAreaEditorController>(GetOwningPlayer()))
		{
			if (!PC->OpenTerrainEditor(A->Id))
			{
				ShowToast(LOCTEXT("NoTerrainLevel", "지형편집레벨은 아직 준비되지 않았습니다."));
			}
		}
		return;
	}

	FGeoTrainingArea Draft = *A;
	Draft.Name = Draft.Name.TrimStartAndEnd();
	const FString LocalKey = Draft.LocalId;
	bRequestInFlight = true;
	RefreshButtons();
	TWeakObjectPtr<UGeoAreaEditorWidget> WeakThis(this);
	Server->Create(Draft, [WeakThis, LocalKey](const FGeoAreaResult& Result, const FGeoTrainingArea& Saved)
	{
		UGeoAreaEditorWidget* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		Self->bRequestInFlight = false;
		if (Result.Ok())
		{
			Self->bDragMode = false;
			Self->Model->ApplySaved(LocalKey, Saved);
			UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: created '%s' id=%s mgrs=%s lat=%.6f lon=%.6f rev=%d"),
				*Saved.Name, *Saved.Id, *Saved.Mgrs, Saved.CenterLat, Saved.CenterLon, Saved.Rev);
			Self->RequestList(true);
		}
		else if (Result.ErrorCode == TEXT("name_taken"))
		{
			Self->NameErrorText->SetText(LOCTEXT("NameTaken", "이미 있는 이름입니다."));
			Self->RequestList(true);
		}
		else if (Result.NoConnection())
		{
			Self->ShowToast(LOCTEXT("NoAnswer", "서버 응답이 없습니다. 다시 시도해 주세요."));
		}
		else
		{
			Self->ShowToast(FText::FromString(Result.Message.IsEmpty() ? FString::Printf(TEXT("오류 %d"), Result.Code) : Result.Message));
		}
		Self->RefreshButtons();
	});
}

void UGeoAreaEditorWidget::PressDelete()
{
	const FGeoTrainingArea* A = Model ? Model->GetSelected() : nullptr;
	if (!A || bRequestInFlight || !DeleteButton->GetIsEnabled())
	{
		return;
	}
	if (A->bDraft)
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: draft '%s' deleted"), *A->Name);
		Model->Remove(A->Key());
		CloseDetail();
		return;
	}
	ShowConfirm(EConfirm::Delete, FText::Format(LOCTEXT("ConfirmDelete", "'{0}'을(를) 삭제할까요? 되돌릴 수 없습니다."), FText::FromString(A->Name)),
		LOCTEXT("DeleteYes", "삭제"));
}

void UGeoAreaEditorWidget::ShowConfirm(EConfirm What, const FText& Text, const FText& YesText)
{
	Confirm = What;
	ConfirmText->SetText(Text);
	ConfirmYesText->SetText(YesText);
	Shell(ConfirmBox)->SetVisibility(ESlateVisibility::Visible);
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: confirm '%s'"), *Text.ToString());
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
		AGeoAreaEditorController* PC = Cast<AGeoAreaEditorController>(GetOwningPlayer());
		if (!PC || !PC->ReturnToLobby())
		{
			ShowToast(LOCTEXT("NoLobby", "돌아갈 로비가 없습니다."));
		}
		return;
	}
	if (What != EConfirm::Delete)
	{
		return;
	}
	const FGeoTrainingArea* A = Model->GetSelected();
	if (!A || A->bDraft)
	{
		return;
	}
	const FString Id = A->Id;
	const FString Name = A->Name;
	bRequestInFlight = true;
	RefreshButtons();
	TWeakObjectPtr<UGeoAreaEditorWidget> WeakThis(this);
	Server->Delete(Id, A->Rev, [WeakThis, Id, Name](const FGeoAreaResult& Result)
	{
		UGeoAreaEditorWidget* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		Self->bRequestInFlight = false;
		if (Result.Ok() || Result.Code == 404)
		{
			UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: deleted '%s' (%d)"), *Name, Result.Code);
			Self->Model->Remove(Id);
			Self->CloseDetail();
			if (Result.Code == 404)
			{
				Self->ShowToast(LOCTEXT("RemovedElsewhere", "다른 사용자가 삭제한 항목입니다."));
			}
			Self->RequestList(true);
		}
		else if (Result.ErrorCode == TEXT("stale"))
		{
			Self->ShowToast(LOCTEXT("Stale", "다른 사용자가 먼저 고쳤습니다. 바뀐 내용을 확인해 주세요."));
			Self->RequestList(true);
		}
		else
		{
			Self->ShowToast(LOCTEXT("NoAnswer", "서버 응답이 없습니다. 다시 시도해 주세요."));
		}
		Self->RefreshButtons();
	});
}

void UGeoAreaEditorWidget::PressDragToggle()
{
	const FGeoTrainingArea* A = Model ? Model->GetSelected() : nullptr;
	if (!A || !A->bDraft || !DragToggleButton->GetIsEnabled())
	{
		return;
	}
	bDragMode = !bDragMode;
	bDrawingRect = false;
	SetDragRectVisual(FVector2D::ZeroVector, FVector2D::ZeroVector, false);
	RefreshButtons();
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: rectangle drag %s"), bDragMode ? TEXT("on") : TEXT("off"));
}

void UGeoAreaEditorWidget::PressCloseDetail()
{
	CloseDetail();
	Model->Select(FString());
}

void UGeoAreaEditorWidget::PressBack()
{
	const int32 Drafts = Model ? Model->NumDrafts() : 0;
	if (Drafts > 0)
	{
		ShowConfirm(EConfirm::Leave, FText::Format(LOCTEXT("ConfirmLeave", "저장하지 않은 훈련지역 {0}개가 사라집니다. 나갈까요?"), Drafts),
			LOCTEXT("LeaveYes", "나가기"));
		return;
	}
	AGeoAreaEditorController* PC = Cast<AGeoAreaEditorController>(GetOwningPlayer());
	if (!PC || !PC->ReturnToLobby())
	{
		ShowToast(LOCTEXT("NoLobby", "돌아갈 로비가 없습니다."));
	}
}

void UGeoAreaEditorWidget::PressRefresh()
{
	ListStatusText->SetText(LOCTEXT("Loading", "불러오는 중…"));
	RequestList(true);
}

void UGeoAreaEditorWidget::ShowToast(const FText& Text, float Seconds)
{
	ToastText->SetText(Text);
	Shell(ToastBox)->SetVisibility(ESlateVisibility::HitTestInvisible);
	ToastUntil = FPlatformTime::Seconds() + Seconds;
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: toast '%s'"), *Text.ToString());
}

FString UGeoAreaEditorWidget::GetToast() const
{
	return Shell(ToastBox)->GetVisibility() == ESlateVisibility::Collapsed ? FString() : ToastText->GetText().ToString();
}

bool UGeoAreaEditorWidget::IsPrimaryEnabled() const
{
	return PrimaryButton->GetIsEnabled();
}

FString UGeoAreaEditorWidget::GetPrimaryLabel() const
{
	return PrimaryButtonText->GetText().ToString();
}

// ---------------------------------------------------------------- name

void UGeoAreaEditorWidget::OnNameChanged(const FText& Text)
{
	if (bSuppressNameEvent || !Model || Model->GetSelectedKey().IsEmpty())
	{
		return;
	}
	Model->SetShownName(Model->GetSelectedKey(), Text.ToString());
}

void UGeoAreaEditorWidget::OnNameCommitted(const FText& Text, ETextCommit::Type CommitMethod)
{
	if (bSuppressNameEvent || CommitMethod == ETextCommit::OnCleared)
	{
		return;
	}
	CommitRename();
}

void UGeoAreaEditorWidget::TypeName(const FString& Name, bool bCommit)
{
	// UEditableTextBox::SetText does not broadcast OnTextChanged (typing does), so call the same handler.
	NameInput->SetText(FText::FromString(Name));
	OnNameChanged(NameInput->GetText());
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: typed '%s' -> %s"), *Name, *DescribeShownNames(Model->GetSelectedKey()));
	if (bCommit)
	{
		CommitRename();
	}
}

void UGeoAreaEditorWidget::CommitRename()
{
	const FGeoTrainingArea* A = Model ? Model->GetSelected() : nullptr;
	if (!A || A->bDraft || !Model->HasPendingName(A->Id) || bRequestInFlight)
	{
		return;
	}
	const FString NewName = Model->ShownName(A->Id).TrimStartAndEnd();
	const FText Error = Model->ValidateName(A->Id, NewName);
	if (!Error.IsEmpty())
	{
		Model->RevertName(A->Id);
		ShowToast(Error);
		return;
	}
	const FString Id = A->Id;
	bRequestInFlight = true;
	RefreshButtons();
	TWeakObjectPtr<UGeoAreaEditorWidget> WeakThis(this);
	Server->RenameArea(Id, NewName, A->Rev, [WeakThis, Id, NewName](const FGeoAreaResult& Result, const FGeoTrainingArea& Saved)
	{
		UGeoAreaEditorWidget* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		Self->bRequestInFlight = false;
		if (Result.Ok())
		{
			Self->Model->ApplySaved(Id, Saved);
			UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: renamed %s to '%s' rev=%d"), *Id, *Saved.Name, Saved.Rev);
		}
		else
		{
			Self->Model->RevertName(Id);
			if (Result.ErrorCode == TEXT("name_taken"))
			{
				Self->ShowToast(LOCTEXT("NameTaken", "이미 있는 이름입니다."));
			}
			else if (Result.ErrorCode == TEXT("stale"))
			{
				Self->ShowToast(LOCTEXT("Stale", "다른 사용자가 먼저 고쳤습니다. 바뀐 내용을 확인해 주세요."));
			}
			else if (Result.Code == 404)
			{
				Self->ShowToast(LOCTEXT("RemovedElsewhere", "다른 사용자가 삭제한 항목입니다."));
			}
			else
			{
				Self->ShowToast(LOCTEXT("NoAnswer", "서버 응답이 없습니다. 다시 시도해 주세요."));
			}
			Self->RequestList(true);
		}
		Self->RefreshButtons();
	});
}

FString UGeoAreaEditorWidget::DescribeShownNames(const FString& Key) const
{
	const TObjectPtr<UGeoAreaListItemWidget>* Row = Rows.Find(Key);
	const TObjectPtr<UGeoAreaMarkerWidget>* Marker = Markers.Find(Key);
	return FString::Printf(TEXT("list='%s' panel='%s' marker='%s'"),
		Row ? *(*Row)->GetShownName() : TEXT("-"),
		*NameInput->GetText().ToString(),
		Marker ? *(*Marker)->GetShownName() : TEXT("-"));
}

TMap<FString, bool> UGeoAreaEditorWidget::DescribeVisibleMarkers() const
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

// ---------------------------------------------------------------- geo

float UGeoAreaEditorWidget::ViewportScale() const
{
	const float Scale = UWidgetLayoutLibrary::GetViewportScale(const_cast<UGeoAreaEditorWidget*>(this));
	return Scale > 0.f ? Scale : 1.f;
}

FVector2D UGeoAreaEditorWidget::EventToPx(const FGeometry& Geometry, const FPointerEvent& Event) const
{
	return Geometry.AbsoluteToLocal(Event.GetScreenSpacePosition()) * ViewportScale();
}

bool UGeoAreaEditorWidget::ScreenToGeo(const FVector2D& Px, double& OutLat, double& OutLon) const
{
	APlayerController* PC = GetOwningPlayer();
	ACesiumGeoreference* Geo = Pawn ? Pawn->GetGeoreference() : nullptr;
	FVector WorldOrigin, WorldDir;
	if (!PC || !Geo || !PC->DeprojectScreenPositionToWorld(Px.X, Px.Y, WorldOrigin, WorldDir))
	{
		return false;
	}
	// Ray against the WGS84 ellipsoid in ECEF, scaled so the ellipsoid is the unit sphere.
	const FVector O = Geo->TransformUnrealPositionToEarthCenteredEarthFixed(WorldOrigin);
	const FVector D = Geo->TransformUnrealDirectionToEarthCenteredEarthFixed(WorldDir).GetSafeNormal();
	const FVector Os(O.X / WgsA, O.Y / WgsA, O.Z / WgsB);
	const FVector Ds(D.X / WgsA, D.Y / WgsA, D.Z / WgsB);
	const double A = FVector::DotProduct(Ds, Ds);
	const double B = 2.0 * FVector::DotProduct(Os, Ds);
	const double C = FVector::DotProduct(Os, Os) - 1.0;
	const double Disc = B * B - 4.0 * A * C;
	if (Disc < 0.0)
	{
		return false;  // the ray misses the earth (sky)
	}
	const double T = (-B - FMath::Sqrt(Disc)) / (2.0 * A);
	if (T <= 0.0)
	{
		return false;
	}
	const FVector Hit = O + D * T;
	const FVector Llh = Geo->TransformUnrealPositionToLongitudeLatitudeHeight(Geo->TransformEarthCenteredEarthFixedPositionToUnreal(Hit));
	OutLon = Llh.X;
	OutLat = Llh.Y;
	return true;
}

bool UGeoAreaEditorWidget::IsFacing(double Lat, double Lon) const
{
	ACesiumGeoreference* Geo = Pawn ? Pawn->GetGeoreference() : nullptr;
	if (!Geo)
	{
		return false;
	}
	const FVector P = Geo->TransformUnrealPositionToEarthCenteredEarthFixed(Geo->TransformLongitudeLatitudeHeightPositionToUnreal(FVector(Lon, Lat, 0.0)));
	const FVector Cam = Geo->TransformUnrealPositionToEarthCenteredEarthFixed(Pawn->GetActorLocation());
	const FVector Normal(P.X / (WgsA * WgsA), P.Y / (WgsA * WgsA), P.Z / (WgsB * WgsB));
	return FVector::DotProduct(Cam - P, Normal) > 0.0;
}

bool UGeoAreaEditorWidget::GeoToScreen(double Lat, double Lon, FVector2D& OutPx) const
{
	APlayerController* PC = GetOwningPlayer();
	ACesiumGeoreference* Geo = Pawn ? Pawn->GetGeoreference() : nullptr;
	if (!PC || !Geo || !IsFacing(Lat, Lon))
	{
		return false;
	}
	const FVector World = Geo->TransformLongitudeLatitudeHeightPositionToUnreal(FVector(Lon, Lat, 0.0));
	return PC->ProjectWorldLocationToScreen(World, OutPx, true);
}

// ---------------------------------------------------------------- rectangle drag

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
		const FVector2D Min(FMath::Min(FromPx.X, ToPx.X), FMath::Min(FromPx.Y, ToPx.Y));
		const FVector2D Size((ToPx - FromPx).GetAbs());
		CanvasSlot->SetAnchors(FAnchors(0.f, 0.f));
		CanvasSlot->SetAlignment(FVector2D::ZeroVector);
		CanvasSlot->SetPosition(Min / Scale);
		CanvasSlot->SetSize(Size / Scale);
		CanvasSlot->SetZOrder(10);
	}
}

void UGeoAreaEditorWidget::FinishRectangle(const FVector2D& FromPx, const FVector2D& ToPx)
{
	const FVector2D Size = (ToPx - FromPx).GetAbs();
	if (Size.X < MinDragPx || Size.Y < MinDragPx)
	{
		SetDragRectVisual(FromPx, ToPx, false);
		return;  // a click, not a drag
	}
	const FGeoTrainingArea* A = Model->GetSelected();
	if (!A || !A->bDraft)
	{
		return;
	}
	const FVector2D Center = (FromPx + ToPx) * 0.5;
	const FVector2D Lo(FMath::Min(FromPx.X, ToPx.X), FMath::Min(FromPx.Y, ToPx.Y));
	const FVector2D Hi(FMath::Max(FromPx.X, ToPx.X), FMath::Max(FromPx.Y, ToPx.Y));
	const FVector2D Samples[8] = {
		Lo, FVector2D(Center.X, Lo.Y), FVector2D(Hi.X, Lo.Y), FVector2D(Hi.X, Center.Y),
		Hi, FVector2D(Center.X, Hi.Y), FVector2D(Lo.X, Hi.Y), FVector2D(Lo.X, Center.Y)};

	double CLat = 0.0, CLon = 0.0;
	bool bAll = ScreenToGeo(Center, CLat, CLon);
	double South = 90.0, North = -90.0, West = 180.0, East = -180.0;
	for (const FVector2D& S : Samples)
	{
		double Lat = 0.0, Lon = 0.0;
		bAll = bAll && ScreenToGeo(S, Lat, Lon);
		South = FMath::Min(South, Lat);
		North = FMath::Max(North, Lat);
		West = FMath::Min(West, Lon);
		East = FMath::Max(East, Lon);
	}
	if (!bAll)
	{
		ShowToast(LOCTEXT("OffGlobe", "지구 위에서 그려 주세요."));
		return;  // the rectangle and marker stay where they were
	}
	if (East - West > 180.0 || South < -80.0 || North > 84.0)
	{
		ShowToast(LOCTEXT("BadPlace", "이 위치에는 훈련지역을 만들 수 없습니다."));
		return;
	}
	const double CosLat = FMath::Cos(FMath::DegreesToRadians(CLat));
	const double NsM = (North - South) * 111320.0;
	const double EwM = (East - West) * 111320.0 * CosLat;
	if (FMath::Min(NsM, EwM) < MinSideM || FMath::Max(NsM, EwM) > MaxSideM)
	{
		ShowToast(FText::Format(LOCTEXT("BadSize", "훈련지역은 한 변 0.5~20 km로 그려 주세요. (지금 {0} × {1} km)"),
			FText::AsNumber(FMath::RoundToDouble(EwM / 100.0) / 10.0), FText::AsNumber(FMath::RoundToDouble(NsM / 100.0) / 10.0)), 4.f);
		return;
	}
	// Centre -> 1 m MGRS -> centre of that MGRS cell, so the panel's MGRS and lat/lon name the same point.
	const FString Mgrs = UGeoMgrsLibrary::LonLatToMgrs(CLon, CLat, 10);
	double SnapLat = 0.0, SnapLon = 0.0;
	if (Mgrs.IsEmpty() || !UGeoMgrsLibrary::MgrsToLonLat(Mgrs, SnapLon, SnapLat))
	{
		ShowToast(LOCTEXT("BadPlace", "이 위치에는 훈련지역을 만들 수 없습니다."));
		return;
	}
	South = FMath::Min(South, SnapLat);
	North = FMath::Max(North, SnapLat);
	West = FMath::Min(West, SnapLon);
	East = FMath::Max(East, SnapLon);
	Model->SetDraftLocation(A->Key(), SnapLat, SnapLon, Mgrs, South, West, North, East);
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: rectangle (%.0f,%.0f)-(%.0f,%.0f) centre lat=%.7f lon=%.7f -> %s -> lat=%.7f lon=%.7f, %.2f x %.2f km"),
		FromPx.X, FromPx.Y, ToPx.X, ToPx.Y, CLat, CLon, *GeoMgrs::SpaceOut(Mgrs), SnapLat, SnapLon, EwM / 1000.0, NsM / 1000.0);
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

// ---------------------------------------------------------------- mouse

FReply UGeoAreaEditorWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || Shell(ConfirmBox)->GetVisibility() != ESlateVisibility::Collapsed)
	{
		return FReply::Unhandled();
	}
	for (const UWidget* Panel : {Shell(ListPanel), Shell(DetailPanel)})
	{
		if (Panel && Panel->GetVisibility() != ESlateVisibility::Collapsed
			&& Panel->GetCachedGeometry().IsUnderLocation(InMouseEvent.GetScreenSpacePosition()))
		{
			return FReply::Handled();  // the panel's background: not a click on the globe
		}
	}
	PressPx = LastPx = EventToPx(InGeometry, InMouseEvent);
	if (bDragMode)
	{
		bDrawingRect = true;
		SetDragRectVisual(PressPx, PressPx, true);
	}
	else
	{
		bOrbiting = true;
	}
	return FReply::Handled().CaptureMouse(TakeWidget()).SetUserFocus(TakeWidget());
}

FReply UGeoAreaEditorWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FVector2D Px = EventToPx(InGeometry, InMouseEvent);
	if (bOrbiting && Pawn)
	{
		Pawn->OrbitByPixels(Px - LastPx, InGeometry.GetLocalSize().Y * ViewportScale());
	}
	else if (bDrawingRect)
	{
		SetDragRectVisual(PressPx, Px, true);
	}
	LastPx = Px;

	double Lat = 0.0, Lon = 0.0;
	if (ScreenToGeo(Px, Lat, Lon))
	{
		CursorText->SetText(FText::FromString(FString::Printf(TEXT("위도 %.5f  경도 %.5f  ·  %s"), Lat, Lon,
			*GeoMgrs::SpaceOut(UGeoMgrsLibrary::LonLatToMgrs(Lon, Lat, 10)))));
	}
	else
	{
		CursorText->SetText(FText::GetEmpty());
	}
	return bOrbiting || bDrawingRect ? FReply::Handled() : FReply::Unhandled();
}

FReply UGeoAreaEditorWidget::NativeOnMouseButtonUp(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (InMouseEvent.GetEffectingButton() != EKeys::LeftMouseButton || (!bOrbiting && !bDrawingRect))
	{
		return FReply::Unhandled();
	}
	const FVector2D Px = EventToPx(InGeometry, InMouseEvent);
	if (bDrawingRect)
	{
		bDrawingRect = false;
		FinishRectangle(PressPx, Px);
	}
	bOrbiting = false;
	return FReply::Handled().ReleaseMouseCapture();
}

FReply UGeoAreaEditorWidget::NativeOnMouseWheel(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	if (Pawn)
	{
		Pawn->Zoom(InMouseEvent.GetWheelDelta());
	}
	return FReply::Handled();
}

FReply UGeoAreaEditorWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	if (InKeyEvent.GetKey() == EKeys::Escape)
	{
		if (bDrawingRect)
		{
			bDrawingRect = false;
			SetDragRectVisual(FVector2D::ZeroVector, FVector2D::ZeroVector, false);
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

void UGeoAreaEditorWidget::UpdateMarkers()
{
	if (!Model || !MarkerClass)
	{
		return;
	}
	const float Scale = ViewportScale();
	for (const FGeoTrainingArea& A : Model->GetItems())
	{
		const FString Key = A.Key();
		TObjectPtr<UGeoAreaMarkerWidget>* Found = Markers.Find(Key);
		if (!A.bHasLocation)
		{
			if (Found)
			{
				(*Found)->SetVisibility(ESlateVisibility::Collapsed);
			}
			continue;
		}
		UGeoAreaMarkerWidget* Marker = Found ? Found->Get() : nullptr;
		if (!Marker)
		{
			Marker = CreateWidget<UGeoAreaMarkerWidget>(this, MarkerClass);
			Marker->Setup(Key, FOnGeoAreaPicked::CreateUObject(this, &UGeoAreaEditorWidget::PickArea));
			UCanvasPanelSlot* CanvasSlot = MarkerLayer->AddChildToCanvas(Marker);
			CanvasSlot->SetAutoSize(true);
			CanvasSlot->SetAnchors(FAnchors(0.f, 0.f));
			CanvasSlot->SetAlignment(FVector2D(0.5f, 1.f));  // the bubble's tip sits on the point
			Markers.Add(Key, Marker);
			Marker->Show(Model->ShownName(Key), A.bDraft, Key == Model->GetSelectedKey());
		}
		FVector2D Px;
		if (GeoToScreen(A.CenterLat, A.CenterLon, Px))
		{
			Marker->SetVisibility(ESlateVisibility::Visible);
			if (UCanvasPanelSlot* CanvasSlot = Cast<UCanvasPanelSlot>(Marker->Slot))
			{
				CanvasSlot->SetPosition(Px / Scale);
				CanvasSlot->SetZOrder(Key == Model->GetSelectedKey() ? 3 : (A.bDraft ? 1 : 2));
			}
		}
		else
		{
			Marker->SetVisibility(ESlateVisibility::Collapsed);  // behind the globe or behind the camera
		}
	}
}

void UGeoAreaEditorWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// Detail panel slide (0.25 s, ease-out); collapsed once fully out.
	const float Target = bDetailOpen ? 1.f : 0.f;
	if (SlideAlpha != Target)
	{
		SlideAlpha = bDetailOpen ? FMath::Min(1.f, SlideAlpha + InDeltaTime / SlideSeconds) : FMath::Max(0.f, SlideAlpha - InDeltaTime / SlideSeconds);
		if (!bDetailOpen && SlideAlpha <= 0.f)
		{
			Shell(DetailPanel)->SetVisibility(ESlateVisibility::Collapsed);
		}
	}
	const float Eased = 1.f - FMath::Pow(1.f - SlideAlpha, 3.f);
	const float Width = Shell(DetailPanel)->GetCachedGeometry().GetLocalSize().X;
	Shell(DetailPanel)->SetRenderTranslation(FVector2D((1.f - Eased) * (Width > 1.f ? Width + 24.f : 440.f), 0.f));

	if (ToastUntil > 0.0 && FPlatformTime::Seconds() > ToastUntil)
	{
		ToastUntil = 0.0;
		Shell(ToastBox)->SetVisibility(ESlateVisibility::Collapsed);
	}
	if (!bDrawingRect && DragRect->GetVisibility() != ESlateVisibility::Collapsed && !bDragMode)
	{
		SetDragRectVisual(FVector2D::ZeroVector, FVector2D::ZeroVector, false);
	}
	UpdateMarkers();
	Poll();
}

int32 UGeoAreaEditorWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const float Scale = ViewportScale();
	auto DrawGeoLine = [&](TFunctionRef<void(int32, double&, double&)> PointAt, int32 Count, const FLinearColor& Color, float Thickness)
	{
		TArray<FVector2D> Run;
		auto Flush = [&]()
		{
			if (Run.Num() >= 2)
			{
				FSlateDrawElement::MakeLines(OutDrawElements, LayerId, AllottedGeometry.ToPaintGeometry(), Run, ESlateDrawEffect::None, Color, true, Thickness);
			}
			Run.Reset();
		};
		for (int32 I = 0; I <= Count; ++I)
		{
			double Lat = 0.0, Lon = 0.0;
			PointAt(I, Lat, Lon);
			FVector2D Px;
			if (GeoToScreen(Lat, Lon, Px))
			{
				Run.Add(Px / Scale);
			}
			else
			{
				Flush();
			}
		}
		Flush();
	};

	if (Pawn)
	{
		// Latitude/longitude grid: 10 degrees, 1 degree once closer than 600 km.
		const bool bFine = Pawn->GetAltitudeM() < 600000.0;
		const double Step = bFine ? 1.0 : 10.0;
		const double Span = bFine ? 12.0 : 180.0;
		const double CLat = FMath::RoundToDouble(Pawn->GetLatitude() / Step) * Step;
		const double CLon = FMath::RoundToDouble(Pawn->GetLongitude() / Step) * Step;
		const FLinearColor GridColor(1.f, 1.f, 1.f, 0.18f);
		const int32 Samples = 60;
		for (double Lat = FMath::Max(-80.0, CLat - Span / 2); Lat <= FMath::Min(80.0, CLat + Span / 2); Lat += Step)
		{
			const double L0 = bFine ? CLon - Span : -180.0, L1 = bFine ? CLon + Span : 180.0;
			DrawGeoLine([&](int32 I, double& OutLat, double& OutLon) { OutLat = Lat; OutLon = L0 + (L1 - L0) * I / Samples; }, Samples, GridColor, 1.f);
		}
		for (double Lon = bFine ? CLon - Span : -180.0; Lon < (bFine ? CLon + Span : 180.0); Lon += Step)
		{
			const double A0 = bFine ? FMath::Max(-80.0, CLat - Span / 2) : -80.0, A1 = bFine ? FMath::Min(80.0, CLat + Span / 2) : 80.0;
			DrawGeoLine([&](int32 I, double& OutLat, double& OutLon) { OutLat = A0 + (A1 - A0) * I / Samples; OutLon = Lon; }, Samples, GridColor, 1.f);
		}

		// The selected area's bounds on the ground (green).
		if (const FGeoTrainingArea* A = Model ? Model->GetSelected() : nullptr)
		{
			if (A->bHasLocation)
			{
				const FLinearColor Green(0.2f, 0.9f, 0.35f, 1.f);
				const int32 N = 16;
				DrawGeoLine([&](int32 I, double& OutLat, double& OutLon)
				{
					const double T = double(I) / N;  // perimeter, 4 edges of N/4 steps
					const double U = FMath::Frac(T * 4.0);
					switch (FMath::Min(int32(T * 4.0), 3))
					{
					case 0: OutLat = A->South; OutLon = FMath::Lerp(A->West, A->East, U); break;
					case 1: OutLat = FMath::Lerp(A->South, A->North, U); OutLon = A->East; break;
					case 2: OutLat = A->North; OutLon = FMath::Lerp(A->East, A->West, U); break;
					default: OutLat = FMath::Lerp(A->North, A->South, I == N ? 1.0 : U); OutLon = A->West; break;
					}
				}, N, Green, 2.f);
			}
		}
	}
	return Super::NativePaint(Args, AllottedGeometry, MyCullingRect, OutDrawElements, LayerId + 1, InWidgetStyle, bParentEnabled);
}

#undef LOCTEXT_NAMESPACE
