#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "GeoMgrs.h"
#include "GeoMgrsTracking.h"
#include "GeoWorldGameMode.generated.h"

/**
 * World map: the server's timers and the pieces they run. Spawns everyone on a grid around the PlayerStart
 * (FGeoSpawnGrid, dropped onto the ground with FGeoGroundProbe), computes each player's MGRS fix
 * (FGeoMgrsFixUpdater; the only place MGRS is computed) and writes the server's MGRS log (FGeoMgrsServerLog).
 */
UCLASS()
class GEOSYNC50_API AGeoWorldGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	AGeoWorldGameMode();

	virtual void InitGame(const FString& MapName, const FString& Options, FString& ErrorMessage) override;
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual APawn* SpawnDefaultPawnFor_Implementation(AController* NewPlayer, AActor* StartSpot) override;

	const FGeoFrame& GetFrame() const { return Frame; }

	/** Ground position (cm) for an MGRS reference, by tracing down onto the collision. Server only. */
	bool MgrsToGround(const FString& Mgrs, FVector& OutGroundCm, FString& OutError) const;

private:
	void UpdateFixes();
	void AppendLog();
	int32 NowMs() const;

	FGeoFrame Frame;
	FGeoMgrsServerLog ServerLog;
	int32 SpawnCount = 0;
	FTimerHandle UpdateTimer;
	FTimerHandle LogTimer;
};
