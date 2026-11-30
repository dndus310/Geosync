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
class GEOSYNC50_API AGeoPlayerState : public APlayerState
{
	GENERATED_BODY()

public:
	AGeoPlayerState();

	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void CopyProperties(APlayerState* PlayerState) override;

	UFUNCTION(BlueprintPure, Category = "GeoSync50")
	bool IsReady() const { return bReady; }

	UFUNCTION(BlueprintPure, Category = "GeoSync50")
	const FGeoMgrsFix& GetMgrs() const { return Mgrs; }

	/** Server only. */
	void SetReady(bool bInReady);

	/** Server only. */
	void SetMgrs(const FGeoMgrsFix& InFix);

protected:
	UPROPERTY(ReplicatedUsing = OnRep_Ready, BlueprintReadOnly, Category = "GeoSync50")
	bool bReady = false;

	UPROPERTY(ReplicatedUsing = OnRep_Mgrs, BlueprintReadOnly, Category = "GeoSync50")
	FGeoMgrsFix Mgrs;

	UFUNCTION()
	void OnRep_Ready();

	UFUNCTION()
	void OnRep_Mgrs();
};
