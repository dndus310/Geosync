#include "GeoAreaEditorController.h"

#include "Cesium3DTileset.h"
#include "CesiumUrlTemplateRasterOverlay.h"
#include "Dom/JsonObject.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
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

namespace
{
	/**
	 * Drapes a folder of local tiles (Tools/make_earth_imagery.py or make_detail_imagery.py: imagery.json and
	 * {z}/{x}/{y} pictures) over the globe as one Cesium overlay layer; false when the folder has none.
	 * A "rectangle" in imagery.json bounds the layer (the detail of part of Korea); without one it covers the earth.
	 */
	UCesiumUrlTemplateRasterOverlay* AddImagery(ACesium3DTileset* Globe, FString Dir, const TCHAR* LayerKey, const TCHAR* What)
	{
		if (Dir.IsEmpty())
		{
			return nullptr;
		}
		if (FPaths::IsRelative(Dir))
		{
			Dir = FPaths::Combine(FPaths::ProjectContentDir(), Dir);
		}
		Dir = FPaths::ConvertRelativePathToFull(Dir);
		FString Json;
		TSharedPtr<FJsonObject> Info;
		if (!FFileHelper::LoadFileToString(Json, *FPaths::Combine(Dir, TEXT("imagery.json")))
			|| !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Info) || !Info.IsValid())
		{
			UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: no %s imagery in %s"), What, *Dir);
			return nullptr;
		}
		UCesiumUrlTemplateRasterOverlay* Overlay = NewObject<UCesiumUrlTemplateRasterOverlay>(Globe, FName(FString(What) + TEXT("Imagery")));
		FString Ext = TEXT("jpg");
		Info->TryGetStringField(TEXT("format"), Ext);
		Dir.ReplaceInline(TEXT("\\"), TEXT("/"));
		// file:/// is read by Cesium's own asset accessor: nothing goes over the network.
		Overlay->TemplateUrl = FString::Printf(TEXT("file:///%s/{z}/{x}/{reverseY}.%s"), *Dir, *Ext);
		Overlay->Projection = ECesiumUrlTemplateRasterOverlayProjection::Geographic;
		Overlay->bSpecifyTilingScheme = true;
		Overlay->RootTilesX = Info->GetIntegerField(TEXT("rootTilesX"));
		Overlay->RootTilesY = Info->GetIntegerField(TEXT("rootTilesY"));
		const TArray<TSharedPtr<FJsonValue>>* Rect = nullptr;
		if (Info->TryGetArrayField(TEXT("rectangle"), Rect) && Rect->Num() == 4)
		{
			Overlay->RectangleWest = (*Rect)[0]->AsNumber();
			Overlay->RectangleSouth = (*Rect)[1]->AsNumber();
			Overlay->RectangleEast = (*Rect)[2]->AsNumber();
			Overlay->RectangleNorth = (*Rect)[3]->AsNumber();
		}
		Overlay->MinimumLevel = 0;
		Overlay->MaximumLevel = Info->GetIntegerField(TEXT("maxLevel"));
		Overlay->TileWidth = Overlay->TileHeight = Info->GetIntegerField(TEXT("tileSize"));
		Overlay->MaterialLayerKey = LayerKey;
		Globe->AddInstanceComponent(Overlay);
		Overlay->RegisterComponent();
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: %s imagery %s as %s (W %.4f S %.4f E %.4f N %.4f, levels 0-%d, %s)"), What, *Dir, LayerKey,
			Overlay->RectangleWest, Overlay->RectangleSouth, Overlay->RectangleEast, Overlay->RectangleNorth, Overlay->MaximumLevel,
			*Info->GetStringField(TEXT("source")));
		return Overlay;
	}
}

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
		// The whole globe as the WGS84 ellipsoid, with local Earth imagery when there is some: no network, nothing leaves the PC.
		FActorSpawnParameters Params;
		Params.Name = TEXT("Globe_Ellipsoid");
		Params.ObjectFlags |= RF_Transient;
		ACesium3DTileset* Globe = GetWorld()->SpawnActor<ACesium3DTileset>(FVector::ZeroVector, FRotator::ZeroRotator, Params);
		Globe->SetGeoreference(Georeference);
		Globe->SetCreatePhysicsMeshes(false);
		Globe->SetTilesetSource(ETilesetSource::FromEllipsoid);
		// The Earth picture under everything, then the sharper detail of part of Korea on top where there is one.
		const UGeoSyncSettings& Settings = UGeoSyncSettings::Get();
		FString Earth = Settings.AreaEditorImagery, Detail = Settings.AreaEditorDetailImagery;
		FParse::Value(FCommandLine::Get(), TEXT("-geoareaimagery="), Earth);
		FParse::Value(FCommandLine::Get(), TEXT("-geoareadetail="), Detail);
		const bool bImagery = AddImagery(Globe, Earth, TEXT("Overlay0"), TEXT("Earth")) != nullptr;
		DetailOverlay = AddImagery(Globe, Detail, TEXT("Overlay1"), TEXT("Detail"));
		if (UCesiumUrlTemplateRasterOverlay* D = Cast<UCesiumUrlTemplateRasterOverlay>(DetailOverlay))
		{
			const double MidLat = FMath::DegreesToRadians((D->RectangleSouth + D->RectangleNorth) * 0.5);
			DetailSizeM = FMath::Max((D->RectangleEast - D->RectangleWest) * 111320.0 * FMath::Cos(MidLat),
				(D->RectangleNorth - D->RectangleSouth) * 110574.0);
		}
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: globe = WGS84 ellipsoid tileset%s"), bImagery ? TEXT(" with Earth imagery") : TEXT(""));
	}
	Super::StartPlay();
}

