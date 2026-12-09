#include "GeoCesium.h"

#include "Cesium3DTileset.h"
#include "CesiumGeoreference.h"
#include "Engine/World.h"
#include "EngineUtils.h"

ACesiumGeoreference* GeoCesium::FindGeoreference(const UWorld* World)
{
	if (World)
	{
		for (TActorIterator<ACesiumGeoreference> It(World); It; ++It)
		{
			return *It;
		}
	}
	return nullptr;
}

ACesium3DTileset* GeoCesium::SpawnTileset(UWorld* World, ACesiumGeoreference* Georeference, FName Name)
{
	if (!World)
	{
		return nullptr;
	}
	FActorSpawnParameters Params;
	Params.Name = Name;
	Params.ObjectFlags |= RF_Transient;
	ACesium3DTileset* Tileset = World->SpawnActor<ACesium3DTileset>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (Tileset)
	{
		// Bind the georeference first: left empty, Cesium would spawn a default one with its own origin.
		Tileset->SetGeoreference(Georeference);
		Tileset->SetCreatePhysicsMeshes(false);
	}
	return Tileset;
}
