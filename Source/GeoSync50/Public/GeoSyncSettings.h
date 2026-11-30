#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "GeoMgrs.h"
#include "GeoSyncSettings.generated.h"

/**
 * Project settings for GeoSync50 (Config/DefaultGame.ini, section /Script/GeoSync50.GeoSyncSettings).
 * Server and clients must use the same origin: it defines the shared Unreal frame.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "GeoSync50"))
class GEOSYNC50_API UGeoSyncSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	/** Georeference origin latitude (deg). Must match the CesiumGeoreference in the world map. */
	UPROPERTY(Config, EditAnywhere, Category = "Region")
	double OriginLatitude = 37.5665;

	/** Georeference origin longitude (deg). */
	UPROPERTY(Config, EditAnywhere, Category = "Region")
	double OriginLongitude = 126.9780;

	/** WGS84 ellipsoidal height (m) of Unreal Z = 0. */
	UPROPERTY(Config, EditAnywhere, Category = "Region")
	double OriginHeight = 0.0;

	/** Half the side of the square play region (m). MGRS input outside it is refused. */
	UPROPERTY(Config, EditAnywhere, Category = "Region")
	double RegionHalfSizeM = 5000.0;

	/**
	 * Geoid undulation N (m) used for elevation (H = h - N), the region mean written by
	 * Tools/terrain/bake_terrain.py --set-origin-height. 0 means elevations are ellipsoidal heights.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Region")
	double GeoidUndulationM = 0.0;

	/**
	 * 3D Tiles terrain clients load (Tools/terrain/serve_tiles.py). Command line override: -geotiles=<url>.
	 * The dedicated server and clients without rendering never load tiles; they collide with the Landscape.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Region")
	FString TerrainTilesetUrl = TEXT("http://127.0.0.1:8080/tileset.json");

	/** Players needed (all ready) before the lobby travels to the world map. URL option: ?StartPlayers= */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby")
	int32 PlayersToStart = 50;

	/** Seconds after the first login before the lobby starts anyway; 0 = wait. URL option: ?LobbyTimeout= */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby")
	float LobbyTimeoutSeconds = 0.f;

	/** Map the lobby travels to. */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby")
	FString WorldMap = TEXT("/Game/Maps/L_World");

	/** How often the server recomputes every player's MGRS fix. */
	UPROPERTY(Config, EditAnywhere, Category = "MGRS")
	float MgrsUpdateHz = 5.f;

	/** How often the server appends every player's fix to Saved/Logs/mgrs-server-*.jsonl; 0 = off. */
	UPROPERTY(Config, EditAnywhere, Category = "MGRS")
	float MgrsLogIntervalSeconds = 1.f;

	FGeoOrigin GetOrigin() const { return FGeoOrigin{OriginLatitude, OriginLongitude, OriginHeight}; }

	static const UGeoSyncSettings& Get() { return *GetDefault<UGeoSyncSettings>(); }
};
