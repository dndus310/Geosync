#include "GeoPlayerState.h"

#include "GeoSyncLog.h"
#include "HAL/PlatformProcess.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Net/UnrealNetwork.h"

namespace
{
	/** Clients started with -geomgrslog append every received fix to Saved/Logs/mgrs-client-<pid>.jsonl. */
	const FString& ClientLogPath()
	{
		static const FString Path = FParse::Param(FCommandLine::Get(), TEXT("geomgrslog"))
			? FPaths::ProjectLogDir() / FString::Printf(TEXT("mgrs-client-%u.jsonl"), FPlatformProcess::GetCurrentProcessId())
			: FString();
		return Path;
	}
}

AGeoPlayerState::AGeoPlayerState()
{
	// MGRS changes at most a few times per second per player.
	SetNetUpdateFrequency(5.f);
}

void AGeoPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGeoPlayerState, bReady);
	DOREPLIFETIME(AGeoPlayerState, Mgrs);
}

void AGeoPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);
	// Readiness belongs to the lobby; the world map starts everyone not ready.
	if (AGeoPlayerState* Target = Cast<AGeoPlayerState>(PlayerState))
	{
		Target->bReady = false;
	}
}

void AGeoPlayerState::SetReady(bool bInReady)
{
	if (HasAuthority())
	{
		bReady = bInReady;
	}
}

void AGeoPlayerState::SetMgrs(const FGeoMgrsFix& InFix)
{
	if (HasAuthority())
	{
		Mgrs = InFix;
	}
}

void AGeoPlayerState::OnRep_Ready()
{
	UE_LOG(LogGeoSync, Verbose, TEXT("%s ready=%d"), *GetPlayerName(), bReady ? 1 : 0);
}

void AGeoPlayerState::OnRep_Mgrs()
{
	const FString& Path = ClientLogPath();
	if (Path.IsEmpty() || !Mgrs.bValid)
	{
		return;
	}
	const FString Line = FString::Printf(TEXT("{\"id\":%d,\"t\":%d,\"mgrs\":\"%s\",\"elev_dm\":%d}\n"),
		GetPlayerId(), Mgrs.ServerTimeMs, *Mgrs.ToMgrsString(10), Mgrs.ElevationDm);
	FFileHelper::SaveStringToFile(Line, *Path, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM, &IFileManager::Get(), FILEWRITE_Append);
}
