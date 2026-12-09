#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GeoTrainingArea.h"
#include "GeoAreaServerSubsystem.generated.h"

/** Outcome of one request to the training area server. */
struct FGeoAreaResult
{
	/** HTTP status; 0 = no connection or no answer within the timeout. */
	int32 Code = 0;
	/** Server error code from {"detail":{"code":...}}: name_taken, stale, not_found, ... */
	FString ErrorCode;
	FString Message;

	bool Ok() const { return Code >= 200 && Code < 300; }
	bool NotModified() const { return Code == 304; }
	bool NoConnection() const { return Code == 0; }
};

/**
 * REST client of Tools/AreaServer (same pattern as TestGLTF's UAssetServerSubsystem): one GameInstance
 * subsystem, FHttpModule requests, JSON bodies, a 10 s timeout. Server address: UGeoSyncSettings::AreaServerUrl,
 * command line -AreaServerUrl=http://host:port.
 *
 * Also remembers the lobby the player came from, so the area editor can go back to it.
 */
UCLASS()
class GEOSYNC50_API UGeoAreaServerSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	const FString& GetBaseUrl() const { return BaseUrl; }

	using FListDone = TFunction<void(const FGeoAreaResult&, int32 /*ListRev*/, const TArray<FGeoTrainingArea>&)>;
	using FItemDone = TFunction<void(const FGeoAreaResult&, const FGeoTrainingArea&)>;
	using FDone = TFunction<void(const FGeoAreaResult&)>;

	/** GET /areas?if_rev=. IfRev < 0 always returns the list; a 304 result means nothing changed. */
	void FetchList(int32 IfRev, FListDone Done);
	void Create(const FGeoTrainingArea& Draft, FItemDone Done);
	void RenameArea(const FString& Id, const FString& NewName, int32 Rev, FItemDone Done);
	void Delete(const FString& Id, int32 Rev, FDone Done);

	/** "host:port" of the lobby server the player left for the area editor (empty if started there). */
	FString LobbyAddress;

private:
	void Send(const FString& Verb, const FString& Path, const FString& Body, TFunction<void(const FGeoAreaResult&, TSharedPtr<class FJsonObject>)> Done);

	FString BaseUrl;
};