void AGeoAreaEditorGameMode::UpdateDetailImagery(double CameraRangeM)
{
	if (!DetailOverlay || DetailSizeM <= 0.0)
	{
		return;
	}
	// On within 6 times the layer's size, off beyond 8 (no flicker in between).
	const bool bShow = bDetailShown ? CameraRangeM < DetailSizeM * 8.0 : CameraRangeM < DetailSizeM * 6.0;
	if (bShow == bDetailShown)
	{
		return;
	}
	bDetailShown = bShow;
	if (bShow)
	{
		DetailOverlay->Activate(true);
	}
	else
	{
		DetailOverlay->Deactivate();
	}
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: detail imagery %s at %.0f km (layer %.0f km)"), bShow ? TEXT("shown") : TEXT("hidden"),
		CameraRangeM / 1000.0, DetailSizeM / 1000.0);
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
	if (const AGeoAreaEditorPawn* P = Cast<AGeoAreaEditorPawn>(GetPawn()))
	{
		if (AGeoAreaEditorGameMode* GM = GetWorld()->GetAuthGameMode<AGeoAreaEditorGameMode>())
		{
			GM->UpdateDetailImagery(P->GetRangeM());
		}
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

	Steps.Add({TEXT("start"), [] { return true; }, [this, P]
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: start view lat=%.3f lon=%.3f alt=%.0f km"), P->GetLatitude(), P->GetLongitude(), P->GetAltitudeM() / 1000.0);
		Shot(TEXT("start"));
	}, 2.f});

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
			// Also without the server: a draft can be made and drawn, only 생성하기 waits for the server.
			Steps.Add({TEXT("create"), [S] { return S->HasListAnswer(); }, [S] { S->PressCreate(); }});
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
				UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: markers after drag: %s; button '%s' (%s), notice '%s'"), *DescribeMarkers(S),
					*S->GetPrimaryLabel(), S->IsPrimaryEnabled() ? TEXT("enabled") : TEXT("disabled"), *S->GetDetailNotice());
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
				UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: after create: button '%s' (%s), notice '%s', toast '%s', markers: %s"),
					*S->GetPrimaryLabel(), S->IsPrimaryEnabled() ? TEXT("enabled") : TEXT("disabled"), *S->GetDetailNotice(), *S->GetToast(), *DescribeMarkers(S));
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

	// -geoareagrab=dx,dy: a left drag of the globe from the screen centre by (dx, dy) pixels; the ground point
	// grabbed at the centre must end up under the cursor.
	FString Grab;
	if (FParse::Value(Cmd, TEXT("-geoareagrab="), Grab, false))
	{
		TArray<FString> V;
		Grab.ParseIntoArray(V, TEXT(","));
		const FVector2D D = V.Num() == 2 ? FVector2D(FCString::Atod(*V[0]), FCString::Atod(*V[1])) : FVector2D(200.0, 0.0);
		TSharedRef<FVector4d> Grabbed = MakeShared<FVector4d>(0, 0, 0, 0);  // lat, lon, cursor x, cursor y
		Steps.Add({TEXT("grab"), [P] { return !P->IsMoving(); }, [this, S, P, D, Grabbed]
		{
			int32 W = 0, H = 0; GetViewportSize(W, H);
			const FVector2D C(W * 0.5, H * 0.5);
			double Lat0 = 0, Lon0 = 0;
			S->ScreenToGeo(C, Lat0, Lon0);
			*Grabbed = FVector4d(Lat0, Lon0, C.X + D.X, C.Y + D.Y);
			S->GrabDrag(C, C + D, 12);
			P->StopMotion();  // the scripted drag takes no time, so its "flick" is meaningless: check where it put the ground
		}, 0.3f});
		Steps.Add({TEXT("grabbed"), [] { return true; }, [this, S, P, D, Grabbed]
		{
			double Lat1 = 0, Lon1 = 0;
			const bool bHit = S->ScreenToGeo(FVector2D(Grabbed->Z, Grabbed->W), Lat1, Lon1);
			UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: grab (%.0f,%.0f): grabbed lat=%.5f lon=%.5f, under the cursor after: lat=%.5f lon=%.5f (%s), camera lat=%.4f lon=%.4f heading=%.2f"),
				D.X, D.Y, Grabbed->X, Grabbed->Y, Lat1, Lon1, bHit ? TEXT("hit") : TEXT("sky"), P->GetLatitude(), P->GetLongitude(), P->GetHeading());
			Shot(TEXT("grab"));
		}, 1.f});
	}

	// -geoareasizes: the live size label for a small, a medium and a large rectangle at the current view.
	if (FParse::Param(Cmd, TEXT("geoareasizes")))
	{
		Steps.Add({TEXT("sizes"), [P] { return !P->IsMoving(); }, [this, S]
		{
			int32 W = 0, H = 0; GetViewportSize(W, H);
			const FVector2D C(W * 0.5, H * 0.5);
			for (const FVector2D Half : {FVector2D(4, 3), FVector2D(110, 80), FVector2D(W * 0.45, H * 0.45)})
			{
				bool bOk = false;
				const FText T = S->DescribeRectSize(C - Half, C + Half, bOk);
				UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: size of %.0fx%.0f px: '%s' (%s)"), Half.X * 2, Half.Y * 2, *T.ToString(), bOk ? TEXT("ok") : TEXT("out"));
			}
			S->PreviewRect(C - FVector2D(110, 80), C + FVector2D(110, 80), true);
		}, 0.2f});
		Steps.Add({TEXT("size ok"), [] { return true; }, [this, S]
		{
			Shot(TEXT("size ok"));
			int32 W = 0, H = 0; GetViewportSize(W, H);
			S->PreviewRect(FVector2D(W * 0.3, H * 0.2), FVector2D(W * 0.9, H * 0.85), true);
		}, 0.5f});
		Steps.Add({TEXT("size big"), [] { return true; }, [this, S]
		{
			Shot(TEXT("size big"));
		}, 0.5f});
		Steps.Add({TEXT("size end"), [] { return true; }, [S] { S->PreviewRect(FVector2D::ZeroVector, FVector2D::ZeroVector, false); }, 0.5f});
	}

	// -geoareawheel=N: N mouse wheel steps at the screen centre (negative zooms out), one every 0.05 s.
	int32 Wheel = 0;
	if (FParse::Value(Cmd, TEXT("-geoareawheel="), Wheel) && Wheel != 0)
	{
		for (int32 I = 0; I < FMath::Abs(Wheel); ++I)
		{
			Steps.Add({TEXT("wheel"), [] { return true; }, [this, S, Wheel]
			{
				int32 W = 0, H = 0;
				GetViewportSize(W, H);
				S->WheelAt(FVector2D(W * 0.5, H * 0.5), Wheel > 0 ? 1.f : -1.f);
			}, 0.05f});
		}
		Steps.Add({TEXT("wheeled"), [] { return true; }, [this, P]
		{
			UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: after wheel: camera at lat=%.4f lon=%.4f alt=%.0f m"), P->GetLatitude(), P->GetLongitude(), P->GetAltitudeM());
			Shot(TEXT("wheel"));
		}, 1.5f});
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
