#include "GeoGlobeImagery.h"

#include "Cesium3DTileset.h"
#include "CesiumUrlTemplateRasterOverlay.h"
#include "Dom/JsonObject.h"
#include "GeoCommandLine.h"
#include "GeoEllipsoid.h"
#include "GeoSyncLog.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"

/** imagery.json, as written by Tools/make_earth_imagery.py and make_detail_imagery.py. */
namespace GeoImageryFile
{
	const TCHAR* const Name = TEXT("imagery.json");
	const TCHAR* const Format = TEXT("format");
	const TCHAR* const RootTilesX = TEXT("rootTilesX");
	const TCHAR* const RootTilesY = TEXT("rootTilesY");
	const TCHAR* const MaxLevel = TEXT("maxLevel");
	const TCHAR* const TileSize = TEXT("tileSize");
	const TCHAR* const Source = TEXT("source");
	/** [west, south, east, north] in degrees; absent: the layer covers the earth. */
	const TCHAR* const Rectangle = TEXT("rectangle");
	constexpr int32 RectangleValues = 4;
	const TCHAR* const DefaultFormat = TEXT("jpg");
	const TCHAR* const ComponentSuffix = TEXT("Imagery");
	constexpr double MetersPerKm = 1000.0;

	bool Load(const FString& Dir, TSharedPtr<FJsonObject>& Out)
	{
		FString Text;
		return FFileHelper::LoadFileToString(Text, *FPaths::Combine(Dir, Name))
			&& FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), Out) && Out.IsValid();
	}

	bool ReadRectangle(const FJsonObject& Info, FGeoBounds& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Info.TryGetArrayField(Rectangle, Values) || Values->Num() != RectangleValues)
		{
			return false;
		}
		Out.West = (*Values)[0]->AsNumber();
		Out.South = (*Values)[1]->AsNumber();
		Out.East = (*Values)[2]->AsNumber();
		Out.North = (*Values)[3]->AsNumber();
		return true;
	}

	/** The layer's folder as an absolute path with forward slashes; empty when the layer names none. */
	FString FolderOf(const FGeoImageryLayer& Layer)
	{
		FString Dir = Layer.Folder;
		if (!Layer.FolderOption.IsEmpty())
		{
			FGeoCommandLine::Read(*Layer.FolderOption, Dir);
		}
		if (Dir.IsEmpty())
		{
			return Dir;
		}
		if (FPaths::IsRelative(Dir))
		{
			Dir = FPaths::Combine(FPaths::ProjectContentDir(), Dir);
		}
		return FPaths::ConvertRelativePathToFull(Dir);
	}
}

UCesiumRasterOverlay* UGeoGlobeImagery::AddLayer(ACesium3DTileset* Globe, const FGeoImageryLayer& Layer)
{
	FString Dir = GeoImageryFile::FolderOf(Layer);
	if (Dir.IsEmpty())
	{
		return nullptr;
	}
	TSharedPtr<FJsonObject> Info;
	if (!GeoImageryFile::Load(Dir, Info))
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: no %s imagery in %s"), *Layer.Name, *Dir);
		return nullptr;
	}
	UCesiumUrlTemplateRasterOverlay* Overlay = NewObject<UCesiumUrlTemplateRasterOverlay>(Globe, FName(Layer.Name + GeoImageryFile::ComponentSuffix));
	FString Format = GeoImageryFile::DefaultFormat;
	Info->TryGetStringField(GeoImageryFile::Format, Format);
	Dir.ReplaceInline(TEXT("\\"), TEXT("/"));
	// Tiles are stored north-up ({reverseY}); file:/// is read by Cesium's own asset accessor.
	Overlay->TemplateUrl = FString::Printf(TEXT("file:///%s/{z}/{x}/{reverseY}.%s"), *Dir, *Format);
	Overlay->Projection = ECesiumUrlTemplateRasterOverlayProjection::Geographic;
	Overlay->bSpecifyTilingScheme = true;
	Overlay->RootTilesX = Info->GetIntegerField(GeoImageryFile::RootTilesX);
	Overlay->RootTilesY = Info->GetIntegerField(GeoImageryFile::RootTilesY);
	FGeoBounds Covered;
	const bool bPartial = GeoImageryFile::ReadRectangle(*Info, Covered);
	if (bPartial)
	{
		Overlay->RectangleWest = Covered.West;
		Overlay->RectangleSouth = Covered.South;
		Overlay->RectangleEast = Covered.East;
		Overlay->RectangleNorth = Covered.North;
	}
	Overlay->MinimumLevel = 0;
	Overlay->MaximumLevel = Info->GetIntegerField(GeoImageryFile::MaxLevel);
	Overlay->TileWidth = Overlay->TileHeight = Info->GetIntegerField(GeoImageryFile::TileSize);
	Overlay->MaterialLayerKey = Layer.MaterialLayerKey;
	Globe->AddInstanceComponent(Overlay);
	Overlay->RegisterComponent();
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: %s imagery %s as %s (W %.4f S %.4f E %.4f N %.4f, levels 0-%d, %s)"), *Layer.Name, *Dir, *Layer.MaterialLayerKey,
		Overlay->RectangleWest, Overlay->RectangleSouth, Overlay->RectangleEast, Overlay->RectangleNorth, Overlay->MaximumLevel,
		*Info->GetStringField(GeoImageryFile::Source));

	if (bPartial && Layer.ShowWithinSizes > 0.0)
	{
		FRangedLayer Entry;
		Entry.Overlay = Overlay;
		Entry.Name = Layer.Name;
		Entry.SizeM = GeoEllipsoid::LongerSideOf(Covered);
		Entry.ShowWithinM = Entry.SizeM * Layer.ShowWithinSizes;
		Entry.HideBeyondM = Entry.SizeM * FMath::Max(Layer.HideBeyondSizes, Layer.ShowWithinSizes);
		Ranged.Add(Entry);
	}
	return Overlay;
}

void UGeoGlobeImagery::Build(ACesium3DTileset* Globe, const TArray<FGeoImageryLayer>& Layers)
{
	for (const FGeoImageryLayer& Layer : Layers)
	{
		if (UCesiumRasterOverlay* Overlay = AddLayer(Globe, Layer))
		{
			Overlays.Add(Overlay);
			LayerNames.Add(Layer.Name);
		}
	}
}

void UGeoGlobeImagery::UpdateForCamera(double CameraRangeM)
{
	for (FRangedLayer& Layer : Ranged)
	{
		UCesiumRasterOverlay* Overlay = Layer.Overlay.Get();
		if (!Overlay || Layer.SizeM <= 0.0)
		{
			continue;
		}
		// On within ShowWithinM, off beyond HideBeyondM: no flicker in between.
		const bool bShow = CameraRangeM < (Layer.bShown ? Layer.HideBeyondM : Layer.ShowWithinM);
		if (bShow == Layer.bShown)
		{
			continue;
		}
		Layer.bShown = bShow;
		if (bShow)
		{
			Overlay->Activate(true);
		}
		else
		{
			Overlay->Deactivate();
		}
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: %s imagery %s at %.0f km (layer %.0f km)"), *Layer.Name.ToLower(), bShow ? TEXT("shown") : TEXT("hidden"),
			CameraRangeM / GeoImageryFile::MetersPerKm, Layer.SizeM / GeoImageryFile::MetersPerKm);
	}
}
