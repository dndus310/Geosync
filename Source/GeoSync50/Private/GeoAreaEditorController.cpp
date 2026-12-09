#include "GeoAreaEditorController.h"

#include "Cesium3DTileset.h"
#include "CesiumGeoreference.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "EngineUtils.h"
#include "GeoAreaEditorPawn.h"
#include "GeoAreaEditorWidgets.h"
#include "GeoAreaServerSubsystem.h"
#include "GeoSyncLog.h"
#include "GeoSyncSettings.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "UnrealClient.h"

// ---------------------------------------------------------------- game mode

AGeoAreaEditorGameMode::AGeoAreaEditorGameMode()
{
	DefaultPawnClass = AGeoAreaEditorPawn::StaticClass();
	PlayerControllerClass = AGeoAreaEditorController::StaticClass();
}

void AGeoAreaEditorGameMode::StartPlay()
{
	ACesiumGeoreference* Georeference = nullptr;
	for (TActorIterator<ACesiumGeoreference> It(GetWorld()); It; ++It)
	{
		Georeference = *It;
		break;
	}
	if (!Georeference)
	{
		// The map normally holds one with the origin at the earth's centre; make one if it does not.
		Georeference = GetWorld()->SpawnActor<ACesiumGeoreference>();
		Georeference->SetOriginPlacement(EOriginPlacement::TrueOrigin);
		UE_LOG(LogGeoSync, Warning, TEXT("AreaEditor: no CesiumGeoreference in the map, spawned one (true origin)"));
	}
	if (FApp::CanEverRender())
	{
		// The whole globe as the WGS84 ellipsoid: no imagery, no network, nothing leaves the PC.
		FActorSpawnParameters Params;
		Params.Name = TEXT("Globe_Ellipsoid");
		Params.ObjectFlags |= RF_Transient;
		ACesium3DTileset* Globe = GetWorld()->SpawnActor<ACesium3DTileset>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
		Globe->SetGeoreference(Georeference);
		Globe->SetCreatePhysicsMeshes(false);
		Globe->SetTilesetSource(ETilesetSource::FromEllipsoid);
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: globe = WGS84 ellipsoid tileset"));
	}
	Super::StartPlay();
}

// ---------------------------------------------------------------- controller

AGeoAreaEditorController::AGeoAreaEditorController()
{
	bShowMouseCursor = true;
	bEnableClickEvents = false;
}

void AGeoAreaEditorController::BuildScreen()
{
	const UGeoSyncSettings& Settings = UGeoSyncSettings::Get();
	UClass* ScreenClass = Settings.AreaEditorWidget.TryLoadClass<UGeoAreaEditorWidget>();
	UClass* ItemClass = Settings.AreaListItemWidget.TryLoadClass<UGeoAreaListItemWidget>();
	UClass* MarkerClass = Settings.AreaMarkerWidget.TryLoadClass<UGeoAreaMarkerWidget>();
	if (!ScreenClass || !ItemClass || !MarkerClass)
	{
		UE_LOG(LogGeoSync, Error, TEXT("AreaEditor: widget classes missing (%s, %s, %s). Import Design/AreaEditor.dwocanvas.json with DwoCanvas."),
			*Settings.AreaEditorWidget.ToString(), *Settings.AreaListItemWidget.ToString(), *Settings.AreaMarkerWidget.ToString());
		return;
	}
	Screen = CreateWidget<UGeoAreaEditorWidget>(this, ScreenClass);
	Screen->AddToViewport();
	Screen->Init(Cast<AGeoAreaEditorPawn>(GetPawn()), ItemClass, MarkerClass);

	FInputModeGameAndUI Mode;
	Mode.SetWidgetToFocus(Screen->TakeWidget());
	Mode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	Mode.SetHideCursorDuringCapture(false);
	SetInputMode(Mode);
	BuildScript();
}

void AGeoAreaEditorController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (!Screen && IsLocalController() && GetPawn() && FApp::CanEverRender() && GEngine && GEngine->GameViewport)
	{
		BuildScreen();
	}
	TickScript(DeltaTime);
}

bool AGeoAreaEditorController::ReturnToLobby()
{
	UGeoAreaServerSubsystem* Server = GetGameInstance()->GetSubsystem<UGeoAreaServerSubsystem>();
	FString Address = Server ? Server->LobbyAddress : FString();
	FParse::Value(FCommandLine::Get(), TEXT("-geolobby="), Address);
	if (Address.IsEmpty())
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: no lobby to go back to"));
		return false;
	}
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: back to the lobby at %s"), *Address);
	ClientTravel(Address, TRAVEL_Absolute);
	return true;
}

