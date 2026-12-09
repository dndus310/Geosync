#pragma once

#include "CoreMinimal.h"
#include "Widgets/SCompoundWidget.h"

class AGeoPlayerController;
class SVerticalBox;
struct FGeoLobbyRow;
struct FGeoLobbyScreenStyle;
struct FGeoLobbySnapshot;

/**
 * Lobby screen (Slate, no assets): who is waiting, in join order, with host and ready marks; a Ready
 * toggle for everyone and a Start button for the host only. A few times a second it takes a snapshot of the
 * replicated lobby (FGeoLobbySnapshot), words it, and rebuilds the list when the rows changed. Its look comes
 * from UGeoPlaySettings::LobbyScreen.
 */
class SGeoLobbyWidget : public SCompoundWidget
{
public:
	SLATE_BEGIN_ARGS(SGeoLobbyWidget) {}
		SLATE_ARGUMENT(TWeakObjectPtr<AGeoPlayerController>, Owner)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs);

	/** Players listed on screen right now (for tests). */
	int32 GetListedCount() const { return ListedCount; }

private:
	EActiveTimerReturnType Refresh(double InCurrentTime, float InDeltaTime);
	void ShowTexts(const FGeoLobbySnapshot& Lobby, const FText& ServerMessage);
	void RebuildRows(const FGeoLobbySnapshot& Lobby);
	TSharedRef<SWidget> MakeRow(const FGeoLobbyRow& Row, int32 Number, const FGeoLobbyScreenStyle& Style) const;
	FReply OnReadyClicked();
	FReply OnStartClicked();
	FReply OnAreaEditorClicked();

	TWeakObjectPtr<AGeoPlayerController> Owner;
	TSharedPtr<SVerticalBox> Rows;
	FText HeaderText;
	FText HintText;
	FText ReadyButtonText;
	bool bIsHost = false;
	bool bStarting = false;
	int32 ListedCount = 0;
	FString LastSignature;
};
