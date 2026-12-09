#include "GeoAreaEditorScript.h"

#include "GeoAreaCatalog.h"
#include "GeoAreaEditorInterfaces.h"
#include "GeoAreaEditorWidgets.h"
#include "GeoCommandLine.h"
#include "GeoSyncLog.h"
#include "UnrealClient.h"

/** What the scripted checks do: fixed so their results can be compared from run to run. */
namespace GeoAreaScript
{
	const TCHAR* const ListSeparator = TEXT(",");
	const TCHAR* const PairSeparator = TEXT("|");
	constexpr double MetersPerKm = 1000.0;

	// Waits before a step, seconds.
	constexpr float StepDelay = 0.3f;
	constexpr float SettleDelay = 2.f;       // the first picture, and after a flight: tiles load
	constexpr float BeforeDragDelay = 1.5f;
	constexpr float DefaultCreateDelay = 1.f;
	constexpr float AfterCreateDelay = 0.5f;
	constexpr float PickedDelay = 1.5f;
	constexpr float TypeDelay = 0.15f;
	constexpr float TypedDelay = 0.5f;
	constexpr float ResultDelay = 1.f;
	constexpr float ConfirmDelay = 0.5f;
	constexpr float SizesDelay = 0.2f;
	constexpr float SizeShotDelay = 0.5f;
	constexpr float WheelDelay = 0.05f;
	constexpr float AfterWheelDelay = 1.5f;

	constexpr float FlySeconds = 0.5f;
	/** The create check flies this high: a rectangle of DraftHalfPx then has an allowed size. */
	constexpr double CreateAltitudeM = 30000.0;
	/** Half of the rectangle the create and size checks draw around the screen centre, pixels. */
	const FVector2D DraftHalfPx(110.0, 80.0);
	/** Too small to be a drag. */
	const FVector2D TinyHalfPx(4.0, 3.0);
	/** Nearly the whole screen, as a fraction of it: too big from the heights the checks use. */
	constexpr double HugeHalfOfScreen = 0.45;
	/** The "too big" picture: corners as fractions of the screen. */
	const FVector2D BigFrom(0.3, 0.2);
	const FVector2D BigTo(0.9, 0.85);
	const FVector2D DefaultGrabPx(200.0, 0.0);
	constexpr int32 GrabMoves = 12;

	/** "-option=a,b,c" as exactly Count parts; warns (and returns false) when it is given but malformed. */
	bool ReadList(const TCHAR* Option, int32 Count, const TCHAR* Expected, TArray<FString>& Out)
	{
		FString Value;
		if (!FGeoCommandLine::Read(Option, Value))
		{
			return false;
		}
		Value.ParseIntoArray(Out, ListSeparator);
		if (Out.Num() == Count)
		{
			return true;
		}
		UE_LOG(LogGeoSync, Warning, TEXT("AreaEditor: -%s='%s' ignored, expected %s"), Option, *Value, Expected);
		return false;
	}

	/** "-option=left|right". */
	bool ReadPair(const TCHAR* Option, FString& OutLeft, FString& OutRight)
	{
		FString Value;
		return FGeoCommandLine::Read(Option, Value) && Value.Split(PairSeparator, &OutLeft, &OutRight);
	}

	const TCHAR* EnabledText(bool bEnabled)
	{
		return bEnabled ? TEXT("enabled") : TEXT("disabled");
	}
}

