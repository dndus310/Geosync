#pragma once

#include "CoreMinimal.h"

class APlayerController;
class AGeoPlayerController;
class SGeoLobbyWidget;
class SWidget;

/**
 * Puts the lobby screen (SGeoLobbyWidget) on a local player's viewport while the lobby map is up and takes it
 * away on any other map. The controller survives seamless travel, so the screen follows the map (Update every
 * frame), not BeginPlay.
 */
class GEOSYNC50_API FGeoLobbyScreen
{
public:
	/** Shows or hides the screen to match the map Owner is on. */
	void Update(AGeoPlayerController& Owner);
	void Hide(APlayerController& Owner);

	bool IsShown() const { return Widget.IsValid(); }
	/** Players the screen lists right now; 0 when it is not shown. */
	int32 GetListedCount() const;

private:
	void Show(AGeoPlayerController& Owner);

	TSharedPtr<SGeoLobbyWidget> Widget;
	TSharedPtr<SWidget> ViewportContent;
};
