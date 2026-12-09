#include "GeoTerrainSubsystem.h"

#include "Cesium3DTileset.h"
#include "CesiumGeoreference.h"
#include "EngineUtils.h"
#include "GameFramework/GameModeBase.h"
#include "GeoCesium.h"
#include "GeoCommandLine.h"
#include "GeoPlayOptions.h"
#include "GeoSyncLog.h"
#include "GeoSyncSettings.h"
#include "Misc/App.h"

namespace
{
	/** Name of the tileset actor the subsystem spawns. */
	const FName TerrainTilesName(TEXT("Terrain_Tiles"));

	/** The maps hold no tileset; one placed by hand would already have started loading in OnConstruction. */
	int32 RemovePlacedTilesets(UWorld& World)
	{
		int32 Removed = 0;
		for (TActorIterator<ACesium3DTileset> It(&World); It; ++It)
		{
			It->Destroy();
			++Removed;
		}
		return Removed;
	}
}

bool UGeoTerrainSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UGeoTerrainSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	ACesiumGeoreference* Georeference = GeoCesium::FindGeoreference(&InWorld);
	if (!Georeference)
	{
		return; // lobby and transition maps
	}
	const AGameModeBase* GameMode = InWorld.GetAuthGameMode();
	if (GameMode && GameMode->Implements<UGeoGlobeOwner>())
	{
		return; // that mode draws the earth itself (the area editor's whole globe), not the region terrain
	}

	const bool bDedicated = InWorld.GetNetMode() == NM_DedicatedServer;
	if (bDedicated || !FApp::CanEverRender())
	{
		const int32 Removed = RemovePlacedTilesets(InWorld);
		UE_LOG(LogGeoSync, Log, TEXT("Terrain: %s, Landscape collision only%s"), bDedicated ? TEXT("dedicated server") : TEXT("no rendering"),
			Removed ? *FString::Printf(TEXT(" (removed %d tileset(s) placed in the map)"), Removed) : TEXT(""));
		return;
	}

	const FString Url = FGeoCommandLine::Get(GeoPlayOptions::Tiles, UGeoSyncSettings::Get().TerrainTilesetUrl);
	if (Url.IsEmpty())
	{
		UE_LOG(LogGeoSync, Warning, TEXT("Terrain: no TerrainTilesetUrl, the ground is invisible"));
		return;
	}

	ACesium3DTileset* Tileset = GeoCesium::SpawnTileset(&InWorld, Georeference, TerrainTilesName);
	if (!Tileset)
	{
		UE_LOG(LogGeoSync, Error, TEXT("Terrain: could not spawn the tileset"));
		return;
	}
	Tileset->LogSelectionStats = FGeoCommandLine::Has(GeoPlayOptions::TilesLog);
	Tileset->SetTilesetSource(ETilesetSource::FromUrl);
	Tileset->SetUrl(Url);
	UE_LOG(LogGeoSync, Log, TEXT("Terrain: tiles from %s"), *Url);
}
