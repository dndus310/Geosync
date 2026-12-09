#pragma once

#include "CoreMinimal.h"
#include "GeoTrainingArea.generated.h"

class FJsonObject;

/**
 * One training area of the area editor (Tools/AreaServer). Saved items carry the server's Id and Rev;
 * drafts exist only on this client (bDraft, LocalId) until "생성하기" succeeds.
 */
USTRUCT(BlueprintType)
struct GEOSYNC50_API FGeoTrainingArea
{
	GENERATED_BODY()

	/** Server id (empty for a draft). */
	UPROPERTY(BlueprintReadOnly, Category = "Area") FString Id;
	/** Client-only key of a draft ("draft-1"...). Saved items use Id as their key. */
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

	/** Reads one item of GET /areas. */
	static bool FromJson(const TSharedPtr<FJsonObject>& Obj, FGeoTrainingArea& Out);
	/** Body of POST /areas. */
	TSharedRef<FJsonObject> ToCreateJson() const;

	/** Trimmed, NFC is left to the server; case-folded for comparison (same rule as the server's name_key). */
	static FString NameKey(const FString& Name);
	static constexpr int32 NameMaxChars = 40;
};