FGeoAreaEditorScript::FGeoAreaEditorScript(UGeoAreaEditorWidget& InScreen, UObject& InCameraObject, IGeoGlobeCamera& InCamera,
	const IGeoGlobeProjector& InProjector, TFunction<void()> InQuit)
	: Screen(&InScreen), CameraObject(&InCameraObject), Camera(InCamera), Projector(InProjector), Quit(MoveTemp(InQuit))
{
	bShots = FGeoCommandLine::Has(GeoAreaScriptOptions::Shot);
	FGeoCommandLine::Read(GeoAreaScriptOptions::Quit, QuitAfter);

	using FSection = void (FGeoAreaEditorScript::*)();
	static const FSection Sections[] = {
		&FGeoAreaEditorScript::AddStart, &FGeoAreaEditorScript::AddFlyTo, &FGeoAreaEditorScript::AddCreate,
		&FGeoAreaEditorScript::AddPick, &FGeoAreaEditorScript::AddType, &FGeoAreaEditorScript::AddRename,
		&FGeoAreaEditorScript::AddDelete, &FGeoAreaEditorScript::AddGrab, &FGeoAreaEditorScript::AddSizes,
		&FGeoAreaEditorScript::AddWheel, &FGeoAreaEditorScript::AddBack};
	for (const FSection Section : Sections)
	{
		(this->*Section)();
	}
	if (Steps.Num() > 0)
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: test script with %d step(s)"), Steps.Num());
	}
}

// ---------------------------------------------------------------- running

void FGeoAreaEditorScript::Tick(float DeltaSeconds)
{
	if (!Screen.IsValid() || !CameraObject.IsValid())
	{
		return;
	}
	if (StepIndex < Steps.Num())
	{
		StepWait += DeltaSeconds;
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
		QuitTimer += DeltaSeconds;
		if (QuitTimer >= QuitAfter)
		{
			QuitAfter = -1.f;
			Quit();
		}
	}
}

void FGeoAreaEditorScript::Add(const TCHAR* Label, TFunction<bool()> Ready, TFunction<void()> Run, float MinDelay)
{
	Steps.Add(FStep{Label, MoveTemp(Ready), MoveTemp(Run), MinDelay});
}

namespace
{
	bool Always() { return true; }
}

TFunction<bool()> FGeoAreaEditorScript::Idle() const
{
	UGeoAreaEditorWidget* S = Screen.Get();
	return [S] { return !S->GetCatalog()->IsBusy() && !S->IsDetailSliding(); };
}

void FGeoAreaEditorScript::Shot(const FString& Label)
{
	if (!bShots)
	{
		return;
	}
	++ShotCount;
	FScreenshotRequest::RequestScreenshot(FString(), true, true);
	UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: screenshot %d (%s)"), ShotCount, *Label);
}

FString FGeoAreaEditorScript::FindKeyByName(const FString& Name) const
{
	const UGeoAreaEditorModel* Model = Screen->GetModel();
	const FString Wanted = FGeoTrainingArea::NameKey(Name);
	for (const FGeoTrainingArea& Area : Model->GetItems())
	{
		if (FGeoTrainingArea::NameKey(Model->ShownName(Area.Key())) == Wanted)
		{
			return Area.Key();
		}
	}
	return FString();
}

FString FGeoAreaEditorScript::DescribeMarkers() const
{
	TArray<FString> Parts;
	for (const auto& Pair : Screen->DescribeVisibleMarkers())
	{
		Parts.Add(FString::Printf(TEXT("%s=%s"), *Screen->GetModel()->ShownName(Pair.Key), Pair.Value ? TEXT("dimmed") : TEXT("active")));
	}
	Parts.Sort();
	return FString::Join(Parts, TEXT(", "));
}

FVector2D FGeoAreaEditorScript::ViewCentre() const
{
	return Projector.GetViewportSizePx() * 0.5;
}

FGeoAreaEditorScript::FStep FGeoAreaEditorScript::PickByName(const FString& Name) const
{
	UGeoAreaEditorWidget* S = Screen.Get();
	return FStep{TEXT("pick ") + Name, [this, Name] { return !FindKeyByName(Name).IsEmpty(); },
		[this, S, Name] { S->PickArea(FindKeyByName(Name)); }, GeoAreaScript::StepDelay};
}

// ---------------------------------------------------------------- sections

void FGeoAreaEditorScript::AddStart()
{
	Add(TEXT("start"), Always, [this]
	{
		const FGeoLatLon At = Camera.GetTarget();
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: start view lat=%.3f lon=%.3f alt=%.0f km"), At.Lat, At.Lon, Camera.GetAltitudeM() / GeoAreaScript::MetersPerKm);
		Shot(TEXT("start"));
	}, GeoAreaScript::SettleDelay);
}

