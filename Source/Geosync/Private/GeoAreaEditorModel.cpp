#include "GeoAreaEditorModel.h"

#include "GeoAreaEditorSettings.h"

#define LOCTEXT_NAMESPACE "GeoAreaEditor"

namespace
{
	/** Keys of drafts start with this: never a server id (those are not of this form). */
	const TCHAR* const DraftKeyPrefix = TEXT("draft-");
}

int32 UGeoAreaEditorModel::IndexOf(const FString& Key) const
{
	if (Key.IsEmpty())
	{
		return INDEX_NONE;
	}
	return Items.IndexOfByPredicate([&Key](const FGeoTrainingArea& A) { return A.Key() == Key; });
}

const FGeoTrainingArea* UGeoAreaEditorModel::Find(const FString& Key) const
{
	const int32 Index = IndexOf(Key);
	return Index == INDEX_NONE ? nullptr : &Items[Index];
}

int32 UGeoAreaEditorModel::NumDrafts() const
{
	return Items.FilterByPredicate([](const FGeoTrainingArea& A) { return A.bDraft; }).Num();
}

FString UGeoAreaEditorModel::ShownName(const FString& Key) const
{
	if (const FString* Pending = PendingNames.Find(Key))
	{
		return *Pending;
	}
	const FGeoTrainingArea* Area = Find(Key);
	return Area ? Area->Name : FString();
}

TArray<FString> UGeoAreaEditorModel::ApplyServerList(int32 NewListRev, const TArray<FGeoTrainingArea>& ServerItems)
{
	TArray<FString> Removed;
	TSet<FString> Incoming;
	for (const FGeoTrainingArea& A : ServerItems)
	{
		Incoming.Add(A.Id);
	}
	for (const FGeoTrainingArea& A : Items)
	{
		if (!A.bDraft && !Incoming.Contains(A.Id))
		{
			Removed.Add(A.Id);
			PendingNames.Remove(A.Id);
		}
	}

	TArray<FGeoTrainingArea> Next = ServerItems;  // server order: by name
	for (const FGeoTrainingArea& A : Items)
	{
		if (A.bDraft)
		{
			Next.Add(A);  // drafts after the saved items, in the order they were made
		}
	}
	Items = MoveTemp(Next);
	ListRev = NewListRev;
	// A removed item that was selected stays selected: the panel says it was deleted until the user moves on.
	OnChanged.Broadcast(EGeoAreaChange::List, FString());
	return Removed;
}

FString UGeoAreaEditorModel::DefaultName() const
{
	for (int32 N = 1;; ++N)
	{
		const FString Candidate = FText::Format(LOCTEXT("DraftName", "새 훈련지역 {0}"), FText::AsNumber(N, &FNumberFormattingOptions::DefaultNoGrouping())).ToString();
		const FString CandidateKey = FGeoTrainingArea::NameKey(Candidate);
		const bool bUsed = Items.ContainsByPredicate([this, &CandidateKey](const FGeoTrainingArea& A)
		{
			return FGeoTrainingArea::NameKey(ShownName(A.Key())) == CandidateKey;
		});
		if (!bUsed)
		{
			return Candidate;
		}
	}
}

FString UGeoAreaEditorModel::AddDraft(const FString& Author, const FString& Today)
{
	FGeoTrainingArea Draft;
	Draft.bDraft = true;
	Draft.LocalId = FString::Printf(TEXT("%s%d"), DraftKeyPrefix, NextDraft++);
	Draft.Name = DefaultName();
	Draft.Author = Author;
	Draft.CreatedAt = Today;
	Items.Add(Draft);
	SelectedKey = Draft.LocalId;
	OnChanged.Broadcast(EGeoAreaChange::List, FString());
	OnChanged.Broadcast(EGeoAreaChange::Selection, SelectedKey);
	return Draft.LocalId;
}

void UGeoAreaEditorModel::SetDraftLocation(const FString& Key, const FGeoAreaPlacement& Placement)
{
	const int32 Index = IndexOf(Key);
	if (Index == INDEX_NONE || !Items[Index].bDraft)
	{
		return;
	}
	Items[Index].Place(Placement);
	OnChanged.Broadcast(EGeoAreaChange::Location, Key);
}

void UGeoAreaEditorModel::SetShownName(const FString& Key, const FString& Name)
{
	const int32 Index = IndexOf(Key);
	if (Index == INDEX_NONE)
	{
		return;
	}
	if (Items[Index].bDraft)
	{
		Items[Index].Name = Name;
	}
	else if (Name == Items[Index].Name)
	{
		PendingNames.Remove(Key);
	}
	else
	{
		PendingNames.Add(Key, Name);
	}
	OnChanged.Broadcast(EGeoAreaChange::Name, Key);
}

void UGeoAreaEditorModel::RevertName(const FString& Key)
{
	if (PendingNames.Remove(Key) > 0)
	{
		OnChanged.Broadcast(EGeoAreaChange::Name, Key);
	}
}

void UGeoAreaEditorModel::ApplySaved(const FString& OldKey, const FGeoTrainingArea& Saved)
{
	const int32 Index = IndexOf(OldKey);
	if (Index == INDEX_NONE)
	{
		return;
	}
	Items[Index] = Saved;
	PendingNames.Remove(OldKey);
	PendingNames.Remove(Saved.Id);
	if (SelectedKey == OldKey)
	{
		SelectedKey = Saved.Id;
	}
	OnChanged.Broadcast(EGeoAreaChange::Item, Saved.Id);
	if (OldKey != Saved.Id)
	{
		OnChanged.Broadcast(EGeoAreaChange::List, FString());
	}
}

void UGeoAreaEditorModel::Remove(const FString& Key)
{
	const int32 Index = IndexOf(Key);
	if (Index == INDEX_NONE)
	{
		return;
	}
	Items.RemoveAt(Index);
	PendingNames.Remove(Key);
	OnChanged.Broadcast(EGeoAreaChange::List, FString());
	if (SelectedKey == Key)
	{
		SelectedKey.Reset();
		OnChanged.Broadcast(EGeoAreaChange::Selection, FString());
	}
}

void UGeoAreaEditorModel::Select(const FString& Key)
{
	if (Key == SelectedKey)
	{
		return;
	}
	SelectedKey = Key;
	OnChanged.Broadcast(EGeoAreaChange::Selection, Key);
}

FText UGeoAreaEditorModel::ValidateName(const FString& Key, const FString& Name) const
{
	const FString Trimmed = Name.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return LOCTEXT("NameEmpty", "이름을 입력해 주세요.");
	}
	const int32 MaxChars = UGeoAreaEditorSettings::Get().Naming.MaxChars;
	if (Trimmed.Len() > MaxChars)
	{
		return FText::Format(LOCTEXT("NameLong", "{0}자까지 입력할 수 있습니다."), MaxChars);
	}
	const FString NameKey = FGeoTrainingArea::NameKey(Trimmed);
	for (const FGeoTrainingArea& A : Items)
	{
		if (A.Key() != Key && FGeoTrainingArea::NameKey(ShownName(A.Key())) == NameKey)
		{
			return LOCTEXT("NameTaken", "이미 있는 이름입니다.");
		}
	}
	return FText::GetEmpty();
}

#undef LOCTEXT_NAMESPACE
