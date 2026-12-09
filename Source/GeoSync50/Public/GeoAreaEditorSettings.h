#pragma once

#include "CoreMinimal.h"
#include "Engine/DeveloperSettings.h"
#include "InputCoreTypes.h"
#include "GeoAreaEditorSettings.generated.h"

/** Command line options of the area editor (read through FGeoCommandLine). The scripted test options are in GeoAreaEditorScript.h. */
namespace GeoAreaEditorOptions
{
	/** -AreaServerUrl=http://host:port */
	inline const TCHAR* const ServerUrl = TEXT("AreaServerUrl");
	/** -geouser=<name>: the author written into new areas (default: the Windows user). */
	inline const TCHAR* const User = TEXT("geouser");
	/** -geoareahaze=<0..1>, -geoareaev=<value>: atmosphere haze and exposure, for tuning. */
	inline const TCHAR* const Haze = TEXT("geoareahaze");
	inline const TCHAR* const Exposure = TEXT("geoareaev");
}

/** How the globe camera moves. Distances in metres, angles in degrees, times in seconds. */
USTRUCT()
struct FGeoGlobeCameraTuning
{
	GENERATED_BODY()

	/** Where the camera starts: over the Korean peninsula, far enough to see the whole globe. */
	UPROPERTY(Config, EditAnywhere, Category = "Start") double StartLatitude = 36.5;
	UPROPERTY(Config, EditAnywhere, Category = "Start") double StartLongitude = 127.8;

	UPROPERTY(Config, EditAnywhere, Category = "Range") double MinRangeM = 300.0;
	UPROPERTY(Config, EditAnywhere, Category = "Range") double MaxRangeM = 40000000.0;
	/** Far enough to see the whole globe in a 16:9 window. */
	UPROPERTY(Config, EditAnywhere, Category = "Range") double GlobeRangeM = 20000000.0;
	UPROPERTY(Config, EditAnywhere, Category = "Range") double MaxLatitude = 89.5;

	UPROPERTY(Config, EditAnywhere, Category = "Picture") float FieldOfViewDeg = 60.f;
	/** Fixed exposure (manual, EV offset): auto exposure washed out the sunlit globe against black space. */
	UPROPERTY(Config, EditAnywhere, Category = "Picture") float ExposureBias = 1.f;
	/** Aerial perspective scale of the sky atmosphere; 1 = the engine default, lower keeps the ground's colours from space. */
	UPROPERTY(Config, EditAnywhere, Category = "Picture") float HazeScale = 0.15f;
	/** How far the light leans towards the top of the screen (0 = straight from the viewer). */
	UPROPERTY(Config, EditAnywhere, Category = "Picture") double SunLeanTowardsTop = 0.47;

	/** Range multiplier for one wheel step in. */
	UPROPERTY(Config, EditAnywhere, Category = "Zoom") double ZoomPerStep = 0.75;
	/** 1/s: the range reaches the wheel's goal in about 0.3 s. */
	UPROPERTY(Config, EditAnywhere, Category = "Zoom") double ZoomEase = 9.0;
	UPROPERTY(Config, EditAnywhere, Category = "Zoom") float DoubleClickSteps = 4.f;
	UPROPERTY(Config, EditAnywhere, Category = "Zoom") float KeyZoomSteps = 2.f;

	/** 1/s: a flick slows down over about a second. */
	UPROPERTY(Config, EditAnywhere, Category = "Grab") double SpinDamping = 2.5;
	/** rad/s */
	UPROPERTY(Config, EditAnywhere, Category = "Grab") double MaxSpin = 2.0;
	UPROPERTY(Config, EditAnywhere, Category = "Grab") double SpinStopsBelow = 0.0002;
	/** The mouse stopped this long before the button came up: no flick. */
	UPROPERTY(Config, EditAnywhere, Category = "Grab") double FlickTimeout = 0.08;
	/** Dragging off the globe turns by pixels, at most this many radians per pixel. */
	UPROPERTY(Config, EditAnywhere, Category = "Grab") double SkyDragMaxRadPerPx = 0.01;

	UPROPERTY(Config, EditAnywhere, Category = "Turn") double TurnDegPerPx = 0.3;
	UPROPERTY(Config, EditAnywhere, Category = "Turn") double TiltDegPerPx = 0.25;
	/** Like Google Earth: up to MaxTilt close to the ground, none with the whole globe in view. */
	UPROPERTY(Config, EditAnywhere, Category = "Turn") double MaxTilt = 70.0;
	UPROPERTY(Config, EditAnywhere, Category = "Turn") double FullTiltBelowM = 50000.0;
	UPROPERTY(Config, EditAnywhere, Category = "Turn") double NoTiltAboveM = 3000000.0;
	/** 1/s: back to north and straight down. */
	UPROPERTY(Config, EditAnywhere, Category = "Turn") double OrientationEase = 8.0;
	UPROPERTY(Config, EditAnywhere, Category = "Turn") double OrientationSnapDeg = 0.05;