void FGeoAreaEditorScript::AddFlyTo()
{
	TArray<FString> V;
	if (!GeoAreaScript::ReadList(GeoAreaScriptOptions::FlyTo, 3, TEXT("lat,lon,km"), V))
	{
		return;
	}
	const FGeoLatLon To{FCString::Atod(*V[0]), FCString::Atod(*V[1])};
	const double AltitudeM = FCString::Atod(*V[2]) * GeoAreaScript::MetersPerKm;
	Add(TEXT("flyto"), Always, [this, To, AltitudeM] { Camera.FlyTo(To, AltitudeM, GeoAreaScript::FlySeconds); }, GeoAreaScript::StepDelay);
	Add(TEXT("flown"), [this] { return !Camera.IsFlying(); }, [this]
	{
		const FGeoLatLon At = Camera.GetTarget();
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: camera at lat=%.3f lon=%.3f alt=%.0f km, markers drawn: %s"),
			At.Lat, At.Lon, Camera.GetAltitudeM() / GeoAreaScript::MetersPerKm, *DescribeMarkers());
		Shot(TEXT("flyto"));
	}, GeoAreaScript::SettleDelay);
}

void FGeoAreaEditorScript::AddCreate()
{
	TArray<FString> V;
	if (!GeoAreaScript::ReadList(GeoAreaScriptOptions::Create, 3, TEXT("name,lat,lon (quote the whole argument when the name has spaces)"), V))
	{
		return;
	}
	UGeoAreaEditorWidget* S = Screen.Get();
	const FString Name = V[0];
	const FGeoLatLon At{FCString::Atod(*V[1]), FCString::Atod(*V[2])};
	// Also without the server: a draft can be made and drawn, only 생성하기 waits for the server.
	Add(TEXT("create"), [S] { return S->GetCatalog()->HasListAnswer(); }, [S] { S->PressCreate(); }, GeoAreaScript::StepDelay);
	Add(TEXT("fly"), Idle(), [this, At] { Camera.FlyTo(At, GeoAreaScript::CreateAltitudeM, GeoAreaScript::FlySeconds); }, GeoAreaScript::StepDelay);
	Add(TEXT("drag on"), [this] { return !Camera.IsFlying(); }, [S] { S->PressDragToggle(); }, GeoAreaScript::BeforeDragDelay);
	Add(TEXT("drag"), Always, [this, S]
	{
		const FVector2D C = ViewCentre();
		S->DragRectangle(C - GeoAreaScript::DraftHalfPx, C + GeoAreaScript::DraftHalfPx);
	}, GeoAreaScript::StepDelay);
	Add(TEXT("name"), Always, [this, S, Name]
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: markers after drag: %s; button '%s' (%s), notice '%s'"), *DescribeMarkers(),
			*S->GetPrimaryLabel(), GeoAreaScript::EnabledText(S->IsPrimaryEnabled()), *S->GetDetailNotice());
		S->TypeName(Name, false);
	}, GeoAreaScript::StepDelay);
	Add(TEXT("named"), Always, [this] { Shot(TEXT("draft")); }, GeoAreaScript::StepDelay);
	Add(TEXT("press create"), Always, [S]
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: press 생성하기"));
		S->PressPrimary();
	}, FGeoCommandLine::Get(GeoAreaScriptOptions::CreateDelay, GeoAreaScript::DefaultCreateDelay));
	Add(TEXT("created"), Idle(), [this, S]
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: after create: button '%s' (%s), notice '%s', toast '%s', markers: %s"),
			*S->GetPrimaryLabel(), GeoAreaScript::EnabledText(S->IsPrimaryEnabled()), *S->GetDetailNotice(), *S->GetToast(), *DescribeMarkers());
		Shot(TEXT("created"));
	}, GeoAreaScript::AfterCreateDelay);
}

