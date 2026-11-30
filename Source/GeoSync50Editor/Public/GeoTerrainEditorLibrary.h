#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "GeoTerrainEditorLibrary.generated.h"

class ALandscape;
class ALandscapeProxy;

/**
 * Editor scripting helpers for Tools/import_terrain.py. The Landscape is the collision surface that the
 * dedicated server and every client share; clients see the Cesium tiles made from the same bake.
 */
UCLASS()
class GEOSYNC50EDITOR_API UGeoTerrainEditorLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/**
	 * Creates a Landscape in the editor world from a little-endian uint16 heightmap (Verts x Verts, row 0 first).
	 * World position of vertex (i, j) = Location + (i * Scale.X, j * Scale.Y, (v - 32768) * Scale.Z / 128).
	 * Verts - 1 must be a whole number of components (QuadsPerSection * SectionsPerComponent quads each).
	 */
	UFUNCTION(BlueprintCallable, Category = "GeoSync50|Terrain")
	static ALandscape* ImportHeightfield(const FString& HeightmapR16Path, int32 Verts, int32 QuadsPerSection, int32 SectionsPerComponent,
		FVector Location, FVector Scale, const FString& Label);

	/** Height (cm) of the Landscape collision at world X, Y; false when there is none there. */
	UFUNCTION(BlueprintCallable, Category = "GeoSync50|Terrain")
	static bool CollisionHeightAt(ALandscapeProxy* Landscape, double X, double Y, double& OutZ);
};
