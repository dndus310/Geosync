#include "GeoAreaEditorPawn.h"

#include "Camera/CameraComponent.h"
#include "CesiumGeoreference.h"
#include "EngineUtils.h"
#include "Engine/DirectionalLight.h"

AGeoAreaEditorPawn::AGeoAreaEditorPawn()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetFieldOfView(60.f);
	RootComponent = Camera;
}

void AGeoAreaEditorPawn::BeginPlay()
{
	Super::BeginPlay();
	for (TActorIterator<ACesiumGeoreference> It(GetWorld()); It; ++It)
	{
		Georeference = *It;
		break;
	}
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		Sun = *It;  // follows the camera: the part of the globe in view is always lit (no night side)
		break;
	}
	ApplyView();
}

void AGeoAreaEditorPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (FlyTime < FlyDuration)
	{
		FlyTime = FMath::Min(FlyTime + DeltaSeconds, FlyDuration);
		const double T = FMath::InterpEaseInOut(0.0, 1.0, FlyTime / FlyDuration, 2.0);
		Latitude = FMath::Lerp(FlyFrom[0], FlyGoal[0], T);
		Longitude = FMath::Fmod(FMath::Lerp(FlyFrom[1], FlyGoal[1], T) + 540.0, 360.0) - 180.0;
		// Altitude in log space: a fly from 1500 km down to 30 km does not crawl at the end.
		AltitudeM = FMath::Exp(FMath::Lerp(FMath::Loge(FlyFrom[2]), FMath::Loge(FlyGoal[2]), T));
	}
	ApplyView();
}

void AGeoAreaEditorPawn::ApplyView()
{
	if (!Georeference)
	{
		return;
	}
	const FVector Eye = Georeference->TransformLongitudeLatitudeHeightPositionToUnreal(FVector(Longitude, Latitude, AltitudeM));
	const FVector Below = Georeference->TransformLongitudeLatitudeHeightPositionToUnreal(FVector(Longitude, Latitude, 0.0));
	const double NorthLat = FMath::Min(Latitude + 0.01, 89.99);
	const FVector NorthPoint = Georeference->TransformLongitudeLatitudeHeightPositionToUnreal(FVector(Longitude, NorthLat, AltitudeM));
	const FVector Forward = (Below - Eye).GetSafeNormal();
	const FVector North = (NorthPoint - Eye).GetSafeNormal();
	SetActorLocationAndRotation(Eye, FRotationMatrix::MakeFromXZ(Forward, North).Rotator());
	if (Sun)
	{
		// Light from over the viewer's shoulder (tilted 25 degrees towards north) so relief would still shade.
		const FVector LightDir = (Forward - North * 0.47).GetSafeNormal();
		Sun->SetActorRotation(LightDir.Rotation());
	}
}

void AGeoAreaEditorPawn::OrbitByPixels(const FVector2D& DeltaPx, float ViewportHeightPx)
{
	if (ViewportHeightPx <= 1.f)
	{
		return;
	}
	FlyDuration = 0.f;
	// Ground metres per pixel at the screen centre (vertical FOV from the 60 deg horizontal one is close enough).
	const double MetresPerPx = 2.0 * AltitudeM * FMath::Tan(FMath::DegreesToRadians(30.0)) / ViewportHeightPx;
	const double MetresPerDegLat = 111320.0;
	const double CosLat = FMath::Max(FMath::Cos(FMath::DegreesToRadians(Latitude)), 0.05);
	// Dragging right moves the ground right: the camera goes west.
	Longitude -= DeltaPx.X * MetresPerPx / (MetresPerDegLat * CosLat);
	Latitude += DeltaPx.Y * MetresPerPx / MetresPerDegLat;
	Latitude = FMath::Clamp(Latitude, -85.0, 85.0);
	Longitude = FMath::Fmod(Longitude + 540.0, 360.0) - 180.0;
}

void AGeoAreaEditorPawn::Zoom(float WheelDelta)
{
	FlyDuration = 0.f;
	AltitudeM = FMath::Clamp(AltitudeM * FMath::Pow(0.8, WheelDelta), MinAltitudeM, MaxAltitudeM);
}

void AGeoAreaEditorPawn::FlyTo(double InLatitude, double InLongitude, double InAltitudeM, float Seconds)
{
	FlyFrom[0] = Latitude;
	FlyFrom[1] = Longitude;
	FlyFrom[2] = AltitudeM;
	FlyGoal[0] = FMath::Clamp(InLatitude, -85.0, 85.0);
	// Take the short way round in longitude.
	double Goal = InLongitude;
	while (Goal - Longitude > 180.0) { Goal -= 360.0; }
	while (Goal - Longitude < -180.0) { Goal += 360.0; }
	FlyGoal[1] = Goal;
	FlyGoal[2] = FMath::Clamp(InAltitudeM, MinAltitudeM, MaxAltitudeM);
	FlyTime = 0.f;
	FlyDuration = FMath::Max(Seconds, 0.01f);
}
