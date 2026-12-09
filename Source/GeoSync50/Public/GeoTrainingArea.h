#pragma once

#include "CoreMinimal.h"
#include "GeoEllipsoid.h"
#include "GeoTrainingArea.generated.h"

/** Where a training area is: its centre (the centre of a 1 m MGRS cell), that cell's reference, and its bounds. */
struct FGeoAreaPlacement
{
	FGeoLatLon Center;
	FString Mgrs;
	FGeoBounds Bounds;
};

/**
 * One training area of the area editor. Saved items carry the server's Id and Rev; drafts exist only on this
 * client (bDraft, LocalId) until "생성하기" succeeds. Pure data: how it travels to a server is the repository's business.
 */
USTRUCT(BlueprintType)
struct GEOSYNC50_API FGeoTrainingArea
{
	GENERATED_BODY()

	/** Server id (empty for a draft). */
	UPROPERTY(BlueprintReadOnly, Category = "Area") FString Id;
	/** Client-only key of a draft. Saved items use Id as their key. */
	UPROPERTY(BlueprintReadOnly, Category = "Area") FString LocalId;
	UPROPERTY(BlueprintReadOnly, Category = "Area") FString Name;
	UPROPERTY(BlueprintReadOnly, Category = "Area") FString Author;
	UPROPERTY(BlueprintReadOnly, Category = "Area") FString CreatedAt;
	UPROPERTY(BlueprintReadOnly, Category = "Area") FString UpdatedAt;
	UPROPERTY(BlueprintReadOnly, Category = "Area") double CenterLat = 0.0;
	UPROPERTY(BlueprintReadOnly, Category = "Area") double CenterLon = 0.0;
	UPROPERTY(BlueprintReadOnly, Category = "Area") FString Mgrs;
	UPROPERTY(BlueprintReadOnly, Category = "Area") double South = 0.0;
	UPROPERTY(BlueprintReadOnly, Category = "Area") double West = 0.0;
	UPROPERTY(BlueprintReadOnly, Category = "Area") double North = 0.0;
	UPROPERTY(BlueprintReadOnly, Category = "Area") double East = 0.0;
	UPROPERTY(BlueprintReadOnly, Category = "Area") int32 Rev = 0;
	UPROPERTY(BlueprintReadOnly, Category = "Area") bool bDraft = false;
	UPROPERTY(BlueprintReadOnly, Category = "Area") bool bHasLocation = false;

	FString Key() const { return bDraft ? LocalId : Id; }
	FGeoLatLon Center() const { return FGeoLatLon{CenterLat, CenterLon}; }
	FGeoBounds Bounds() const { return FGeoBounds{South, West, North, East}; }
	void Place(const FGeoAreaPlacement& Placement);

	/** Trimmed and case-folded for comparison (same rule as the server's name_key; NFC is left to the server). */
	static FString NameKey(const FString& Name);
};
