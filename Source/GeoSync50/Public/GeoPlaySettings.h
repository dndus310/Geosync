#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "Layout/Margin.h"
#include "GeoPlaySettings.generated.h"

/** Lobby rules that are not a deployment fact (those are in UGeoSyncSettings). */
USTRUCT()
struct FGeoLobbyTuning
{
	GENERATED_BODY()

	/** How often the server checks the automatic start rules (all ready, timeout). */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby", meta = (ClampMin = "0.1"))
	float StartCheckSeconds = 1.f;

	/** Session limit assumed when there is no GameSession to ask (its MaxPlayers is the real limit). */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby", meta = (ClampMin = "1"))
	int32 FallbackMaxPlayers = 50;
};

/** Where players appear on the world map: a grid centred on the PlayerStart, dropped onto the ground. */
USTRUCT()
struct FGeoSpawnTuning
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "Spawn", meta = (ClampMin = "1"))
	int32 Columns = 8;

	UPROPERTY(Config, EditAnywhere, Category = "Spawn", meta = (ClampMin = "1"))
	int32 Rows = 8;

	/** Distance between neighbours (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Spawn")
	double SpacingCm = 300.0;

	/** The ground is looked for this far above and below the spot (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Spawn")
	double GroundTraceCm = 50000.0;

	/** Gap between the capsule's bottom and the ground at spawn (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Spawn")
	double ClearanceCm = 5.0;
};

/** GeoGo: finding the ground under an MGRS reference. */
USTRUCT()
struct FGeoGroundTuning
{
	GENERATED_BODY()

	/** The ground is looked for this far above and below the origin height (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Ground")
	double MgrsTraceCm = 1000000.0;

	/** Gap between the capsule's bottom and the ground after GeoGo (cm). */
	UPROPERTY(Config, EditAnywhere, Category = "Ground")
	double TeleportClearanceCm = 2.0;
};

USTRUCT()
struct FGeoCharacterTuning
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "Character")
	float CapsuleRadiusCm = 34.f;

	UPROPERTY(Config, EditAnywhere, Category = "Character")
	float CapsuleHalfHeightCm = 88.f;

	UPROPERTY(Config, EditAnywhere, Category = "Character")
	float MaxWalkSpeed = 600.f;

	/** Placeholder body so players can see each other; stretched to fill the capsule. */
	UPROPERTY(Config, EditAnywhere, Category = "Character", meta = (AllowedClasses = "/Script/Engine.StaticMesh"))
	FSoftObjectPath BodyMesh = FSoftObjectPath(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));

	/** Width and height of BodyMesh at scale 1 (cm): the engine's basic cylinder is 100 x 100, centred. */
	UPROPERTY(Config, EditAnywhere, Category = "Character", meta = (ClampMin = "1"))
	float BodyMeshSizeCm = 100.f;
};

USTRUCT()
struct FGeoReplicationTuning
{
	GENERATED_BODY()

	/** AGeoPlayerState updates per second: MGRS changes at most a few times per second per player. */
	UPROPERTY(Config, EditAnywhere, Category = "Replication", meta = (ClampMin = "0.1"))
	float PlayerStateUpdateHz = 5.f;
};

/** Timings of the test bot (-geobot and its options, GeoPlayOptions). */
USTRUCT()
struct FGeoBotTuning
{
	GENERATED_BODY()

	/** -geogo: GeoGo this long after the bot has a character. */
	UPROPERTY(Config, EditAnywhere, Category = "Bot")
	float GoDelaySeconds = 3.f;

	/** -geoshot: how many views, how far apart in time and in yaw, and how far below the horizon. */
	UPROPERTY(Config, EditAnywhere, Category = "Bot")
	int32 ShotCount = 4;

	UPROPERTY(Config, EditAnywhere, Category = "Bot")
	float ShotIntervalSeconds = 2.f;

	UPROPERTY(Config, EditAnywhere, Category = "Bot")
	double ShotPitchDeg = -4.0;

	UPROPERTY(Config, EditAnywhere, Category = "Bot")
	double ShotFirstYawDeg = -90.0;

	UPROPERTY(Config, EditAnywhere, Category = "Bot")
	double ShotYawStepDeg = 90.0;

	/** HighResShot size, "WIDTHxHEIGHT". */
	UPROPERTY(Config, EditAnywhere, Category = "Bot")
	FString ShotResolution = TEXT("1600x900");

