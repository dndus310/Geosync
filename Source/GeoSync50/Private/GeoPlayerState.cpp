#include "GeoPlayerState.h"

#include "GeoMgrsTracking.h"
#include "GeoPlaySettings.h"
#include "GeoSyncLog.h"
#include "Net/UnrealNetwork.h"

AGeoPlayerState::AGeoPlayerState()
{
	SetNetUpdateFrequency(UGeoPlaySettings::Get().Replication.PlayerStateUpdateHz);
}

void AGeoPlayerState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(AGeoPlayerState, bReady);
	DOREPLIFETIME(AGeoPlayerState, Mgrs);
	DOREPLIFETIME(AGeoPlayerState, bHost);
	DOREPLIFETIME(AGeoPlayerState, JoinOrder);
}

void AGeoPlayerState::CopyProperties(APlayerState* PlayerState)
{
	Super::CopyProperties(PlayerState);
	// Readiness belongs to the lobby; the world map starts everyone not ready. Host and join order carry over.
	if (AGeoPlayerState* Target = Cast<AGeoPlayerState>(PlayerState))
	{
		Target->bReady = false;
		Target->bHost = bHost;
		Target->JoinOrder = JoinOrder;
	}
}

void AGeoPlayerState::SetReady(bool bInReady)
{
	if (HasAuthority())
	{
		bReady = bInReady;
		ForceNetUpdate();
	}
}

void AGeoPlayerState::SetHost(bool bInHost)
{
	if (HasAuthority())
	{
		bHost = bInHost;
		ForceNetUpdate();
	}
}

void AGeoPlayerState::SetJoinOrder(int32 InOrder)
{
	if (HasAuthority())
	{
		JoinOrder = InOrder;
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
	FGeoMgrsClientLog::Get().Append(GetPlayerId(), Mgrs);
}