bool AGeoAreaEditorController::OpenTerrainEditor(const FString& AreaId)
{
	const FString Map = UGeoSyncSettings::Get().TerrainEditorMap;
	if (Map.IsEmpty() || !FPackageName::DoesPackageExist(Map))
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: terrain editor level not there yet (TerrainEditorMap='%s'), area %s"), *Map, *AreaId);
		return false;
	}
	UGameplayStatics::OpenLevel(this, FName(*Map), true, FString::Printf(TEXT("areaid=%s"), *AreaId));
	return true;
}

// ---------------------------------------------------------------- test script

FString AGeoAreaEditorController::FindKeyByName(const FString& Name) const
{
	if (!Screen || !Screen->GetModel())
	{
		return FString();
	}
	const FString Wanted = FGeoTrainingArea::NameKey(Name);
	for (const FGeoTrainingArea& A : Screen->GetModel()->GetItems())
	{
		if (FGeoTrainingArea::NameKey(Screen->GetModel()->ShownName(A.Key())) == Wanted)
		{
			return A.Key();
		}
	}
	return FString();
}

void AGeoAreaEditorController::Shot(const FString& Label)
{
	if (!bShots)
	{
		return;
	}
	++ShotCount;
	FScreenshotRequest::RequestScreenshot(FString(), true, true);
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: screenshot %d (%s)"), ShotCount, *Label);
}

static FString DescribeMarkers(const UGeoAreaEditorWidget* Screen)
{
	TArray<FString> Parts;
	for (const auto& Pair : Screen->DescribeVisibleMarkers())
	{
		Parts.Add(FString::Printf(TEXT("%s=%s"), *Screen->GetModel()->ShownName(Pair.Key), Pair.Value ? TEXT("dimmed") : TEXT("active")));
	}
	Parts.Sort();
	return FString::Join(Parts, TEXT(", "));
}

