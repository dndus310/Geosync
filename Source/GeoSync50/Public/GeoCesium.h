#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "GeoCesium.generated.h"

class ACesium3DTileset;
class ACesiumGeoreference;
class UWorld;

/** What the game does with Cesium actors, in one place (the maps hold a georeference and no tileset). */
namespace GeoCesium
{
	/** The map's georeference; null on maps without one (lobby, transition). */
	GEOSYNC50_API ACesiumGeoreference* FindGeoreference(const UWorld* World);

	/**
	 * A transient tileset bound to Georeference, without physics meshes (the Landscape is the only ground
	 * collision). The caller sets its source. Null when the spawn fails.
	 */
	GEOSYNC50_API ACesium3DTileset* SpawnTileset(UWorld* World, ACesiumGeoreference* Georeference, FName Name);
}

/**
 * A game mode that draws the earth itself (the area editor's whole globe) implements this: the region terrain
 * (UGeoTerrainSubsystem) then stays out of its world. Keeps the terrain code from knowing each such mode by name.
 */
UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UGeoGlobeOwner : public UInterface
{
	GENERATED_BODY()
};

class GEOSYNC50_API IGeoGlobeOwner
{
	GENERATED_BODY()
};
