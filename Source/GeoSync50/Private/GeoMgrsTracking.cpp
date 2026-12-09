#include "GeoMgrsTracking.h"

#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/GameStateBase.h"
#include "GeoCommandLine.h"
#include "GeoGround.h"
#include "GeoMgrs.h"
#include "GeoMgrsFix.h"
#include "GeoPlayOptions.h"
#include "GeoPlayerState.h"
#include "GeoSyncLog.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/DateTime.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
	constexpr double DmPerM = 10.0;

	void AppendLines(const FString& Lines, const FString& Path)
	{
		FFileHelper::SaveStringToFile(Lines, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
	}
}

FString GeoMgrsLog::ServerLogPath(const FDateTime& Started)
{
	return FPaths::ProjectLogDir() / FString::Printf(TEXT("mgrs-server-%s.jsonl"), *Started.ToString(TEXT("%Y%m%d-%H%M%S")));
}

FString GeoMgrsLog::ClientLogPath(uint32 ProcessId)
{
	return FPaths::ProjectLogDir() / FString::Printf(TEXT("mgrs-client-%u.jsonl"), ProcessId);
}

// ---------------------------------------------------------------- fixes

void FGeoMgrsFixUpdater::Update(const AGameStateBase* GameState, int32 NowMs) const
{
	if (!GameState)
	{
		return;
	}
	for (APlayerState* PS : GameState->PlayerArray)
	{
		AGeoPlayerState* GPS = Cast<AGeoPlayerState>(PS);
		const APawn* Pawn = GPS ? GPS->GetPawn() : nullptr;
		if (!Pawn)
		{
			continue;
		}
		FGeoMgrsFix Fix;
		FString Error;
		if (!FGeoMgrsFix::Make(Frame, GeoPawn::FeetLocation(Pawn), GeoidUndulationM, NowMs, Fix, &Error))
		{
			UE_LOG(LogGeoSync, Warning, TEXT("World: no MGRS for %s: %s"), *GPS->GetPlayerName(), *Error);
			continue;
		}
		if (!Fix.SamePlace(GPS->GetMgrs()))
		{
			GPS->SetMgrs(Fix);
		}
	}
}

// ---------------------------------------------------------------- server log

void FGeoMgrsServerLog::Open()
{
	Path = GeoMgrsLog::ServerLogPath(FDateTime::Now());
}

void FGeoMgrsServerLog::Append(const AGameStateBase* GameState, const FGeoFrame& Frame, double GeoidUndulationM, int32 NowMs) const
{
	if (!GameState || !IsOpen())
	{
		return;
	}
	FString Lines;
	for (APlayerState* PS : GameState->PlayerArray)
	{
		const AGeoPlayerState* GPS = Cast<AGeoPlayerState>(PS);
		const APawn* Pawn = GPS ? GPS->GetPawn() : nullptr;
		if (!Pawn || !GPS->GetMgrs().bValid)
		{
			continue;
		}
		const FGeoMgrsFix& Fix = GPS->GetMgrs();
		const FVector Feet = GeoPawn::FeetLocation(Pawn);
		// "mgrs"/"elev_m": the fix clients have (made up to 1/MgrsUpdateHz earlier, at another position).
		// "mgrs_now"/"elev_now": computed from "ue" right now, so position and MGRS can be checked together.
		FGeoMgrsFix Now;
		FGeoMgrsFix::Make(Frame, Feet, GeoidUndulationM, NowMs, Now);
		// "air": 1 while the character is falling or jumping (off the ground on purpose, e.g. over a crest).
		const ACharacter* Character = Cast<ACharacter>(Pawn);
		const int32 bAir = Character && Character->GetCharacterMovement() && Character->GetCharacterMovement()->IsFalling() ? 1 : 0;
		Lines += FString::Printf(TEXT("{\"now\":%d,\"id\":%d,\"name\":\"%s\",\"t\":%d,\"mgrs\":\"%s\",\"elev_m\":%.1f,\"mgrs_now\":\"%s\",\"elev_now\":%.1f,\"air\":%d,\"ue\":[%.1f,%.1f,%.1f]}\n"),
			NowMs, GPS->GetPlayerId(), *GPS->GetPlayerName().ReplaceCharWithEscapedChar(), Fix.ServerTimeMs, *Fix.ToMgrsString(GeoMgrsLog::Digits),
			Fix.ElevationDm / DmPerM, *Now.ToMgrsString(GeoMgrsLog::Digits), Now.ElevationDm / DmPerM, bAir, Feet.X, Feet.Y, Feet.Z);
	}
	if (!Lines.IsEmpty())
	{
		AppendLines(Lines, Path);
	}
}

// ---------------------------------------------------------------- client log

const FGeoMgrsClientLog& FGeoMgrsClientLog::Get()
{
	static const FGeoMgrsClientLog Log = []
	{
		FGeoMgrsClientLog Made;
		if (FGeoCommandLine::Has(GeoPlayOptions::MgrsLog))
		{
			Made.Path = GeoMgrsLog::ClientLogPath(FPlatformProcess::GetCurrentProcessId());
		}
		return Made;
	}();
	return Log;
}

void FGeoMgrsClientLog::Append(int32 PlayerId, const FGeoMgrsFix& Fix) const
{
	if (Path.IsEmpty() || !Fix.bValid)
	{
		return;
	}
	AppendLines(FString::Printf(TEXT("{\"id\":%d,\"t\":%d,\"mgrs\":\"%s\",\"elev_dm\":%d}\n"),
		PlayerId, Fix.ServerTimeMs, *Fix.ToMgrsString(GeoMgrsLog::Digits), Fix.ElevationDm), Path);
}