void FGeoAreaEditorScript::AddPick()
{
	FString Name;
	if (!FGeoCommandLine::Read(GeoAreaScriptOptions::Pick, Name))
	{
		return;
	}
	Steps.Add(PickByName(Name));
	Add(TEXT("picked"), Idle(), [this] { Shot(TEXT("picked")); }, GeoAreaScript::PickedDelay);
}

void FGeoAreaEditorScript::AddType()
{
	FString Name, Text;
	if (!GeoAreaScript::ReadPair(GeoAreaScriptOptions::Type, Name, Text))
	{
		return;
	}
	UGeoAreaEditorWidget* S = Screen.Get();
	Steps.Add(PickByName(Name));
	for (int32 Length = 1; Length <= Text.Len(); ++Length)
	{
		const FString Typed = Text.Left(Length);
		Add(TEXT("type"), Idle(), [S, Typed] { S->TypeName(Typed, false); }, GeoAreaScript::TypeDelay);
	}
	Add(TEXT("typed"), Idle(), [this] { Shot(TEXT("typing")); }, GeoAreaScript::TypedDelay);
}

void FGeoAreaEditorScript::AddRename()
{
	FString Old, New;
	if (!GeoAreaScript::ReadPair(GeoAreaScriptOptions::Rename, Old, New))
	{
		return;
	}
	UGeoAreaEditorWidget* S = Screen.Get();
	Steps.Add(PickByName(Old));
	Add(TEXT("rename"), Idle(), [S, New] { S->TypeName(New, true); }, GeoAreaScript::StepDelay);
	Add(TEXT("renamed"), Idle(), [this, S]
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: after rename: toast '%s'"), *S->GetToast());
		Shot(TEXT("renamed"));
	}, GeoAreaScript::ResultDelay);
}

void FGeoAreaEditorScript::AddDelete()
{
	FString Name;
	if (!FGeoCommandLine::Read(GeoAreaScriptOptions::Delete, Name))
	{
		return;
	}
	UGeoAreaEditorWidget* S = Screen.Get();
	Steps.Add(PickByName(Name));
	Add(TEXT("delete"), Idle(), [S] { S->PressDelete(); }, GeoAreaScript::ResultDelay);
	Add(TEXT("confirm"), Always, [this, S] { Shot(TEXT("confirm")); S->PressConfirmYes(); }, GeoAreaScript::ConfirmDelay);
	Add(TEXT("deleted"), Idle(), [this]
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: after delete: markers: %s"), *DescribeMarkers());
		Shot(TEXT("deleted"));
	}, GeoAreaScript::ResultDelay);
}

void FGeoAreaEditorScript::AddGrab()
{
	// A left drag of the globe from the screen centre: the ground point grabbed there must end up under the cursor.
	FString Value;
	if (!FGeoCommandLine::Read(GeoAreaScriptOptions::Grab, Value))
	{
		return;
	}
	TArray<FString> V;
	Value.ParseIntoArray(V, GeoAreaScript::ListSeparator);
	const FVector2D DeltaPx = V.Num() == 2 ? FVector2D(FCString::Atod(*V[0]), FCString::Atod(*V[1])) : GeoAreaScript::DefaultGrabPx;
	struct FGrabbed
	{
		FGeoLatLon Ground;
		FVector2D CursorPx = FVector2D::ZeroVector;
	};
	const TSharedRef<FGrabbed> Grabbed = MakeShared<FGrabbed>();
	UGeoAreaEditorWidget* S = Screen.Get();
	Add(TEXT("grab"), [this] { return !Camera.IsMoving(); }, [this, S, DeltaPx, Grabbed]
	{
		const FVector2D C = ViewCentre();
		Projector.PixelToGeo(C, Grabbed->Ground);
		Grabbed->CursorPx = C + DeltaPx;
		S->GrabDrag(C, C + DeltaPx, GeoAreaScript::GrabMoves);
		Camera.StopMotion();  // the scripted drag takes no time, so its "flick" is meaningless: check where it put the ground
	}, GeoAreaScript::StepDelay);
	Add(TEXT("grabbed"), Always, [this, DeltaPx, Grabbed]
	{
		FGeoLatLon Under;
		const bool bHit = Projector.PixelToGeo(Grabbed->CursorPx, Under);
		const FGeoLatLon At = Camera.GetTarget();
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: grab (%.0f,%.0f): grabbed lat=%.5f lon=%.5f, under the cursor after: lat=%.5f lon=%.5f (%s), camera lat=%.4f lon=%.4f heading=%.2f"),
			DeltaPx.X, DeltaPx.Y, Grabbed->Ground.Lat, Grabbed->Ground.Lon, Under.Lat, Under.Lon, bHit ? TEXT("hit") : TEXT("sky"), At.Lat, At.Lon, Camera.GetHeading());
		Shot(TEXT("grab"));
	}, GeoAreaScript::ResultDelay);
}

