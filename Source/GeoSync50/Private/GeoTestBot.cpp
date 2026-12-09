#include "GeoTestBot.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GeoLobbyGameState.h"
#include "GeoPlaySettings.h"
#include "GeoPlayerController.h"
#include "GeoPlayerState.h"
#include "HAL/PlatformProcess.h"

UGeoTestBot* UGeoTestBot::CreateIfRequested(AGeoPlayerController& Owner)
{
	TArray<TSharedRef<FGeoBotTask>> Tasks = GeoBotTasks::FromCommandLine();
	if (Tasks.IsEmpty())
	{
		return nullptr;
	}
	UGeoTestBot* Bot = NewObject<UGeoTestBot>(&Owner);
	Bot->Tasks = MoveTemp(Tasks);
	// Every bot process wanders its own way.
	Bot->Random.Initialize(static_cast<int32>(FPlatformProcess::GetCurrentProcessId()));
	return Bot;
}

void UGeoTestBot::Tick(AGeoPlayerController& Owner, float DeltaSeconds)
{
	FGeoBotContext Context{Owner, UGeoPlaySettings::Get().Bot, Random, Memory};
	Context.DeltaSeconds = DeltaSeconds;
	auto Run = [this, &Context](EGeoBotPhase Phase)
	{
		for (const TSharedRef<FGeoBotTask>& Task : Tasks)
		{
			if (Task->GetPhase() == Phase)
			{
				Task->Tick(Context);
			}
		}
	};

	Run(EGeoBotPhase::Always);

	const UWorld* World = Owner.GetWorld();
	if (const AGeoLobbyGameState* Lobby = World ? World->GetGameState<AGeoLobbyGameState>() : nullptr)
	{
		const AGeoPlayerState* Me = Owner.GetPlayerState<AGeoPlayerState>();
		if (Me && Me->GetJoinOrder() > 0 && !Lobby->IsStarting())
		{
			Context.Lobby = Lobby;
			Context.Me = Me;
			Context.PlayersInLobby = Lobby->PlayerArray.Num();
			Run(EGeoBotPhase::Lobby);
		}
		return;
	}

	if (APawn* Pawn = Owner.GetPawn())
	{
		Context.Pawn = Pawn;
		Context.PawnSecondsBefore = PawnSeconds;
		PawnSeconds += DeltaSeconds;
		Context.PawnSeconds = PawnSeconds;
		Run(EGeoBotPhase::Field);
	}
}