void AGeoAreaEditorController::BuildScript()
{
	const TCHAR* Cmd = FCommandLine::Get();
	bShots = FParse::Param(Cmd, TEXT("geoareashot"));
	FParse::Value(Cmd, TEXT("-geoareaquit="), QuitAfter);
	UGeoAreaEditorWidget* S = Screen;
	AGeoAreaEditorPawn* P = Cast<AGeoAreaEditorPawn>(GetPawn());
	auto Loaded = [S]() { return S->IsListLoaded(); };
	auto Idle = [S]() { return !S->IsBusy() && !S->IsDetailSliding(); };

	FString Fly;
	if (FParse::Value(Cmd, TEXT("-geoareaflyto="), Fly, false))
	{
		TArray<FString> V;
		Fly.ParseIntoArray(V, TEXT(","));
		if (V.Num() == 3)
		{
			const double Lat = FCString::Atod(*V[0]), Lon = FCString::Atod(*V[1]), Km = FCString::Atod(*V[2]);
			Steps.Add({TEXT("flyto"), [] { return true; }, [P, Lat, Lon, Km] { P->FlyTo(Lat, Lon, Km * 1000.0, 0.5f); }});
			Steps.Add({TEXT("flown"), [P] { return !P->IsFlying(); }, [this, S, P]
			{
				UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: camera at lat=%.3f lon=%.3f alt=%.0f km, markers drawn: %s"),
					P->GetLatitude(), P->GetLongitude(), P->GetAltitudeM() / 1000.0, *DescribeMarkers(S));
				Shot(TEXT("flyto"));
			}, 2.f});
		}
		else
		{
			UE_LOG(LogGeoSync, Warning, TEXT("AreaEditor: -geoareaflyto='%s' ignored, expected lat,lon,km"), *Fly);
		}
	}

	FString Create;
	if (FParse::Value(Cmd, TEXT("-geoareacreate="), Create, false))
	{
		TArray<FString> V;
		Create.ParseIntoArray(V, TEXT(","));
		if (V.Num() == 3)
		{
			const FString Name = V[0];
			const double Lat = FCString::Atod(*V[1]), Lon = FCString::Atod(*V[2]);
			Steps.Add({TEXT("create"), Loaded, [S] { S->PressCreate(); }});
			Steps.Add({TEXT("fly"), Idle, [P, Lat, Lon] { P->FlyTo(Lat, Lon, 30000.0, 0.5f); }});
			Steps.Add({TEXT("drag on"), [P] { return !P->IsFlying(); }, [S] { S->PressDragToggle(); }, 1.5f});
			Steps.Add({TEXT("drag"), [] { return true; }, [this, S]
			{
				int32 W = 0, H = 0;
				GetViewportSize(W, H);
				const FVector2D C(W * 0.5, H * 0.5);
				S->DragRectangle(C - FVector2D(110, 80), C + FVector2D(110, 80));
			}});
			Steps.Add({TEXT("name"), [] { return true; }, [this, S, Name]
			{
				UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: markers after drag: %s"), *DescribeMarkers(S));
				S->TypeName(Name, false);
			}, 0.3f});
			Steps.Add({TEXT("named"), [] { return true; }, [this, S] { Shot(TEXT("draft")); }, 0.3f});
			float CreateDelay = 1.f;
			FParse::Value(Cmd, TEXT("-geoareacreatedelay="), CreateDelay);
			Steps.Add({TEXT("press create"), [] { return true; }, [S]
			{
				UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: press 생성하기"));
				S->PressPrimary();
			}, CreateDelay});
			Steps.Add({TEXT("created"), Idle, [this, S]
			{
				UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: after create: button '%s' (%s), toast '%s', markers: %s"),
					*S->GetPrimaryLabel(), S->IsPrimaryEnabled() ? TEXT("enabled") : TEXT("disabled"), *S->GetToast(), *DescribeMarkers(S));
				Shot(TEXT("created"));
			}, 0.5f});
		}
		else
		{
			UE_LOG(LogGeoSync, Warning, TEXT("AreaEditor: -geoareacreate='%s' ignored, expected name,lat,lon (quote the whole argument when the name has spaces)"), *Create);
		}
	}

	auto PickByName = [this, S](const FString& Name)
	{
		return FStep{TEXT("pick ") + Name, [this, Name] { return !FindKeyByName(Name).IsEmpty(); },
			[this, S, Name] { S->PickArea(FindKeyByName(Name)); }};
	};

	FString Pick;
	if (FParse::Value(Cmd, TEXT("-geoareapick="), Pick, false))
	{
		Steps.Add(PickByName(Pick));
		Steps.Add({TEXT("picked"), Idle, [this] { Shot(TEXT("picked")); }, 1.5f});
	}

	FString Type;
	if (FParse::Value(Cmd, TEXT("-geoareatype="), Type, false))
	{
		FString Old, Text;
		if (Type.Split(TEXT("|"), &Old, &Text))
		{
			Steps.Add(PickByName(Old));
			for (int32 I = 1; I <= Text.Len(); ++I)
			{
				const FString Prefix = Text.Left(I);
				Steps.Add({TEXT("type"), Idle, [S, Prefix] { S->TypeName(Prefix, false); }, 0.15f});
			}
			Steps.Add({TEXT("typed"), Idle, [this] { Shot(TEXT("typing")); }, 0.5f});
		}
	}

	FString Rename;
	if (FParse::Value(Cmd, TEXT("-geoarearename="), Rename, false))
	{
		FString Old, New;
		if (Rename.Split(TEXT("|"), &Old, &New))
		{
			Steps.Add(PickByName(Old));
			Steps.Add({TEXT("rename"), Idle, [S, New] { S->TypeName(New, true); }});
			Steps.Add({TEXT("renamed"), Idle, [this, S] { UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: after rename: toast '%s'"), *S->GetToast()); Shot(TEXT("renamed")); }, 1.f});
		}
	}

	FString Delete;
	if (FParse::Value(Cmd, TEXT("-geoareadelete="), Delete, false))
	{
		Steps.Add(PickByName(Delete));
		Steps.Add({TEXT("delete"), Idle, [S] { S->PressDelete(); }, 1.f});
		Steps.Add({TEXT("confirm"), [] { return true; }, [this, S] { Shot(TEXT("confirm")); S->PressConfirmYes(); }, 0.5f});
		Steps.Add({TEXT("deleted"), Idle, [this, S] { UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: after delete: markers: %s"), *DescribeMarkers(S)); Shot(TEXT("deleted")); }, 1.f});
	}

	float BackAfter = -1.f;
	if (FParse::Value(Cmd, TEXT("-geoareaback="), BackAfter))
	{
		Steps.Add({TEXT("back"), Idle, [S] { UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: press 로비로")); S->PressBack(); }, BackAfter});
	}

	if (Steps.Num() > 0)
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: test script with %d step(s)"), Steps.Num());
	}
}

void AGeoAreaEditorController::TickScript(float DeltaTime)
{
	if (!Screen)
	{
		return;
	}
	if (StepIndex < Steps.Num())
	{
		StepWait += DeltaTime;
		FStep& Step = Steps[StepIndex];
		if (StepWait >= Step.MinDelay && Step.Ready())
		{
			UE_LOG(LogGeoSync, Verbose, TEXT("AreaEditor: step %s"), *Step.Label);
			Step.Run();
			++StepIndex;
			StepWait = 0.f;
			if (StepIndex == Steps.Num())
			{
				UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: test script done"));
			}
		}
		return;
	}
	if (QuitAfter >= 0.f)
	{
		QuitTimer += DeltaTime;
		if (QuitTimer >= QuitAfter)
		{
			QuitAfter = -1.f;
			ConsoleCommand(TEXT("quit"));
		}
	}
}
