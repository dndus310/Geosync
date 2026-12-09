#include "GeoAreaCatalog.h"

#include "GeoAreaEditorSettings.h"
#include "GeoSyncLog.h"
#include "HAL/PlatformTime.h"
#include "Misc/DateTime.h"

#define LOCTEXT_NAMESPACE "GeoAreaEditor"

namespace
{
	const TCHAR* const DateFormat = TEXT("%Y-%m-%d");
	constexpr int32 DateChars = 10;   // "YYYY-MM-DD" of the store's ISO time stamps
	constexpr int32 AlwaysFetch = -1; // FetchList: no "if unchanged" revision

	FText RemovedElsewhere() { return LOCTEXT("RemovedElsewhere", "다른 사용자가 삭제한 항목입니다."); }
	FText NameTaken() { return LOCTEXT("NameTaken", "이미 있는 이름입니다."); }
	FText ChangedElsewhere() { return LOCTEXT("Stale", "다른 사용자가 먼저 고쳤습니다. 바뀐 내용을 확인해 주세요."); }
	FText NoAnswer() { return LOCTEXT("NoAnswer", "서버 응답이 없습니다. 다시 시도해 주세요."); }
	FText Loading() { return LOCTEXT("Loading", "불러오는 중…"); }
}

void UGeoAreaCatalog::Init(TScriptInterface<IGeoAreaRepository> InRepository, const FString& InAuthor)
{
	Repository = InRepository;
	Author = InAuthor;
	Today = FDateTime::Now().ToString(DateFormat);
	Model = NewObject<UGeoAreaEditorModel>(this);
	Model->OnChanged.AddUObject(this, &UGeoAreaCatalog::HandleModelChanged);
	ListStatus = Loading();
}

void UGeoAreaCatalog::Start()
{
	RequestList(true);
}

void UGeoAreaCatalog::HandleModelChanged(EGeoAreaChange What, const FString& Key)
{
	if (What == EGeoAreaChange::Selection)
	{
		RemovedKey.Reset();
	}
	OnAreasChanged.Broadcast(What, Key);
}

FText UGeoAreaCatalog::CountText(int32 Saved) const
{
	return FText::Format(LOCTEXT("Count", "훈련지역 {0}개"), Saved);
}

FText UGeoAreaCatalog::DateOf(const FGeoTrainingArea& Area) const
{
	return FText::FromString(Area.bDraft ? Today : Area.CreatedAt.Left(DateChars));
}

bool UGeoAreaCatalog::SelectedWasRemoved() const
{
	return !RemovedKey.IsEmpty() && RemovedKey == Model->GetSelectedKey();
}

// ---------------------------------------------------------------- list

void UGeoAreaCatalog::Poll()
{
	if (FPlatformTime::Seconds() >= NextPollTime)
	{
		RequestList(!bListLoaded);
	}
}

void UGeoAreaCatalog::Reload()
{
	ListStatus = Loading();
	OnStateChanged.Broadcast();
	RequestList(true);
}

void UGeoAreaCatalog::RequestList(bool bForce)
{
	if (bPollInFlight || !Repository)
	{
		return;
	}
	bPollInFlight = true;
	NextPollTime = FPlatformTime::Seconds() + UGeoAreaEditorSettings::Get().Timing.PollSeconds;
	TWeakObjectPtr<UGeoAreaCatalog> WeakThis(this);
	Repository->FetchList(bForce || !bListLoaded ? AlwaysFetch : Model->GetListRev(),
		[WeakThis](const FGeoAreaResult& Result, int32 ListRev, const TArray<FGeoTrainingArea>& Items)
		{
			if (UGeoAreaCatalog* Self = WeakThis.Get())
			{
				Self->HandleList(Result, ListRev, Items);
			}
		});
}