	/** Wandering: a new random direction after a random time in this range. */
	UPROPERTY(Config, EditAnywhere, Category = "Bot")
	float WanderTurnMinSeconds = 2.f;

	UPROPERTY(Config, EditAnywhere, Category = "Bot")
	float WanderTurnMaxSeconds = 5.f;

	/** -geohoststart: the host presses Start this long after enough players are listed. */
	UPROPERTY(Config, EditAnywhere, Category = "Bot")
	float HostStartWaitSeconds = 5.f;

	/** -geohostleave: the host quits this long after enough players are listed. */
	UPROPERTY(Config, EditAnywhere, Category = "Bot")
	float HostLeaveWaitSeconds = 3.f;

	/** Lobby screenshots wait this long for the screen to show the new state. */
	UPROPERTY(Config, EditAnywhere, Category = "Bot")
	float ShotSettleSeconds = 1.f;

	/** -geoopenareaeditor without a value: press the button this long after the lobby screen is up. */
	UPROPERTY(Config, EditAnywhere, Category = "Bot")
	float AreaEditorOpenDelaySeconds = 2.f;
};

/** Look of the lobby screen (Slate, built in code). */
USTRUCT()
struct FGeoLobbyScreenStyle
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	FLinearColor PanelColor = FLinearColor(0.015f, 0.02f, 0.03f, 0.9f);

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	FLinearColor RowColor = FLinearColor(1.f, 1.f, 1.f, 0.04f);

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	FLinearColor MuteColor = FLinearColor(0.6f, 0.64f, 0.7f);

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	FLinearColor ReadyColor = FLinearColor(0.35f, 0.85f, 0.45f);

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	FLinearColor HostColor = FLinearColor(1.f, 0.78f, 0.3f);

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	float PanelWidth = 560.f;

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	float ListMaxHeight = 440.f;

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	FMargin PanelPadding = FMargin(24.f, 20.f);

	/** Around the header line and around the hint line (left, top, right, bottom). */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	FMargin HeaderPadding = FMargin(0.f, 4.f, 0.f, 12.f);

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	FMargin HintPadding = FMargin(0.f, 14.f, 0.f, 10.f);

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	FMargin RowPadding = FMargin(10.f, 6.f);

	/** Space under each row. */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	float RowGap = 2.f;

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	FMargin ButtonPadding = FMargin(18.f, 8.f);

	/** The host's Start button is a little wider. */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	FMargin StartButtonPadding = FMargin(22.f, 8.f);

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	float ButtonGap = 8.f;

	/** Width of the row number and of the ready mark. */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	float OrderColumnWidth = 36.f;

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	float StateColumnWidth = 48.f;

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	int32 TitleFontSize = 24;

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	int32 TextFontSize = 13;

	/** Player names and button labels. */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	int32 NameFontSize = 14;

	/** How often the screen reads the replicated lobby state. */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen", meta = (ClampMin = "0.05"))
	float RefreshSeconds = 0.25f;

	/** Viewport layer of the screen. */
	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	int32 ZOrder = 10;
};

/**
 * Tuning of the session code: lobby, spawn, character, replication, test bot, lobby screen
 * (Config/DefaultGame.ini, section /Script/GeoSync50.GeoPlaySettings). The defaults here are the shipped values;
 * deployment facts (origin, addresses, maps, player counts) stay in UGeoSyncSettings.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "GeoSync50 - Play"))
class GEOSYNC50_API UGeoPlaySettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(Config, EditAnywhere, Category = "Lobby")
	FGeoLobbyTuning Lobby;

	UPROPERTY(Config, EditAnywhere, Category = "Spawn")
	FGeoSpawnTuning Spawn;

	UPROPERTY(Config, EditAnywhere, Category = "Ground")
	FGeoGroundTuning Ground;

	UPROPERTY(Config, EditAnywhere, Category = "Character")
	FGeoCharacterTuning Character;

	UPROPERTY(Config, EditAnywhere, Category = "Replication")
	FGeoReplicationTuning Replication;

	UPROPERTY(Config, EditAnywhere, Category = "Bot")
	FGeoBotTuning Bot;

	UPROPERTY(Config, EditAnywhere, Category = "Lobby Screen")
	FGeoLobbyScreenStyle LobbyScreen;

	static const UGeoPlaySettings& Get() { return *GetDefault<UGeoPlaySettings>(); }
};
