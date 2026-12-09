#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GeoTrainingArea.h"
#include "GeoAreaEditorModel.generated.h"

enum class EGeoAreaChange : uint8
{
	List,       // items added, removed or reordered: rebuild the list and markers
	Name,       // one item's shown name changed: update its list row, marker and panel
	Location,   // one item's location changed
	Selection,  // selected item changed
	Item        // one item's fields changed (saved after create or rename)
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnGeoAreaModelChanged, EGeoAreaChange /*What*/, const FString& /*Key*/);

/**
 * What the area editor screen shows: the server's training areas plus this client's drafts, the selection,
 * and names being typed. The list panel, the detail panel and the markers all draw from here and update on
 * OnChanged, so a name typed in the panel shows in the list and on the marker in the same frame.
 */
UCLASS()
class GEOSYNC50_API UGeoAreaEditorModel : public UObject
{
	GENERATED_BODY()

public:
	FOnGeoAreaModelChanged OnChanged;

	const TArray<FGeoTrainingArea>& GetItems() const { return Items; }
	const FGeoTrainingArea* Find(const FString& Key) const;
	const FGeoTrainingArea* GetSelected() const { return Find(SelectedKey); }
	const FString& GetSelectedKey() const { return SelectedKey; }
	int32 GetListRev() const { return ListRev; }
	int32 NumDrafts() const;

	/** Name shown for an item: what is being typed for it, else its name. */
	FString ShownName(const FString& Key) const;
	/** Whether a saved item has a typed name not yet sent to the server. */
	bool HasPendingName(const FString& Key) const { return PendingNames.Contains(Key); }

	/** Replaces the saved items with the server's list; drafts and names being typed stay. Returns keys that were removed. */
	TArray<FString> ApplyServerList(int32 NewListRev, const TArray<FGeoTrainingArea>& ServerItems);

	/** Adds a draft with default values (no location) and selects it. Returns its key. */
	FString AddDraft(const FString& Author, const FString& Today);
	void SetDraftLocation(const FString& Key, double Lat, double Lon, const FString& Mgrs, double South, double West, double North, double East);
	/** Live name edit: drafts change in place, saved items keep the typed name as pending until committed. */
	void SetShownName(const FString& Key, const FString& Name);
	/** Drops a pending name (server refused it) so the saved name shows again. */
	void RevertName(const FString& Key);
	/** Draft became a saved item (POST succeeded) or a saved item was renamed (PATCH succeeded). */
	void ApplySaved(const FString& OldKey, const FGeoTrainingArea& Saved);
	void Remove(const FString& Key);
	void Select(const FString& Key);

	/** Empty when the name can be used for this item; otherwise the message to show under the name box. */
	FText ValidateName(const FString& Key, const FString& Name) const;

private:
	int32 IndexOf(const FString& Key) const;
	FString DefaultName() const;

	UPROPERTY() TArray<FGeoTrainingArea> Items;
	TMap<FString, FString> PendingNames;
	UPROPERTY(VisibleInstanceOnly, Category = "State") FString SelectedKey;
	UPROPERTY(VisibleInstanceOnly, Category = "State") int32 ListRev = -1;
	int32 NextDraft = 1;
};
