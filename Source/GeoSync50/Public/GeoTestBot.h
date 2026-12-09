#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "GeoTestBot.generated.h"

class AGeoLobbyGameState;
class AGeoPlayerController;
class AGeoPlayerState;
class APawn;
struct FGeoBotTuning;

/** Where a bot task runs. */
enum class EGeoBotPhase : uint8
{
	/** Every frame, on any map. */
	Always,
	/** In the lobby, once the server has numbered this player and before the travel starts. */
	Lobby,
	/** On the world map, once the player has a character. */
	Field
};

/** What tasks tell each other: one bot presses Start at most once, whichever task does it. */
struct FGeoBotMemory
{
	bool bStartPressed = false;
};

/** What a bot task sees each frame. Tasks act through the controller's public requests only. */
struct FGeoBotContext
{
	AGeoPlayerController& Controller;
	const FGeoBotTuning& Tuning;
	FRandomStream& Random;
	FGeoBotMemory& Memory;
	float DeltaSeconds = 0.f;
	/** Lobby phase: the replicated lobby, this player, and how many players it lists. */
	const AGeoLobbyGameState* Lobby = nullptr;
	const AGeoPlayerState* Me = nullptr;
	int32 PlayersInLobby = 0;
	/** Field phase: the character, and how long the bot has had one (before and after this frame). */
	APawn* Pawn = nullptr;
	float PawnSecondsBefore = 0.f;
	float PawnSeconds = 0.f;
};

/**
 * One scripted behaviour of the test client (ready up, press Start as host, take a screenshot, wander, ...).
 * A new behaviour is a new task class plus one line in the factory (GeoTestBotTasks.cpp); the others stay as
 * they are.
 */
class GEOSYNC50_API FGeoBotTask
{
public:
	virtual ~FGeoBotTask() = default;
	virtual EGeoBotPhase GetPhase() const = 0;
	virtual void Tick(const FGeoBotContext& Context) = 0;
};

/** "Do it X seconds after the condition first holds": call Tick only while the condition holds. */
struct FGeoBotCountdown
{
	/** True once Seconds have passed since the first call. */
	bool Tick(float Seconds, float DeltaSeconds)
	{
		Remaining = Remaining < 0.f ? Seconds : Remaining - DeltaSeconds;
		return Remaining <= 0.f;
	}

private:
	float Remaining = -1.f;
};

namespace GeoBotTasks
{
	/** The tasks the command line asks for (GeoPlayOptions): none on a normal client. */
	TArray<TSharedRef<FGeoBotTask>> FromCommandLine();
}

/**
 * Drives a local player from the command line for the session tests (Tools/run_session.ps1): owns the tasks and
 * gives each the frame's context in its phase. Created by AGeoPlayerController only when the command line asks
 * for a task.
 */
UCLASS()
class GEOSYNC50_API UGeoTestBot : public UObject
{
	GENERATED_BODY()

public:
	/** A bot for Owner when the command line asks for one; null on a normal client. */
	static UGeoTestBot* CreateIfRequested(AGeoPlayerController& Owner);

	void Tick(AGeoPlayerController& Owner, float DeltaSeconds);

private:
	TArray<TSharedRef<FGeoBotTask>> Tasks;
	FRandomStream Random;
	FGeoBotMemory Memory;
	float PawnSeconds = 0.f;
};
