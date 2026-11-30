#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "GeoMgrsFix.h"
#include "GeoMgrsLibrary.generated.h"

/** Blueprint / Python access to the MGRS conversions (also used by the editor verification scripts). */
UCLASS()
class GEOMGRS_API UGeoMgrsLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Unreal position (cm) -> (longitude, latitude, ellipsoidal height) for the given origin. */
	UFUNCTION(BlueprintPure, Category = "GeoSync50|MGRS")
	static FVector UnrealToLonLatHeight(FVector UnrealCm, double OriginLatitude, double OriginLongitude, double OriginHeight);

	/** (longitude, latitude, ellipsoidal height) -> Unreal position (cm) for the given origin. */
	UFUNCTION(BlueprintPure, Category = "GeoSync50|MGRS")
	static FVector LonLatHeightToUnreal(FVector LonLatHeight, double OriginLatitude, double OriginLongitude, double OriginHeight);

	/** Longitude/latitude -> MGRS text (Digits = 10 for 1 m). Empty on failure. */
	UFUNCTION(BlueprintPure, Category = "GeoSync50|MGRS")
	static FString LonLatToMgrs(double Longitude, double Latitude, int32 Digits = 10);

	/** Longitude/latitude -> UTM zone, easting, northing (m) and grid convergence (deg). */
	UFUNCTION(BlueprintPure, Category = "GeoSync50|MGRS")
	static bool LonLatToUtm(double Longitude, double Latitude, int32& Zone, double& Easting, double& Northing, double& ConvergenceDeg);

	/** MGRS text -> longitude/latitude of the centre of the square. */
	UFUNCTION(BlueprintPure, Category = "GeoSync50|MGRS")
	static bool MgrsToLonLat(const FString& Mgrs, double& Longitude, double& Latitude);

	UFUNCTION(BlueprintPure, Category = "GeoSync50|MGRS")
	static FString FixToMgrs(const FGeoMgrsFix& Fix, int32 Digits = 10) { return Fix.ToDisplayString(Digits); }
};
