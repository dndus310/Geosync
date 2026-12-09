#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "GeoAreaRepository.h"
#include "GeoAreaServerSubsystem.generated.h"

class FJsonObject;

/**
 * The training areas kept by Tools/AreaServer, over REST (FHttpModule, JSON bodies). Everything about that
 * server's contract (routes, field names, error codes) is in this class's .cpp and nowhere else.
 * Address: UGeoSyncSettings::AreaServerUrl, command line -AreaServerUrl=http://host:port.
 */
UCLASS()
class GEOSYNC50_API UGeoAreaServerSubsystem : public UGameInstanceSubsystem, public IGeoAreaRepository
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// IGeoAreaRepository
	virtual void FetchList(int32 IfRev, FListDone Done) override;
	virtual void Create(const FGeoTrainingArea& Draft, FItemDone Done) override;
	virtual void Rename(const FString& Id, const FString& NewName, int32 Rev, FItemDone Done) override;
	virtual void Delete(const FString& Id, int32 Rev, FDone Done) override;
	virtual FString Describe() const override { return BaseUrl; }

private:
	using FJsonDone = TFunction<void(const FGeoAreaResult&, TSharedPtr<FJsonObject>)>;
	void Send(const TCHAR* Verb, const FString& Path, const FString& Body, FJsonDone Done);

	FString BaseUrl;
};
