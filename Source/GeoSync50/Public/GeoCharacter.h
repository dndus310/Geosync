#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "GeoCharacter.generated.h"

class UStaticMeshComponent;

/** Standard server-authoritative character (CharacterMovementComponent prediction and correction). */
UCLASS()
class GEOSYNC50_API AGeoCharacter : public ACharacter
{
	GENERATED_BODY()

public:
	AGeoCharacter();

	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;

private:
	void MoveForward(float Value);
	void MoveRight(float Value);

	/** Placeholder body so players can see each other. */
	UPROPERTY(VisibleAnywhere, Category = "GeoSync50")
	TObjectPtr<UStaticMeshComponent> Body;
};