void FGeoAreaEditorScript::AddSizes()
{
	if (!FGeoCommandLine::Has(GeoAreaScriptOptions::Sizes))
	{
		return;
	}
	UGeoAreaEditorWidget* S = Screen.Get();
	Add(TEXT("sizes"), [this] { return !Camera.IsMoving(); }, [this, S]
	{
		const FVector2D C = ViewCentre();
		for (const FVector2D Half : {GeoAreaScript::TinyHalfPx, GeoAreaScript::DraftHalfPx, Projector.GetViewportSizePx() * GeoAreaScript::HugeHalfOfScreen})
		{
			bool bOk = false;
			const FText Label = S->DescribeRectSize(C - Half, C + Half, bOk);
			UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: size of %.0fx%.0f px: '%s' (%s)"), Half.X * 2, Half.Y * 2, *Label.ToString(), bOk ? TEXT("ok") : TEXT("out"));
		}
		S->PreviewRect(C - GeoAreaScript::DraftHalfPx, C + GeoAreaScript::DraftHalfPx, true);
	}, GeoAreaScript::SizesDelay);
	Add(TEXT("size ok"), Always, [this, S]
	{
		Shot(TEXT("size ok"));
		const FVector2D View = Projector.GetViewportSizePx();
		S->PreviewRect(View * GeoAreaScript::BigFrom, View * GeoAreaScript::BigTo, true);
	}, GeoAreaScript::SizeShotDelay);
	Add(TEXT("size big"), Always, [this] { Shot(TEXT("size big")); }, GeoAreaScript::SizeShotDelay);
	Add(TEXT("size end"), Always, [S] { S->PreviewRect(FVector2D::ZeroVector, FVector2D::ZeroVector, false); }, GeoAreaScript::SizeShotDelay);
}

void FGeoAreaEditorScript::AddWheel()
{
	const int32 Count = FGeoCommandLine::Get(GeoAreaScriptOptions::Wheel, 0);
	if (Count == 0)
	{
		return;
	}
	UGeoAreaEditorWidget* S = Screen.Get();
	const float OneStep = Count > 0 ? 1.f : -1.f;
	for (int32 I = 0; I < FMath::Abs(Count); ++I)
	{
		Add(TEXT("wheel"), Always, [this, S, OneStep] { S->WheelAt(ViewCentre(), OneStep); }, GeoAreaScript::WheelDelay);
	}
	Add(TEXT("wheeled"), Always, [this]
	{
		const FGeoLatLon At = Camera.GetTarget();
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: after wheel: camera at lat=%.4f lon=%.4f alt=%.0f m"), At.Lat, At.Lon, Camera.GetAltitudeM());
		Shot(TEXT("wheel"));
	}, GeoAreaScript::AfterWheelDelay);
}

void FGeoAreaEditorScript::AddBack()
{
	float After = -1.f;
	if (!FGeoCommandLine::Read(GeoAreaScriptOptions::Back, After))
	{
		return;
	}
	UGeoAreaEditorWidget* S = Screen.Get();
	Add(TEXT("back"), Idle(), [S]
	{
		UE_LOG(LogGeoSync, Log, TEXT("AreaEditor: press 로비로"));
		S->PressBack();
	}, After);
}
