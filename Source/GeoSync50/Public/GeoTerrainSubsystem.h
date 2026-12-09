#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "GeoTerrainSubsystem.generated.h"

/**
 * Decides who loads the Cesium terrain tiles in a game world that has a CesiumGeoreference.
 * - Dedicated server and clients without rendering (-nullrhi bots): no tileset at all. They move on the
 *   baked Landscape collision, which is the same surface. (The maps hold no tileset: a placed one starts
 *   loading during map load, and Cesium's shared request cache then crashes processes that open it at once.)
 * - Rendering clients: spawns one Cesium3DTileset from UGeoSyncSettings::TerrainTilesetUrl (or -geotiles=<url>)
 *   on the map's georeference, without physics meshes, so the Landscape stays the only ground collision.
 *   -geotileslog turns on Cesium's tile selection statistics in the log (option names: GeoPlayOptions).
 * Worlds whose game mode implements IGeoGlobeOwner (it draws the earth itself) are left alone.
 */
UCLASS()
class GEOSYNC50_API UGeoTerrainSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
};
