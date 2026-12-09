#include "GeoAreaEditorPawn.h"

#include "Camera/CameraComponent.h"
#include "CesiumGeoreference.h"
#include "Components/SkyAtmosphereComponent.h"
#include "Engine/DirectionalLight.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "GeoCesium.h"
#include "GeoCommandLine.h"
#include "HAL/PlatformTime.h"

namespace
{
	constexpr float EngineDefaultHaze = 1.f;
}

AGeoAreaEditorPawn::AGeoAreaEditorPawn()
	: Rig(UGeoAreaEditorSettings::Get().Camera)
{
	const FGeoGlobeCameraTuning& Tuning = UGeoAreaEditorSettings::Get().Camera;
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PrePhysics;
	Camera = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	Camera->SetFieldOfView(Tuning.FieldOfViewDeg);
	FPostProcessSettings& PP = Camera->PostProcessSettings;
	PP.bOverride_AutoExposureMethod = true;
	PP.AutoExposureMethod = AEM_Manual;
	PP.bOverride_AutoExposureApplyPhysicalCameraExposure = true;
	PP.AutoExposureApplyPhysicalCameraExposure = false;
	PP.bOverride_AutoExposureBias = true;
	PP.AutoExposureBias = Tuning.ExposureBias;
	RootComponent = Camera;
}

void AGeoAreaEditorPawn::BeginPlay()
{
	Super::BeginPlay();
	Georeference = GeoCesium::FindGeoreference(GetWorld());
	for (TActorIterator<ADirectionalLight> It(GetWorld()); It; ++It)
	{
		Sun = *It;
		break;
	}
	SetUpPicture();
	ApplyView();
}

void AGeoAreaEditorPawn::SetUpPicture()
{
	const FGeoGlobeCameraTuning& Tuning = UGeoAreaEditorSettings::Get().Camera;
	Camera->PostProcessSettings.AutoExposureBias = FGeoCommandLine::Get(GeoAreaEditorOptions::Exposure, Tuning.ExposureBias);
	const float Haze = FGeoCommandLine::Get(GeoAreaEditorOptions::Haze, Tuning.HazeScale);
	if (Haze == EngineDefaultHaze)
	{
		return;
	}
	for (TObjectIterator<USkyAtmosphereComponent> It; It; ++It)
	{
		if (It->GetWorld() == GetWorld())
		{
			It->SetAerialPespectiveViewDistanceScale(Haze);
		}
	}
}

void AGeoAreaEditorPawn::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	SyncViewport();
	Rig.Tick(DeltaSeconds);
	ApplyView();
}

void AGeoAreaEditorPawn::SyncViewport()
{
	Rig.SetViewport(GetViewportSizePx(), Camera->FieldOfView);
}

void AGeoAreaEditorPawn::ApplyView()
{
	if (!Georeference)
	{
		return;
	}
	const FGeoGlobeCameraRig::FView V = Rig.ComputeView();
	const FVector Eye = Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(V.Eye);
	const FVector Forward = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(V.Forward).GetSafeNormal();
	const FVector Up = Georeference->TransformEarthCenteredEarthFixedDirectionToUnreal(V.Up).GetSafeNormal();
	SetActorLocationAndRotation(Eye, FRotationMatrix::MakeFromXZ(Forward, Up).Rotator());
	if (Sun)
	{
		// Light from over the viewer's shoulder, leaning towards the top of the screen.
		Sun->SetActorRotation((Forward - Up * UGeoAreaEditorSettings::Get().Camera.SunLeanTowardsTop).GetSafeNormal().Rotation());
	}
}

// ---------------------------------------------------------------- IGeoGlobeCamera

void AGeoAreaEditorPawn::BeginGrab(const FVector2D& Px)
{
	SyncViewport();
	Rig.BeginGrab(Px, FPlatformTime::Seconds());
}

void AGeoAreaEditorPawn::DragGrab(const FVector2D& Px)
{
	Rig.DragGrab(Px, FPlatformTime::Seconds());
}

void AGeoAreaEditorPawn::EndGrab()
{
	Rig.EndGrab(FPlatformTime::Seconds());
}

void AGeoAreaEditorPawn::ZoomAt(const FVector2D& Px, float WheelSteps)
{
	SyncViewport();
	Rig.ZoomAt(Px, WheelSteps);
}

void AGeoAreaEditorPawn::TurnByPixels(const FVector2D& DeltaPx)
{
	Rig.TurnByPixels(DeltaPx);
}

void AGeoAreaEditorPawn::ResetNorth(bool bUntilt)
{
	Rig.ResetNorth(bUntilt);
}

void AGeoAreaEditorPawn::ShowWholeGlobe()
{
	Rig.ShowWholeGlobe();
}

void AGeoAreaEditorPawn::StopMotion()
{
	Rig.StopMotion();
}

void AGeoAreaEditorPawn::FlyTo(const FGeoLatLon& To, double AltitudeM, float Seconds)
{
	Rig.FlyTo(To, AltitudeM, Seconds);
}

// ---------------------------------------------------------------- IGeoGlobeProjector

FVector2D AGeoAreaEditorPawn::GetViewportSizePx() const
{
	int32 W = 0, H = 0;
	if (const APlayerController* PC = Cast<APlayerController>(GetController()))
	{
		PC->GetViewportSize(W, H);
	}
	return FVector2D(W, H);
}

bool AGeoAreaEditorPawn::PixelToGeo(const FVector2D& Px, FGeoLatLon& Out) const
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	FVector WorldOrigin, WorldDir, Hit;
	if (!PC || !Georeference || !PC->DeprojectScreenPositionToWorld(Px.X, Px.Y, WorldOrigin, WorldDir))
	{
		return false;
	}
	const FVector Origin = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(WorldOrigin);
	const FVector Direction = Georeference->TransformUnrealDirectionToEarthCenteredEarthFixed(WorldDir).GetSafeNormal();
	if (!GeoEllipsoid::RayHit(Origin, Direction, Hit))
	{
		return false;
	}
	const FVector Llh = Georeference->TransformUnrealPositionToLongitudeLatitudeHeight(Georeference->TransformEarthCenteredEarthFixedPositionToUnreal(Hit));
	Out = FGeoLatLon{Llh.Y, Llh.X};
	return true;
}

bool AGeoAreaEditorPawn::GeoToPixel(const FGeoLatLon& At, FVector2D& OutPx) const
{
	const APlayerController* PC = Cast<APlayerController>(GetController());
	if (!PC || !Georeference)
	{
		return false;
	}
	const FVector World = Georeference->TransformLongitudeLatitudeHeightPositionToUnreal(FVector(At.Lon, At.Lat, 0.0));
	const FVector Point = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(World);
	const FVector Eye = Georeference->TransformUnrealPositionToEarthCenteredEarthFixed(GetActorLocation());
	return GeoEllipsoid::Faces(Point, Eye) && PC->ProjectWorldLocationToScreen(World, OutPx, true);
}