	/** Long flights rise to (angle x earth radius x this), never above GlobeRangeM. */
	UPROPERTY(Config, EditAnywhere, Category = "Flight") double FlyPeakFactor = 1.2;
	UPROPERTY(Config, EditAnywhere, Category = "Flight") double FlyMinSeconds = 1.0;
	UPROPERTY(Config, EditAnywhere, Category = "Flight") double FlyMaxSeconds = 3.0;
	UPROPERTY(Config, EditAnywhere, Category = "Flight") double FlySecondsPerRadian = 0.8;
	UPROPERTY(Config, EditAnywhere, Category = "Flight") double FlySecondsPerLogRange = 0.08;
	UPROPERTY(Config, EditAnywhere, Category = "Flight") float WholeGlobeSeconds = 1.2f;

	/** Frames longer than this move the camera as if they took this long. */
	UPROPERTY(Config, EditAnywhere, Category = "Frame") double MaxFrameSeconds = 0.1;
};

/** What a training area's rectangle must be, and how it is drawn. */
USTRUCT()
struct FGeoAreaRectRules
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "Size") double MinSideM = 500.0;
	UPROPERTY(Config, EditAnywhere, Category = "Size") double MaxSideM = 20000.0;
	/** Less than this in either direction is a click, not a drag. */
	UPROPERTY(Config, EditAnywhere, Category = "Size") float MinDragPx = 8.f;

	/** MGRS (UTM) covers 80 S to 84 N. */
	UPROPERTY(Config, EditAnywhere, Category = "Place") double MinLatitude = -80.0;
	UPROPERTY(Config, EditAnywhere, Category = "Place") double MaxLatitude = 84.0;
	UPROPERTY(Config, EditAnywhere, Category = "Place") double MaxLongitudeSpan = 180.0;
	/** Digits of the MGRS reference the centre snaps to (10 = 1 m). */
	UPROPERTY(Config, EditAnywhere, Category = "Place") int32 MgrsDigits = 10;

	/** Turning the drag on from outside this height range flies to DrawAltitudeM, where the allowed sizes fit the screen. */
	UPROPERTY(Config, EditAnywhere, Category = "Draw") double DrawAltitudeMinM = 3000.0;
	UPROPERTY(Config, EditAnywhere, Category = "Draw") double DrawAltitudeMaxM = 200000.0;
	UPROPERTY(Config, EditAnywhere, Category = "Draw") double DrawAltitudeM = 35000.0;
};

/** Names of training areas. MaxChars must equal the area server's limit (Tools/AreaServer). */
USTRUCT()
struct FGeoAreaNaming
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "Name") int32 MaxChars = 40;
	/** Longer names are cut on the marker (the tooltip has the whole name). */
	UPROPERTY(Config, EditAnywhere, Category = "Name") int32 MarkerMaxChars = 16;
};

/** Waits of the area editor, seconds. */
USTRUCT()
struct FGeoAreaEditorTiming
{
	GENERATED_BODY()

	/** How often the list is asked for again; before the first answer this is the automatic retry. */
	UPROPERTY(Config, EditAnywhere, Category = "Server") float PollSeconds = 5.f;
	UPROPERTY(Config, EditAnywhere, Category = "Server") float RequestTimeoutSeconds = 10.f;
	UPROPERTY(Config, EditAnywhere, Category = "Screen") float SlideSeconds = 0.25f;
	UPROPERTY(Config, EditAnywhere, Category = "Screen") float ToastSeconds = 3.f;
	/** Longer toasts: the drag hint and the size refusals. */
	UPROPERTY(Config, EditAnywhere, Category = "Screen") float LongToastSeconds = 5.f;
	UPROPERTY(Config, EditAnywhere, Category = "Screen") float PickFlySeconds = 1.f;
};

/** Picking an area flies to a height that shows it: its longer side x ExtentFactor, within the limits. */
USTRUCT()
struct FGeoAreaFocus
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "Focus") double ExtentFactor = 2.0;
	UPROPERTY(Config, EditAnywhere, Category = "Focus") double MinAltitudeM = 5000.0;
	UPROPERTY(Config, EditAnywhere, Category = "Focus") double MaxAltitudeM = 2000000.0;
};

