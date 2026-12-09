#include "GeoAreaEditorController.h"

#include "Cesium3DTileset.h"
#include "CesiumGeoreference.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GeoAreaCatalog.h"
#include "GeoAreaEditorPawn.h"
#include "GeoAreaEditorScript.h"
#include "GeoAreaEditorSettings.h"
#include "GeoAreaEditorWidgets.h"
#include "GeoAreaServerSubsystem.h"
#include "GeoCommandLine.h"
#include "GeoGlobeImagery.h"
#include "GeoLobbyLinkSubsystem.h"
#include "GeoSyncLog.h"
#include "GeoSyncSettings.h"
#include "HAL/PlatformProcess.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/PackageName.h"

namespace
{
	const FName GlobeName(TEXT("Globe_Ellipsoid"));
	/** Travel option that tells the terrain editor level which area to open: ?areaid=<id>. */
	const TCHAR* const AreaIdTravelOption = TEXT("areaid");
	const TCHAR* const QuitCommand = TEXT("quit");
}

// ---------------------------------------------------------------- game mode

AGeoAreaEditorGameMode::AGeoAreaEditorGameMode()
{
	DefaultPawnClass = AGeoAreaEditorPawn::StaticClass();
	PlayerControllerClass = AGeoAreaEditorController::StaticClass();
	PrimaryActorTick.bCanEverTick = true;
}

void AGeoAreaEditorGameMode::StartPlay()
{
	BuildGlobe();
	Super::StartPlay();
}

void AGeoAreaEditorGameMode::BuildGlobe()
{
	ACesiumGeoreference* Georeference = GeoCesium::FindGeoreference(GetWorld());
	if (!Georeference)
	{
		// The map normally holds one with the origin at the earth's centre; make one if it does not.
		Georeference = GetWorld()->SpawnActor<ACesiumGeoreference>();
		Georeference->SetOriginPlacement(EOriginPlacement::TrueOrigin);
		UE_LOG(LogGeoSync, Warning, TEXT("AreaEditor: no CesiumGeoreference in the map, spawned one (true origin)"));
	}
	if (!FApp::CanEverRender())
	{
		return;
	}
	// The whole globe as the WGS84 ellipsoid, with local imagery when there is some: no network, nothing leaves the PC.
	ACesium3DTileset* Globe = GeoCesium::SpawnTileset(GetWorld(), Georeference, GlobeName);
	if (!Globe)
	{
		UE_LOG(LogGeoSync, Error, TEXT("AreaEditor: the globe tileset could not be spawned"));
		return;
	}
	Globe->SetTilesetSource(ETilesetSource::FromEllipsoid);
	Imagery = NewObject<UGeoGlobeImagery>(this);
	Imagery->Build(Globe, UGeoAreaEditorSettings::Get().ImageryLayers);
	const FString Pictures = FString::Join(Imagery->GetLayerNames(), TEXT(", "));
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: globe = WGS84 ellipsoid tileset%s"), Pictures.IsEmpty() ? TEXT("") : *FString::Printf(TEXT(" with %s imagery"), *Pictures));
}

void AGeoAreaEditorGameMode::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Imagery)
	{
		return;
	}
	const APlayerController* Player = GetWorld()->GetFirstPlayerController();
	if (const IGeoGlobeCamera* Camera = Player ? Cast<IGeoGlobeCamera>(Player->GetPawn()) : nullptr)
	{
		Imagery->UpdateForCamera(Camera->GetRangeM());
	}
}

// ---------------------------------------------------------------- controller

AGeoAreaEditorController::AGeoAreaEditorController()
{
	bShowMouseCursor = true;
	bEnableClickEvents = false;
}

bool AGeoAreaEditorController::CanBuildScreen() const
{
	return !Screen && IsLocalController() && GetPawn() && FApp::CanEverRender() && GEngine && GEngine->GameViewport;
}

void AGeoAreaEditorController::BuildScreen()
{
	const UGeoSyncSettings& Settings = UGeoSyncSettings::Get();
	UClass* ScreenClass = Settings.AreaEditorWidget.TryLoadClass<UGeoAreaEditorWidget>();
	UClass* ItemClass = Settings.AreaListItemWidget.TryLoadClass<UGeoAreaListItemWidget>();
	UClass* MarkerClass = Settings.AreaMarkerWidget.TryLoadClass<UGeoAreaMarkerWidget>();
	if (!ScreenClass || !ItemClass || !MarkerClass)
	{
		UE_LOG(LogGeoSync, Error, TEXT("AreaEditor: widget classes missing (%s, %s, %s). Import Design/AreaEditor.dwocanvas.json with DwoCanvas."),
			*Settings.AreaEditorWidget.ToString(), *Settings.AreaListItemWidget.ToString(), *Settings.AreaMarkerWidget.ToString());
		return;
	}
	// The one place that knows which concrete pieces the editor is made of.
	UGeoAreaServerSubsystem* Server = GetGameInstance()->GetSubsystem<UGeoAreaServerSubsystem>();
	const FString Author = FGeoCommandLine::Get(GeoAreaEditorOptions::User, FString(FPlatformProcess::UserName()));
	Catalog = NewObject<UGeoAreaCatalog>(this);
	Catalog->Init(Server, Author);

	FGeoAreaEditorScreenParts Parts;
	Parts.Catalog = Catalog;
	Parts.Camera = GetPawn();
	Parts.Projector = GetPawn();
	Parts.Navigator = this;
	Parts.ItemClass = ItemClass;
	Parts.MarkerClass = MarkerClass;
	Screen = CreateWidget<UGeoAreaEditorWidget>(this, ScreenClass);
	Screen->AddToViewport();
	Screen->Init(Parts);
	Catalog->Start();
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: screen up, server %s, author %s"), *Server->Describe(), *Author);

	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(Screen->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	SetInputMode(Mode);

	if (Parts.Camera && Parts.Projector)
	{
		TWeakObjectPtr<AGeoAreaEditorController> WeakThis(this);
		Script = MakeShared<FGeoAreaEditorScript>(*Screen, *GetPawn(), *Parts.Camera, *Parts.Projector, [WeakThis]
		{
			if (AGeoAreaEditorController* Self = WeakThis.Get())
			{
				Self->ConsoleCommand(QuitCommand);
			}
		});
	}
}

void AGeoAreaEditorController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (CanBuildScreen())
	{
		BuildScreen();
	}
	if (Script)
	{
		Script->Tick(DeltaTime);
	}
}

bool AGeoAreaEditorController::ReturnToLobby()
{
	const UGeoLobbyLinkSubsystem* Link = GetGameInstance()->GetSubsystem<UGeoLobbyLinkSubsystem>();
	const FString Address = Link ? Link->GetLobbyAddress() : FString();
	if (Address.IsEmpty())
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: no lobby to go back to"));
		return false;
	}
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: back to the lobby at %s"), *Address);
	ClientTravel(Address, TRAVEL_Absolute);
	return true;
}

bool AGeoAreaEditorController::OpenTerrainEditor(const FString& AreaId)
{
	const FString Map = UGeoSyncSettings::Get().TerrainEditorMap;
	if (Map.IsEmpty() || !FPackageName::DoesPackageExist(Map))
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: terrain editor level not there yet (TerrainEditorMap='%s'), area %s"), *Map, *AreaId);
		return false;
	}
	UGameplayStatics::OpenLevel(this, FName(*Map), true, FString::Printf(TEXT("%s=%s"), AreaIdTravelOption, *AreaId));
	return true;
}
