#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "UObject/ScriptInterface.h"
#include "GeoAreaEditorModel.h"
#include "GeoAreaRepository.h"
#include "GeoAreaCatalog.generated.h"

/** How a message from the catalog should be shown. */
enum class EGeoAreaNotice : uint8
{
	Toast,
	NameError  // under the name box
};

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnGeoAreaNotice, EGeoAreaNotice /*Kind*/, const FText& /*Text*/);

/** What can be done right now with the selected area, and what to tell the user about it. */
struct FGeoAreaActions
{
	/** "+ 훈련지역 생성" */
	bool bCanAdd = true;
	/** An area is selected and still exists. */
	bool bHasSelection = false;
	/** The main button: 생성하기 for a draft, 편집하기 for a saved area. */
	bool bCanSubmit = false;
	bool bSubmitCreates = false;
	FText SubmitLabel;
	bool bCanDelete = false;
	/** Rectangle drag (drafts only). */
	bool bCanDraw = false;
	bool bCanRename = false;
	/** Set: what the panel says under its buttons (why 생성하기 is off; that the item was deleted elsewhere). */
	TOptional<FText> Notice;
};

/**
 * The area editor's work, without any screen: keeps the list in step with the repository (polling, reconnecting),
 * and creates, renames and deletes areas there. It owns the model the screen draws from, decides what is allowed
 * at each moment (GetActions) and reports what happened as notices. The screen only shows and forwards.
 */
UCLASS()
class GEOSYNC50_API UGeoAreaCatalog : public UObject
{
	GENERATED_BODY()

public:
	/** InAuthor is written into new areas. */
	void Init(TScriptInterface<IGeoAreaRepository> InRepository, const FString& InAuthor);
	/** Asks for the list for the first time (after the screen has subscribed). */
	void Start();

	UGeoAreaEditorModel* GetModel() const { return Model; }

	/** The model changed (forwarded after the catalog's own bookkeeping, so listeners see a consistent state). */
	FOnGeoAreaModelChanged OnAreasChanged;
	/** Connection, busy state or what is allowed changed: refresh buttons and the status line. */
	FSimpleMulticastDelegate OnStateChanged;
	FOnGeoAreaNotice OnNotice;

	/** Call every frame: asks for the list again when it is time. */
	void Poll();
	/** The user asked for the list now. */
	void Reload();

	bool IsListLoaded() const { return bListLoaded; }
	/** The first list request has an answer: the list, or that the store cannot be reached. */
	bool HasListAnswer() const { return bListLoaded || bListFailed; }
	bool IsBusy() const { return bRequestInFlight; }
	bool IsOnline() const { return bListLoaded && !bConnectionLost; }
	/** The line under the list's title. */
	const FText& GetListStatus() const { return ListStatus; }
	/** The store has never answered: offer a retry button (the automatic retry keeps running). */
	bool OffersRetry() const { return bOfferRetry; }

	FGeoAreaActions GetActions() const;
	/** The date shown for an area (today for a draft). */
	FText DateOf(const FGeoTrainingArea& Area) const;

	/** A new draft, selected. Empty when busy. */
	FString AddDraft();
	void Select(const FString& Key);
	void PlaceSelectedDraft(const FGeoAreaPlacement& Placement);
	/** Live name edit of the selected area. */
	void TypeName(const FString& Name);
	/** Sends a typed name of a saved area to the repository. */
	void CommitName();
	/** 생성하기: sends the selected draft to the repository. */
	void CreateSelected();
	/** Whether deleting the selected area must be confirmed first (saved areas; drafts go at once). */
	bool DeleteNeedsConfirm() const;
	void DeleteSelected();

private:
	void HandleModelChanged(EGeoAreaChange What, const FString& Key);
	void RequestList(bool bForce);
	void HandleList(const FGeoAreaResult& Result, int32 ListRev, const TArray<FGeoTrainingArea>& Items);
	void SetBusy(bool bBusy);
	void Notify(EGeoAreaNotice Kind, const FText& Text) { OnNotice.Broadcast(Kind, Text); }
	FText CountText(int32 Saved) const;
	bool SelectedWasRemoved() const;

	UPROPERTY(Transient) TObjectPtr<UGeoAreaEditorModel> Model;
	UPROPERTY(Transient) TScriptInterface<IGeoAreaRepository> Repository;

	bool bListLoaded = false;
	bool bListFailed = false;      // the last list request got no answer
	bool bConnectionLost = false;  // loaded before, not answering now
	bool bOfferRetry = false;
	bool bPollInFlight = false;
	bool bRequestInFlight = false;
	double NextPollTime = 0.0;
	FText ListStatus;
	/** Set when the selected item was deleted on another PC: the panel says so and its buttons are off. */
	FString RemovedKey;
	FString Today;
	FString Author;
};
