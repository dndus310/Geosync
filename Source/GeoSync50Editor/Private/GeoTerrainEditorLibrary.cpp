#include "GeoTerrainEditorLibrary.h"

#include "Editor.h"
#include "Engine/World.h"
#include "Landscape.h"
#include "LandscapeHeightfieldCollisionComponent.h"
#include "LandscapeInfo.h"
#include "Misc/FileHelper.h"

DEFINE_LOG_CATEGORY_STATIC(LogGeoTerrain, Log, All);

ALandscape* UGeoTerrainEditorLibrary::ImportHeightfield(const FString& HeightmapR16Path, int32 Verts, int32 QuadsPerSection,
	int32 SectionsPerComponent, FVector Location, FVector Scale, const FString& Label)
{
	UWorld* World = GEditor ? GEditor->GetEditorWorldContext().World() : nullptr;
	if (!World)
	{
		UE_LOG(LogGeoTerrain, Error, TEXT("ImportHeightfield: no editor world"));
		return nullptr;
	}
	const int32 QuadsPerComponent = QuadsPerSection * SectionsPerComponent;
	if (Verts < 2 || QuadsPerComponent <= 0 || (Verts - 1) % QuadsPerComponent != 0)
	{
		UE_LOG(LogGeoTerrain, Error, TEXT("ImportHeightfield: %d verts is not a whole number of %d-quad components"), Verts, QuadsPerComponent);
		return nullptr;
	}
	TArray<uint8> Bytes;
	if (!FFileHelper::LoadFileToArray(Bytes, *HeightmapR16Path) || Bytes.Num() != Verts * Verts * 2)
	{
		UE_LOG(LogGeoTerrain, Error, TEXT("ImportHeightfield: %s is missing or not %d x %d uint16"), *HeightmapR16Path, Verts, Verts);
		return nullptr;
	}
	TArray<uint16> Heights;
	Heights.SetNumUninitialized(Verts * Verts);
	for (int32 k = 0; k < Heights.Num(); ++k)
	{
		Heights[k] = static_cast<uint16>(Bytes[2 * k] | (Bytes[2 * k + 1] << 8));
	}

	ALandscape* Landscape = World->SpawnActor<ALandscape>(Location, FRotator::ZeroRotator);
	Landscape->SetActorRelativeScale3D(Scale);

	TMap<FGuid, TArray<uint16>> HeightPerLayer;
	HeightPerLayer.Add(FGuid(), MoveTemp(Heights));
	TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialLayersPerLayer;
	MaterialLayersPerLayer.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());

	Landscape->Import(FGuid::NewGuid(), 0, 0, Verts - 1, Verts - 1, SectionsPerComponent, QuadsPerSection, HeightPerLayer,
		*HeightmapR16Path, MaterialLayersPerLayer, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());

	if (ULandscapeInfo* Info = Landscape->GetLandscapeInfo())
	{
		Info->UpdateLayerInfoMap(Landscape);
	}
	if (!Label.IsEmpty())
	{
		Landscape->SetActorLabel(Label);
	}
	UE_LOG(LogGeoTerrain, Log, TEXT("ImportHeightfield: %d x %d verts, %d components, location %s, scale %s"),
		Verts, Verts, Landscape->LandscapeComponents.Num(), *Location.ToString(), *Scale.ToString());
	return Landscape;
}

bool UGeoTerrainEditorLibrary::CollisionHeightAt(ALandscapeProxy* Landscape, double X, double Y, double& OutZ)
{
	if (!Landscape)
	{
		return false;
	}
	for (EHeightfieldSource Source : {EHeightfieldSource::Complex, EHeightfieldSource::Editor})
	{
		const TOptional<float> Z = Landscape->GetHeightAtLocation(FVector(X, Y, 0.0), Source);
		if (Z.IsSet())
		{
			OutZ = Z.GetValue();
			return true;
		}
	}
	return false;
}
