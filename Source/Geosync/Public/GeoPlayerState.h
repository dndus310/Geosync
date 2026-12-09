#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerState.h"
#include "GeoMgrsFix.h"
#include "GeoPlayerState.generated.h"

/**
 * Carries lobby readiness and the server-computed MGRS fix. The fix lives here, not on the
 * character, so every client sees all 50 players' MGRS even when their characters are not relevant.
 */
UCLASS()
class GEOSYNC_API AGeoPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	AGeoPlayerState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void CopyProperties(APlayerState* PlayerState) override;

	UFUNCTION(BlueprintPure, Category = "Geosync")
	bool IsReady() const { return bReady; }

	UFUNCTION(BlueprintPure, Category = "Geosync")
	const FGeoMgrsFix& GetMgrs() const { return Mgrs; }

	/** The lobby host: the earliest player still connected. Only the host can start the travel to the field. */
	UFUNCTION(BlueprintPure, Category = "Geosync")
	bool IsHost() const { return bHost; }

	/** 1 for the first player to log in to the lobby, then 2, 3, ...; 0 before the server sets it. */
	UFUNCTION(BlueprintPure, Category = "Geosync")
	int32 GetJoinOrder() const { return JoinOrder; }

	/** Server only. */
	void SetReady(bool bInReady);

	/** Server only. */
	void SetHost(bool bInHost);

	/** Server only. */
	void SetJoinOrder(int32 InOrder);

	/** Server only. */
	void SetMgrs(const FGeoMgrsFix& InFix);

protected:
	UPROPERTY(ReplicatedUsing = OnRep_Ready, BlueprintReadOnly, Category = "Geosync")
	bool bReady = false;

	UPROPERTY(ReplicatedUsing = OnRep_Mgrs, BlueprintReadOnly, Category = "Geosync")
	FGeoMgrsFix Mgrs;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Geosync")
	bool bHost = false;

	UPROPERTY(Replicated, BlueprintReadOnly, Category = "Geosync")
	int32 JoinOrder = 0;

	UFUNCTION()
	void OnRep_Ready();

	UFUNCTION()
	void OnRep_Mgrs();
};