/** The latitude/longitude grid drawn over the globe. */
USTRUCT()
struct FGeoGlobeGridStyle
{
	GENERATED_BODY()

	UPROPERTY(Config, EditAnywhere, Category = "Grid") double CoarseStepDeg = 10.0;
	UPROPERTY(Config, EditAnywhere, Category = "Grid") double FineStepDeg = 1.0;
	/** The fine grid replaces the coarse one below this height. */
	UPROPERTY(Config, EditAnywhere, Category = "Grid") double FineBelowM = 600000.0;
	/** The fine grid is drawn this many degrees around the camera. */
	UPROPERTY(Config, EditAnywhere, Category = "Grid") double FineSpanDeg = 12.0;
	UPROPERTY(Config, EditAnywhere, Category = "Grid") double LatitudeLimitDeg = 80.0;
	UPROPERTY(Config, EditAnywhere, Category = "Grid") int32 SamplesPerLine = 60;
	UPROPERTY(Config, EditAnywhere, Category = "Grid") FLinearColor Color = FLinearColor(1.f, 1.f, 1.f, 0.18f);
	UPROPERTY(Config, EditAnywhere, Category = "Grid") float Thickness = 1.f;
	/** Projected points farther than this from the view (near the horizon, behind a tilted camera) are not drawn. */
	UPROPERTY(Config, EditAnywhere, Category = "Grid") double MaxPixelCoordinate = 100000.0;
};

/** Colours and sizes the code sets (the layout itself comes from Design/AreaEditor.dwocanvas.json). */
USTRUCT()
struct FGeoAreaEditorStyle
{
	GENERATED_BODY()

	// Same values as the design file, which are sRGB (as in Figma).
	UPROPERTY(Config, EditAnywhere, Category = "List") FColor RowNormal = FColor(26, 31, 41);
	UPROPERTY(Config, EditAnywhere, Category = "List") FColor RowSelected = FColor(41, 92, 168);
	UPROPERTY(Config, EditAnywhere, Category = "Buttons") FColor ToggleOff = FColor(36, 107, 56);
	UPROPERTY(Config, EditAnywhere, Category = "Buttons") FColor ToggleOn = FColor(46, 170, 80);
	/** A recoloured button brightens by this when hovered and darkens by PressedScale when pressed. */
	UPROPERTY(Config, EditAnywhere, Category = "Buttons") float HoveredScale = 1.25f;
	UPROPERTY(Config, EditAnywhere, Category = "Buttons") float PressedScale = 0.8f;

	UPROPERTY(Config, EditAnywhere, Category = "Marker") FLinearColor MarkerActive = FLinearColor(0.18f, 0.55f, 0.95f, 1.f);
	UPROPERTY(Config, EditAnywhere, Category = "Marker") FLinearColor MarkerSelected = FLinearColor(1.0f, 0.75f, 0.15f, 1.f);
	UPROPERTY(Config, EditAnywhere, Category = "Marker") FLinearColor MarkerDraft = FLinearColor(0.5f, 0.5f, 0.5f, 1.f);
	UPROPERTY(Config, EditAnywhere, Category = "Marker") FLinearColor MarkerDraftText = FLinearColor(0.7f, 0.7f, 0.7f, 1.f);
	/** A draft's marker is dimmed to this opacity. */
	UPROPERTY(Config, EditAnywhere, Category = "Marker") float MarkerDraftOpacity = 0.4f;

	/** The selected area's bounds on the ground, and a rectangle of an allowed size. */
	UPROPERTY(Config, EditAnywhere, Category = "Rectangle") FLinearColor BoundsColor = FLinearColor(0.2f, 0.9f, 0.35f, 1.f);
	/** A rectangle that is too small, too big or off the globe. */
	UPROPERTY(Config, EditAnywhere, Category = "Rectangle") FLinearColor RefusedColor = FLinearColor(1.f, 0.3f, 0.25f, 1.f);
	UPROPERTY(Config, EditAnywhere, Category = "Rectangle") float BoundsThickness = 2.f;
	UPROPERTY(Config, EditAnywhere, Category = "Rectangle") int32 BoundsStepsPerSide = 4;
	UPROPERTY(Config, EditAnywhere, Category = "Rectangle") int32 SizeLabelFontSize = 14;
	UPROPERTY(Config, EditAnywhere, Category = "Rectangle") FLinearColor SizeLabelBackground = FLinearColor(0.f, 0.f, 0.f, 0.7f);
	/** The size label sits this far right of and below the rectangle's corner, with this padding inside its box. */
	UPROPERTY(Config, EditAnywhere, Category = "Rectangle") FVector2D SizeLabelOffset = FVector2D(10.0, 6.0);
	UPROPERTY(Config, EditAnywhere, Category = "Rectangle") FVector2D SizeLabelPadding = FVector2D(8.0, 4.0);
	UPROPERTY(Config, EditAnywhere, Category = "Rectangle") FVector2D SizeLabelScreenMargin = FVector2D(16.0, 12.0);