void UGeoAreaCatalog::HandleList(const FGeoAreaResult& Result, int32 ListRev, const TArray<FGeoTrainingArea>& Items)
{
	bPollInFlight = false;
	NextPollTime = FPlatformTime::Seconds() + UGeoAreaEditorSettings::Get().Timing.PollSeconds;
	if (Result.NotModified())
	{
		if (bConnectionLost)
		{
			bConnectionLost = false;
			ListStatus = CountText(Model->GetItems().Num() - Model->NumDrafts());
			OnStateChanged.Broadcast();
			const FGeoAreaActions Actions = GetActions();
			UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: server reachable again (list unchanged), '%s' %s"),
				*Actions.SubmitLabel.ToString(), Actions.bCanSubmit ? TEXT("enabled") : TEXT("disabled"));
		}
		return;
	}
	if (!Result.Ok())
	{
		bListFailed = true;
		if (!bListLoaded)
		{
			ListStatus = LOCTEXT("NoServer", "훈련지역 서버에 연결할 수 없습니다.");
			bOfferRetry = true;
		}
		else
		{
			bConnectionLost = true;
			ListStatus = LOCTEXT("Lost", "서버 연결이 끊겼습니다. 다시 연결하는 중…");
		}
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: list request failed (%d), status '%s'"), Result.Code, *ListStatus.ToString());
		OnStateChanged.Broadcast();
		return;
	}
	bListLoaded = true;
	bListFailed = false;
	bConnectionLost = false;
	bOfferRetry = false;
	const FString Selected = Model->GetSelectedKey();
	const TArray<FString> Removed = Model->ApplyServerList(ListRev, Items);
	if (!Selected.IsEmpty() && Removed.Contains(Selected))
	{
		RemovedKey = Selected;
	}
	ListStatus = CountText(Items.Num());
	TArray<FString> Names;
	for (const FGeoTrainingArea& A : Items)
	{
		Names.Add(A.Name);
	}
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: list rev %d, %d item(s): %s"), ListRev, Items.Num(), *FString::Join(Names, TEXT(" | ")));
	OnStateChanged.Broadcast();
}

// ---------------------------------------------------------------- what is allowed

FGeoAreaActions UGeoAreaCatalog::GetActions() const
{
	FGeoAreaActions Out;
	Out.bCanAdd = !bRequestInFlight;
	const FGeoTrainingArea* A = Model->GetSelected();
	if (!A)
	{
		if (SelectedWasRemoved())
		{
			Out.Notice = RemovedElsewhere();
		}
		return Out;
	}
	const bool bOnline = IsOnline();
	const bool bNameOk = Model->ValidateName(A->Key(), Model->ShownName(A->Key())).IsEmpty();
	Out.bHasSelection = true;
	Out.bSubmitCreates = A->bDraft;
	Out.SubmitLabel = A->bDraft ? LOCTEXT("Create", "생성하기") : LOCTEXT("Edit", "편집하기");
	Out.bCanSubmit = !bRequestInFlight && (!A->bDraft || (A->bHasLocation && bNameOk && bOnline));
	Out.bCanDelete = !bRequestInFlight && (A->bDraft || bOnline);
	Out.bCanDraw = A->bDraft && !bRequestInFlight;
	Out.bCanRename = !bRequestInFlight;
	// A draft says why it cannot be created yet (the button alone only looks grey).
	Out.Notice = !A->bDraft ? FText::GetEmpty()
		: !bOnline ? LOCTEXT("CreateOffline", "훈련지역 서버에 연결되지 않아 생성할 수 없습니다. 서버가 켜지면 다시 연결되어 생성할 수 있습니다.")
		: !A->bHasLocation ? LOCTEXT("CreateNoLocation", "사각 드래그로 위치를 정하면 생성할 수 있습니다.")
		: !bNameOk ? LOCTEXT("CreateBadName", "이름을 고치면 생성할 수 있습니다.")
		: LOCTEXT("DraftNotice", "저장 안 됨: 생성하기를 눌러야 서버에 올라갑니다.");
	return Out;
}

void UGeoAreaCatalog::SetBusy(bool bBusy)
{
	bRequestInFlight = bBusy;
	OnStateChanged.Broadcast();
}

// ---------------------------------------------------------------- edits

FString UGeoAreaCatalog::AddDraft()
{
	if (bRequestInFlight)
	{
		return FString();
	}
	const FString Key = Model->AddDraft(Author, Today);
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: new draft %s '%s'"), *Key, *Model->ShownName(Key));
	return Key;
}

void UGeoAreaCatalog::Select(const FString& Key)
{
	Model->Select(Key);
}

void UGeoAreaCatalog::PlaceSelectedDraft(const FGeoAreaPlacement& Placement)
{
	Model->SetDraftLocation(Model->GetSelectedKey(), Placement);
}

void UGeoAreaCatalog::TypeName(const FString& Name)
{
	if (!Model->GetSelectedKey().IsEmpty())
	{
		Model->SetShownName(Model->GetSelectedKey(), Name);
	}
}

