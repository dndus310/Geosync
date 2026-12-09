#include "GeoLobbyScreen.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GeoLobbyGameState.h"
#include "GeoPlaySettings.h"
#include "GeoPlayerController.h"
#include "GeoSyncLog.h"
#include "Misc/App.h"
#include "SGeoLobbyWidget.h"
#include "Widgets/SWeakWidget.h"

void FGeoLobbyScreen::Update(AGeoPlayerController& Owner)
{
	const UWorld* World = Owner.GetWorld();
	const bool bInLobby = World && World->GetGameState<AGeoLobbyGameState>() != nullptr;
	const bool bCanShow = FApp::CanEverRender() && GEngine && GEngine->GameViewport;
	if (bInLobby && bCanShow && !IsShown())
	{
		Show(Owner);
	}
	else if (!bInLobby && IsShown())
	{
		Hide(Owner);
	}
}

void FGeoLobbyScreen::Show(AGeoPlayerController& Owner)
{
	Widget = SNew(SGeoLobbyWidget).Owner(&Owner);
	ViewportContent = SNew(SWeakWidget).PossiblyNullContent(Widget);
	GEngine->GameViewport->AddViewportWidgetContent(ViewportContent.ToSharedRef(), UGeoPlaySettings::Get().LobbyScreen.ZOrder);
	Owner.SetShowMouseCursor(true);
	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(Widget);
	Mode.SetHideCursorDuringCapture(false);
	Owner.SetInputMode(Mode);
	UE_LOG(LogGeoSync, Log, TEXT("Lobby screen shown"));
}

void FGeoLobbyScreen::Hide(APlayerController& Owner)
{
	if (!IsShown())
	{
		return;
	}
	if (GEngine && GEngine->GameViewport && ViewportContent.IsValid())
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(ViewportContent.ToSharedRef());
	}
	ViewportContent.Reset();
	Widget.Reset();
	Owner.SetShowMouseCursor(false);
	Owner.SetInputMode(FInputModeGameOnly());
	UE_LOG(LogGeoSync, Log, TEXT("Lobby screen closed"));
}

int32 FGeoLobbyScreen::GetListedCount() const
{
	return Widget.IsValid() ? Widget->GetListedCount() : 0;
}
