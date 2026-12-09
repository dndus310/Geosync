#include "GeoTerrainEditorLibrary.h"

#include "Editor.h"
#include "Engine/World.h"
#include "Landscape.h"
#include "LandscapeHeightfieldCollisionComponent.h"
#include "LandscapeInfo.h"
#include "Misc/FileHelper.h"

DEFINE_LOG_CATEGORY_STATIC(LogGeoTerrain, Log, All);

namespace
{
	/** .r16: unsigned 16-bit heights, little-endian, row by row. */
	constexpr int32 BytesPerHeight = 2;

	/** A landscape needs a whole number of components: (Verts - 1) quads split into components of QuadsPerComponent. */
	bool FitsComponents(int32 Verts, int32 QuadsPerComponent)
	{
		return Verts >= 2 && QuadsPerComponent > 0 && (Verts - 1) % QuadsPerComponent == 0;
	}

	/** Verts x Verts heights from a .r16 file; false when the file is missing or of another size. */
	bool ReadHeights(const FString& Path, int32 Verts, TArray<uint16>& Out)
	{
		TArray<uint8> Bytes;
		if (!FFileHelper::LoadFileToArray(Bytes, *Path) || Bytes.Num() != Verts * Verts * BytesPerHeight)
		{
			return false;
		}
		Out.SetNumUninitialized(Verts * Verts);
		for (int32 Index = 0; Index < Out.Num(); ++Index)
		{
			const uint8* Sample = &Bytes[Index * BytesPerHeight];
			Out[Index] = static_cast<uint16>(Sample[0] | (Sample[1] << 8));
		}
		return true;
	}

	/** One edit layer holding the heights, no material layers. */
	void ImportInto(ALandscape* Landscape, TArray<uint16>&& Heights, int32 Verts, int32 QuadsPerSection, int32 SectionsPerComponent, const FString& SourcePath)
	{
		TMap<FGuid, TArray<uint16>> HeightPerLayer;
		HeightPerLayer.Add(FGuid(), MoveTemp(Heights));
		TMap<FGuid, TArray<FLandscapeImportLayerInfo>> MaterialLayersPerLayer;
		MaterialLayersPerLayer.Add(FGuid(), TArray<FLandscapeImportLayerInfo>());
		Landscape->Import(FGuid::NewGuid(), 0, 0, Verts - 1, Verts - 1, SectionsPerComponent, QuadsPerSection, HeightPerLayer,
			*SourcePath, MaterialLayersPerLayer, ELandscapeImportAlphamapType::Additive, TArrayView<const FLandscapeLayer>());
		if (ULandscapeInfo* Info = Landscape->GetLandscapeInfo())
		{
			Info->UpdateLayerInfoMap(Landscape);
		}
	}
}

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
	if (!FitsComponents(Verts, QuadsPerComponent))
	{
		UE_LOG(LogGeoTerrain, Error, TEXT("ImportHeightfield: %d verts is not a whole number of %d-quad components"), Verts, QuadsPerComponent);
		return nullptr;
	}
	TArray<uint16> Heights;
	if (!ReadHeights(HeightmapR16Path, Verts, Heights))
	{
		UE_LOG(LogGeoTerrain, Error, TEXT("ImportHeightfield: %s is missing or not %d x %d uint16"), *HeightmapR16Path, Verts, Verts);
		return nullptr;
	}

	ALandscape* Landscape = World->SpawnActor<ALandscape>(Location, FRotator::ZeroRotator);
	Landscape->SetActorRelativeScale3D(Scale);
	ImportInto(Landscape, MoveTemp(Heights), Verts, QuadsPerSection, SectionsPerComponent, HeightmapR16Path);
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