void UGeoAreaCatalog::CreateSelected()
{
	const FGeoTrainingArea* A = Model->GetSelected();
	if (!A || !A->bDraft || !GetActions().bCanSubmit)
	{
		return;
	}
	FGeoTrainingArea Draft = *A;
	Draft.Name = Draft.Name.TrimStartAndEnd();
	const FString LocalKey = Draft.LocalId;
	SetBusy(true);
	TWeakObjectPtr<UGeoAreaCatalog> WeakThis(this);
	Repository->Create(Draft, [WeakThis, LocalKey](const FGeoAreaResult& Result, const FGeoTrainingArea& Saved)
	{
		UGeoAreaCatalog* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		Self->bRequestInFlight = false;
		if (Result.Ok())
		{
			Self->Model->ApplySaved(LocalKey, Saved);
			UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: created '%s' id=%s mgrs=%s lat=%.6f lon=%.6f rev=%d"),
				*Saved.Name, *Saved.Id, *Saved.Mgrs, Saved.CenterLat, Saved.CenterLon, Saved.Rev);
			Self->RequestList(true);
		}
		else if (Result.Error == EGeoAreaError::NameTaken)
		{
			Self->Notify(EGeoAreaNotice::NameError, NameTaken());
			Self->RequestList(true);
		}
		else if (Result.NoConnection())
		{
			Self->Notify(EGeoAreaNotice::Toast, NoAnswer());
		}
		else
		{
			Self->Notify(EGeoAreaNotice::Toast, Result.Message.IsEmpty()
				? FText::Format(LOCTEXT("ErrorCode", "오류 {0}"), FText::AsNumber(Result.Code, &FNumberFormattingOptions::DefaultNoGrouping()))
				: FText::FromString(Result.Message));
		}
		Self->OnStateChanged.Broadcast();
	});
}

bool UGeoAreaCatalog::DeleteNeedsConfirm() const
{
	const FGeoTrainingArea* A = Model->GetSelected();
	return A && !A->bDraft;
}

void UGeoAreaCatalog::DeleteSelected()
{
	const FGeoTrainingArea* A = Model->GetSelected();
	if (!A || !GetActions().bCanDelete)
	{
		return;
	}
	if (A->bDraft)
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: draft '%s' deleted"), *A->Name);
		Model->Remove(A->Key());
		return;
	}
	const FString Id = A->Id;
	const FString Name = A->Name;
	SetBusy(true);
	TWeakObjectPtr<UGeoAreaCatalog> WeakThis(this);
	Repository->Delete(Id, A->Rev, [WeakThis, Id, Name](const FGeoAreaResult& Result)
	{
		UGeoAreaCatalog* Self = WeakThis.Get();
		if (!Self)
		{
			return;
		}
		Self->bRequestInFlight = false;
		const bool bGoneAlready = Result.Error == EGeoAreaError::NotFound;
		if (Result.Ok() || bGoneAlready)
		{
			UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: deleted '%s' (%d)"), *Name, Result.Code);
			Self->Model->Remove(Id);
			if (bGoneAlready)
			{
				Self->Notify(EGeoAreaNotice::Toast, RemovedElsewhere());
			}
			Self->RequestList(true);
		}
		else if (Result.Error == EGeoAreaError::Stale)
		{
			Self->Notify(EGeoAreaNotice::Toast, ChangedElsewhere());
			Self->RequestList(true);
		}
		else
		{
			Self->Notify(EGeoAreaNotice::Toast, NoAnswer());
		}
		Self->OnStateChanged.Broadcast();
	});
}

void UGeoAreaCatalog::CommitName()
{
	const FGeoTrainingArea* A = Model->GetSelected();
	if (!A || A->bDraft || !Model->HasPendingName(A->Id) || bRequestInFlight)
	{
		return;
	}
	const FString NewName = Model->ShownName(A->Id).TrimStartAndEnd();
	const FText Refusal = Model->ValidateName(A->Id, NewName);
	if (!Refusal.IsEmpty())
	{
		Model->RevertName(A->Id);
		Notify(EGeoAreaNotice::Toast, Refusal);
		return;
	}
	const FString Id = A->Id;
	SetBusy(true);
	TWeakObjectPtr<UGeoAreaCatalog> WeakThis(this);
	Repository->Rename(Id, NewName, A->Rev, [WeakThis, Id](const FGeoAreaResult& Result, const FGeoTrainingArea& Saved)
	{
		UGeoAreaCatalog* Self = WeakThis.Get();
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
			switch (Result.Error)
			{
			case EGeoAreaError::NameTaken: Self->Notify(EGeoAreaNotice::Toast, NameTaken()); break;
			case EGeoAreaError::Stale: Self->Notify(EGeoAreaNotice::Toast, ChangedElsewhere()); break;
			case EGeoAreaError::NotFound: Self->Notify(EGeoAreaNotice::Toast, RemovedElsewhere()); break;
			default: Self->Notify(EGeoAreaNotice::Toast, NoAnswer()); break;
			}
			Self->RequestList(true);
		}
		Self->OnStateChanged.Broadcast();
	});
}

#undef LOCTEXT_NAMESPACE
