#include "GeoCharacter.h"

#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GeoPlayOptions.h"
#include "GeoPlaySettings.h"
#include "UObject/ConstructorHelpers.h"

AGeoCharacter::AGeoCharacter()
{
	const FGeoCharacterTuning& Tuning = UGeoPlaySettings::Get().Character;
	GetCapsuleComponent()->InitCapsuleSize(Tuning.CapsuleRadiusCm, Tuning.CapsuleHalfHeightCm);
	bUseControllerRotationYaw = true;

	Body = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Body"));
	Body->SetupAttachment(GetCapsuleComponent());
	Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	ConstructorHelpers::FObjectFinder<UStaticMesh> BodyMesh(*Tuning.BodyMesh.ToString());
	if (BodyMesh.Succeeded())
	{
		Body->SetStaticMesh(BodyMesh.Object);
		// Stretch the mesh to the capsule: as wide as its diameter, as tall as its full height.
		const double Size = FMath::Max(Tuning.BodyMeshSizeCm, 1.f);
		const double Wide = 2.0 * Tuning.CapsuleRadiusCm / Size;
		Body->SetRelativeScale3D(FVector(Wide, Wide, 2.0 * Tuning.CapsuleHalfHeightCm / Size));
	}

	UCharacterMovementComponent* Move = GetCharacterMovement();
	Move->MaxWalkSpeed = Tuning.MaxWalkSpeed;
	Move->NetworkSmoothingMode = ENetworkSmoothingMode::Exponential;
}

void AGeoCharacter::SetupPlayerInputComponent(UInputComponent* PlayerInputComponent)
{
	Super::SetupPlayerInputComponent(PlayerInputComponent);
	PlayerInputComponent->BindAxis(GeoInputNames::MoveForward, this, &AGeoCharacter::MoveForward);
	PlayerInputComponent->BindAxis(GeoInputNames::MoveRight, this, &AGeoCharacter::MoveRight);
	PlayerInputComponent->BindAxis(GeoInputNames::Turn, this, &APawn::AddControllerYawInput);
	PlayerInputComponent->BindAxis(GeoInputNames::LookUp, this, &APawn::AddControllerPitchInput);
	PlayerInputComponent->BindAction(GeoInputNames::Jump, IE_Pressed, this, &ACharacter::Jump);
	PlayerInputComponent->BindAction(GeoInputNames::Jump, IE_Released, this, &ACharacter::StopJumping);
}

void AGeoCharacter::MoveForward(float Value)
{
	if (Controller && Value != 0.f)
	{
		AddMovementInput(FRotator(0.0, Controller->GetControlRotation().Yaw, 0.0).Vector(), Value);
	}
}

void AGeoCharacter::MoveRight(float Value)
{
	if (Controller && Value != 0.f)
	{
		AddMovementInput(FRotationMatrix(FRotator(0.0, Controller->GetControlRotation().Yaw, 0.0)).GetUnitAxis(EAxis::Y), Value);
	}
}
