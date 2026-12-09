#pragma once

#include "CoreMinimal.h"

class IGeoGlobeCamera;
class IGeoGlobeProjector;
class UGeoAreaEditorWidget;

/**
 * Command line options that drive the area editor without a person (read through FGeoCommandLine):
 *
 *   -geoareaflyto=<lat>,<lon>,<km>     move the camera before anything else
 *   -geoareacreate=<name>,<lat>,<lon>  create a draft, fly there, rectangle-drag around it, type the name, 생성하기
 *   -geoareacreatedelay=<s>            wait this long before 생성하기 (default 1; time to stop the server for E-11)
 *   -geoareapick=<name>                pick an item and wait (detail slide check)
 *   -geoareatype=<name>|<text>         pick an item and type text letter by letter (live update check, no commit)
 *   -geoarearename=<old>|<new>         pick an item, type the new name, commit (Enter)
 *   -geoareadelete=<name>              pick an item, 삭제, confirm
 *   -geoareagrab=<dx>,<dy>             drag the globe from the screen centre; the grabbed ground must follow the cursor
 *   -geoareasizes                      the live size label for a small, a medium and a large rectangle
 *   -geoareawheel=<n>                  n wheel steps at the screen centre (negative zooms out)
 *   -geoareaback=<seconds>             press 로비로 that long after the other steps
 *   -geoareashot                       screenshot (with UI) after each step
 *   -geoareaquit=<seconds>             quit that long after the script ends (default: stay)
 */
namespace GeoAreaScriptOptions
{
	inline const TCHAR* const FlyTo = TEXT("geoareaflyto");
	inline const TCHAR* const Create = TEXT("geoareacreate");
	inline const TCHAR* const CreateDelay = TEXT("geoareacreatedelay");
	inline const TCHAR* const Pick = TEXT("geoareapick");
	inline const TCHAR* const Type = TEXT("geoareatype");
	inline const TCHAR* const Rename = TEXT("geoarearename");
	inline const TCHAR* const Delete = TEXT("geoareadelete");
	inline const TCHAR* const Grab = TEXT("geoareagrab");
	inline const TCHAR* const Sizes = TEXT("geoareasizes");
	inline const TCHAR* const Wheel = TEXT("geoareawheel");
	inline const TCHAR* const Back = TEXT("geoareaback");
	inline const TCHAR* const Shot = TEXT("geoareashot");
	inline const TCHAR* const Quit = TEXT("geoareaquit");
}

/**
 * The scripted test of the area editor: a list of steps built from the command line, run one after another
 * through the same calls the buttons and the mouse make. Each option adds its own steps (one function per
 * option), so a new check is a new function and a line in the table of sections.
 */
class GEOSYNC50_API FGeoAreaEditorScript
{
public:
	/** Quit is called once, QuitAfter seconds after the last step (when -geoareaquit was given). */
	FGeoAreaEditorScript(UGeoAreaEditorWidget& InScreen, UObject& InCameraObject, IGeoGlobeCamera& InCamera,
		const IGeoGlobeProjector& InProjector, TFunction<void()> InQuit);

	void Tick(float DeltaSeconds);

private:
	struct FStep
	{
		FString Label;
		TFunction<bool()> Ready;  // wait until true
		TFunction<void()> Run;
		float MinDelay = 0.3f;    // and at least this long after the step before
	};

	// One per option, in the order they run.
	void AddStart();
	void AddFlyTo();
	void AddCreate();
	void AddPick();
	void AddType();
	void AddRename();
	void AddDelete();
	void AddGrab();
	void AddSizes();
	void AddWheel();
	void AddBack();

	void Add(const TCHAR* Label, TFunction<bool()> Ready, TFunction<void()> Run, float MinDelay);
	FStep PickByName(const FString& Name) const;
	TFunction<bool()> Idle() const;
	void Shot(const FString& Label);
	FString FindKeyByName(const FString& Name) const;
	FString DescribeMarkers() const;
	FVector2D ViewCentre() const;

	TWeakObjectPtr<UGeoAreaEditorWidget> Screen;
	TWeakObjectPtr<UObject> CameraObject;
	IGeoGlobeCamera& Camera;
	const IGeoGlobeProjector& Projector;
	TFunction<void()> Quit;

	TArray<FStep> Steps;
	int32 StepIndex = 0;
	float StepWait = 0.f;
	float QuitAfter = -1.f;
	float QuitTimer = 0.f;
	bool bShots = false;
	int32 ShotCount = 0;
};
