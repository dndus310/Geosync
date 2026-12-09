#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GeoAreaEditorController.generated.h"

class UGeoAreaEditorWidget;

/** Rules of L_AreaEditor: a local, single-player level (no game server). Spawns the WGS84 globe tileset. */
UCLASS()
class GEOSYNC50_API AGeoAreaEditorGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AGeoAreaEditorGameMode();
	virtual void StartPlay() override;

	/**
	 * Shows the detail imagery (part of Korea) only when the camera is close enough for it to matter. From far
	 * away its whole picture shrinks to a few pixels and the GPU's smallest mip (its average colour) gets stretched
	 * over a whole globe tile as a tinted rectangle. Called every frame with the camera's distance in metres.
	 */
	void UpdateDetailImagery(double CameraRangeM);

private:
	UPROPERTY(Transient)
	TObjectPtr<class UCesiumRasterOverlay> DetailOverlay;
	double DetailSizeM = 0.0;  // the detail rectangle's longer side
	bool bDetailShown = true;
};

/**
 * Area editor player: shows WBP_AreaEditor (DwoCanvas-made, parent UGeoAreaEditorWidget), goes back to the
 * lobby, opens the terrain editor level, and runs the scripted test options:
 *
 *   -geoareacreate=<name>,<lat>,<lon>  create a draft, fly there, rectangle-drag around it, type the name, 생성하기
 *   -geoarearename=<old>|<new>         pick an item, type the new name, commit (Enter)
 *   -geoareadelete=<name>              pick an item, 삭제, confirm
 *   -geoareatype=<name>|<text>         pick an item and type text letter by letter (live update check, no commit)
 *   -geoareapick=<name>                pick an item and wait (detail slide check)
 *   -geoareaflyto=<lat>,<lon>,<km>     move the camera before anything else
 *   -geoareashot                       screenshot (with UI) after each step
 *   -geoareacreatedelay=<s>            wait this long before 생성하기 (default 1; time to stop the server for E-11)
 *   -geoareaback=<seconds>             press 로비로 that long after the other steps
 *   -geoareaquit=<seconds>             quit that long after the script ends (default: stay)
 */
UCLASS()
class GEOSYNC50_API AGeoAreaEditorController : public APlayerController
{
	GENERATED_BODY()

public:
	AGeoAreaEditorController();

	virtual void PlayerTick(float DeltaTime) override;

	/** Back to the lobby server the player came from (or -geolobby=host:port); false when there is none. */
	bool ReturnToLobby();
	/** Opens the terrain editor level for a saved area; false when that level does not exist yet. */
	bool OpenTerrainEditor(const FString& AreaId);

	UGeoAreaEditorWidget* GetScreen() const { return Screen; }

private:
	struct FStep
	{
		FString Label;
		TFunction<bool()> Ready;  // wait until true
		TFunction<void()> Run;
		float MinDelay = 0.3f;
	};

	void BuildScreen();
	void BuildScript();
	void TickScript(float DeltaTime);
	void Shot(const FString& Label);
	FString FindKeyByName(const FString& Name) const;

	UPROPERTY(Transient) TObjectPtr<UGeoAreaEditorWidget> Screen;

	TArray<FStep> Steps;
	int32 StepIndex = 0;
	float StepWait = 0.f;
	float QuitAfter = -1.f;
	float QuitTimer = 0.f;
	bool bShots = false;
	int32 ShotCount = 0;
};
