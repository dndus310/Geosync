#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/PlayerController.h"
#include "GeoAreaEditorInterfaces.h"
#include "GeoCesium.h"
#include "GeoAreaEditorController.generated.h"

class FGeoAreaEditorScript;
class UGeoAreaCatalog;
class UGeoAreaEditorWidget;
class UGeoGlobeImagery;

/**
 * Rules of L_AreaEditor: a local, single-player level (no game server). Draws the earth itself (the WGS84
 * ellipsoid with the picture layers of UGeoAreaEditorSettings), so the region terrain stays out (IGeoGlobeOwner).
 */
UCLASS()
class GEOSYNC50_API AGeoAreaEditorGameMode : public AGameModeBase, public IGeoGlobeOwner
{
	GENERATED_BODY()

public:
	AGeoAreaEditorGameMode();
	virtual void StartPlay() override;
	virtual void Tick(float DeltaSeconds) override;

private:
	void BuildGlobe();

	UPROPERTY(Transient) TObjectPtr<UGeoGlobeImagery> Imagery;
};

/**
 * Area editor player: puts the screen together (WBP_AreaEditor, DwoCanvas-made, parent UGeoAreaEditorWidget)
 * from the catalog of areas, the pawn's camera and itself as the way out, and runs the scripted test when the
 * command line asks for one (GeoAreaEditorScript.h lists the options).
 */
UCLASS()
class GEOSYNC50_API AGeoAreaEditorController : public APlayerController, public IGeoAreaEditorNavigator
{
	GENERATED_BODY()

public:
	AGeoAreaEditorController();
	virtual void PlayerTick(float DeltaTime) override;

	// IGeoAreaEditorNavigator
	/** Back to the lobby server the player came from (or -geolobby=host:port); false when there is none. */
	virtual bool ReturnToLobby() override;
	virtual bool OpenTerrainEditor(const FString& AreaId) override;

	UGeoAreaEditorWidget* GetScreen() const { return Screen; }

private:
	bool CanBuildScreen() const;
	void BuildScreen();

	UPROPERTY(Transient) TObjectPtr<UGeoAreaEditorWidget> Screen;
	UPROPERTY(Transient) TObjectPtr<UGeoAreaCatalog> Catalog;
	TSharedPtr<FGeoAreaEditorScript> Script;
};
