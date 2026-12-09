#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "GeoTrainingArea.h"
#include "GeoAreaRepository.generated.h"

/** Why a request to the store of training areas did not succeed. */
enum class EGeoAreaError : uint8
{
	None,
	NoConnection,  // no answer (server off, timeout)
	NameTaken,     // another area already has that name
	Stale,         // someone else changed the item first
	NotFound,      // the item is gone (deleted by someone else)
	Other          // see Message
};

/** Outcome of one request. */
struct FGeoAreaResult
{
	EGeoAreaError Error = EGeoAreaError::None;
	/** Nothing changed since the revision the caller already has (list requests only). */
	bool bNotModified = false;
	/** Transport status for logs (HTTP status for the REST store; 0 = no answer). */
	int32 Code = 0;
	/** The store's own words for an Other error, when it gave any. */
	FString Message;

	bool Ok() const { return Error == EGeoAreaError::None && !bNotModified; }
	bool NotModified() const { return bNotModified; }
	bool NoConnection() const { return Error == EGeoAreaError::NoConnection; }
};

/**
 * Where training areas are kept. The area editor only knows this; UGeoAreaServerSubsystem implements it over
 * REST (Tools/AreaServer), and a test can put anything else behind it.
 */
UINTERFACE(MinimalAPI, meta = (CannotImplementInterfaceInBlueprint))
class UGeoAreaRepository : public UInterface
{
	GENERATED_BODY()
};

class GEOSYNC50_API IGeoAreaRepository
{
	GENERATED_BODY()

public:
	using FListDone = TFunction<void(const FGeoAreaResult&, int32 /*ListRev*/, const TArray<FGeoTrainingArea>&)>;
	using FItemDone = TFunction<void(const FGeoAreaResult&, const FGeoTrainingArea&)>;
	using FDone = TFunction<void(const FGeoAreaResult&)>;

	/** The list, or "not modified" when IfRev (>= 0) is still the store's revision. */
	virtual void FetchList(int32 IfRev, FListDone Done) = 0;
	virtual void Create(const FGeoTrainingArea& Draft, FItemDone Done) = 0;
	virtual void Rename(const FString& Id, const FString& NewName, int32 Rev, FItemDone Done) = 0;
	virtual void Delete(const FString& Id, int32 Rev, FDone Done) = 0;
	/** What this store is, for the log (its address). */
	virtual FString Describe() const = 0;
};
