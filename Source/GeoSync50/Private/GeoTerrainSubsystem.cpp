#include "GeoTerrainSubsystem.h"

#include "Cesium3DTileset.h"
#include "CesiumGeoreference.h"
#include "GeoAreaEditorController.h"
#include "EngineUtils.h"
#include "GeoSyncLog.h"
#include "GeoSyncSettings.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

bool UGeoTerrainSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UGeoTerrainSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	ACesiumGeoreference* Georeference = nullptr;
	for (TActorIterator<ACesiumGeoreference> It(&InWorld); It; ++It)
	{
		Georeference = *It;
		break;
	}
	if (!Georeference)
	{
		return; // lobby and transition maps
	}
	if (InWorld.GetAuthGameMode() && InWorld.GetAuthGameMode()->IsA<AGeoAreaEditorGameMode>())
	{
		return; // the area editor shows the whole globe (its own ellipsoid tileset), not the region terrain
	}

	const bool bDedicated = InWorld.GetNetMode() == NM_DedicatedServer;
	if (bDedicated || !FApp::CanEverRender())
	{
		// The maps hold no tileset; one placed by hand would already have started loading in OnConstruction.
		int32 Removed = 0;
		for (TActorIterator<ACesium3DTileset> It(&InWorld); It; ++It)
		{
			It->Destroy();
			++Removed;
		}
		UE_LOG(LogGeoSync, Log, TEXT("Terrain: %s, Landscape collision only%s"), bDedicated ? TEXT("dedicated server") : TEXT("no rendering"),
			Removed ? *FString::Printf(TEXT(" (removed %d tileset(s) placed in the map)"), Removed) : TEXT(""));
		return;
	}

	FString Url = UGeoSyncSettings::Get().TerrainTilesetUrl;
	FParse::Value(FCommandLine::Get(), TEXT("-geotiles="), Url);
	if (Url.IsEmpty())
	{
		UE_LOG(LogGeoSync, Warning, TEXT("Terrain: no TerrainTilesetUrl, the ground is invisible"));
		return;
	}

	FActorSpawnParameters Params;
	Params.Name = TEXT("Terrain_Tiles");
	Params.ObjectFlags |= RF_Transient;
	ACesium3DTileset* Tileset = InWorld.SpawnActor<ACesium3DTileset>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (!Tileset)
	{
		UE_LOG(LogGeoSync, Error, TEXT("Terrain: could not spawn the tileset"));
		return;
	}
	// Bind the georeference first: left empty, Cesium would spawn a default one with its own origin.
	Tileset->SetGeoreference(Georeference);
	Tileset->LogSelectionStats = FParse::Param(FCommandLine::Get(), TEXT("geotileslog"));
	Tileset->SetCreatePhysicsMeshes(false);
	Tileset->SetTilesetSource(ETilesetSource::FromUrl);
	Tileset->SetUrl(Url);
	UE_LOG(LogGeoSync, Log, TEXT("Terrain: tiles from %s"), *Url);
}