	/** Gap kept beside the detail panel when it slides out, and the distance used before its width is known. */
	UPROPERTY(Config, EditAnywhere, Category = "Panel") float SlideGap = 24.f;
	UPROPERTY(Config, EditAnywhere, Category = "Panel") float SlideFallbackWidth = 440.f;

	/** Draw order inside the marker layer. */
	UPROPERTY(Config, EditAnywhere, Category = "Order") int32 DraftMarkerZ = 1;
	UPROPERTY(Config, EditAnywhere, Category = "Order") int32 SavedMarkerZ = 2;
	UPROPERTY(Config, EditAnywhere, Category = "Order") int32 SelectedMarkerZ = 3;
	UPROPERTY(Config, EditAnywhere, Category = "Order") int32 DragRectZ = 10;
};

/** What a key does to the globe camera. */
UENUM()
enum class EGeoGlobeCommand : uint8
{
	NorthUp,        // heading back to north
	NorthUpAndDown, // north up and looking straight down
	WholeGlobe,
	ZoomIn,
	ZoomOut
};

/**
 * One picture layer on the area editor's globe: a folder made by Tools/make_earth_imagery.py or
 * make_detail_imagery.py (imagery.json and {z}/{x}/{y} tiles, read from disk, no network).
 */
USTRUCT()
struct FGeoImageryLayer
{
	GENERATED_BODY()

	/** For logs. */
	UPROPERTY(Config, EditAnywhere, Category = "Layer") FString Name;
	/** Relative to the project's Content folder, or absolute. Missing or without imagery.json: the layer is skipped. */
	UPROPERTY(Config, EditAnywhere, Category = "Layer") FString Folder;
	/** Cesium material layer: Overlay0 is drawn first, Overlay1 over it, ... */
	UPROPERTY(Config, EditAnywhere, Category = "Layer") FString MaterialLayerKey;
	/** Command line option (-<option>=<folder>) that replaces Folder; empty: none. */
	UPROPERTY(Config, EditAnywhere, Category = "Layer") FString FolderOption;
	/**
	 * A layer that covers only part of the earth is shown while the camera is closer than its longer side times
	 * ShowWithinSizes and hidden again beyond HideBeyondSizes (from far away its whole picture is a few pixels,
	 * and its average colour gets stretched over a globe tile). 0 = always shown.
	 */
	UPROPERTY(Config, EditAnywhere, Category = "Layer") double ShowWithinSizes = 0.0;
	UPROPERTY(Config, EditAnywhere, Category = "Layer") double HideBeyondSizes = 0.0;
};

/**
 * Everything tunable about the area editor (Config/DefaultGame.ini, section /Script/GeoSync50.GeoAreaEditorSettings).
 * Addresses, maps and widget classes stay in UGeoSyncSettings.
 */
UCLASS(Config = Game, DefaultConfig, meta = (DisplayName = "GeoSync50 - Area Editor"))
class GEOSYNC50_API UGeoAreaEditorSettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UGeoAreaEditorSettings();

	UPROPERTY(Config, EditAnywhere, Category = "Camera") FGeoGlobeCameraTuning Camera;
	UPROPERTY(Config, EditAnywhere, Category = "Camera") TMap<FKey, EGeoGlobeCommand> CameraKeys;
	UPROPERTY(Config, EditAnywhere, Category = "Areas") FGeoAreaRectRules Rectangle;
	UPROPERTY(Config, EditAnywhere, Category = "Areas") FGeoAreaNaming Naming;
	UPROPERTY(Config, EditAnywhere, Category = "Areas") FGeoAreaFocus Focus;
	UPROPERTY(Config, EditAnywhere, Category = "Screen") FGeoAreaEditorTiming Timing;
	UPROPERTY(Config, EditAnywhere, Category = "Screen") FGeoAreaEditorStyle Style;
	UPROPERTY(Config, EditAnywhere, Category = "Screen") FGeoGlobeGridStyle Grid;
	/** Drawn in this order. Default: the whole Earth (Imagery/Earth), then the sharper part of Korea (Imagery/Korea) when close. */
	UPROPERTY(Config, EditAnywhere, Category = "Globe") TArray<FGeoImageryLayer> ImageryLayers;

	static const UGeoAreaEditorSettings& Get() { return *GetDefault<UGeoAreaEditorSettings>(); }
};
