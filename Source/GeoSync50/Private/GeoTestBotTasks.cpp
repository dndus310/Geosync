#include "GeoTestBot.h"

#include "GameFramework/Pawn.h"
#include "GeoCommandLine.h"
#include "GeoLobbyScreen.h"
#include "GeoPlayOptions.h"
#include "GeoPlaySettings.h"
#include "GeoPlayerController.h"
#include "GeoPlayerState.h"
#include "GeoSyncLog.h"
#include "UnrealClient.h"

namespace
{
	const TCHAR* const QuitCommand = TEXT("quit");
	const TCHAR* const HighResShotCommand = TEXT("HighResShot");
	constexpr double FullTurnDeg = 360.0;

	/** A screenshot of the viewport with the UI on it. */
	void ShootScreen()
	{
		FScreenshotRequest::RequestScreenshot(FString(), true, true);
	}

	// ------------------------------------------------------------ any map

	/** -geoopenareaeditor[=<s>]: press "훈련지역 편집" a little after the lobby screen is up, once per process (coming back must not loop). */
	class FOpenAreaEditorTask : public FGeoBotTask
	{
	public:
		explicit FOpenAreaEditorTask(float InDelay) : Delay(InDelay) {}
		virtual EGeoBotPhase GetPhase() const override { return EGeoBotPhase::Always; }
		virtual void Tick(const FGeoBotContext& Context) override
		{
			static bool bUsed = false;
			if (bUsed || !Context.Controller.GetLobbyScreen().IsShown() || !Context.Controller.PlayerState)
			{
				return;
			}
			Waited += Context.DeltaSeconds;
			if (Waited >= Delay)
			{
				bUsed = true;
				Context.Controller.OpenAreaEditor();
			}
		}

	private:
		float Delay;
		float Waited = 0.f;
	};

	/** -geobot: ready as soon as the player state is there. */
	class FReadyTask : public FGeoBotTask
	{
	public:
		virtual EGeoBotPhase GetPhase() const override { return EGeoBotPhase::Always; }
		virtual void Tick(const FGeoBotContext& Context) override
		{
			if (!bSent && Context.Controller.PlayerState)
			{
				bSent = true;
				Context.Controller.SetReady(true);
			}
		}

	private:
		bool bSent = false;
	};

	// ------------------------------------------------------------ lobby

	/** -geohostleave=<N>: the host quits the game once N players are in the lobby. */
	class FHostLeaveTask : public FGeoBotTask
	{
	public:
		explicit FHostLeaveTask(int32 InPlayers) : Players(InPlayers) {}
		virtual EGeoBotPhase GetPhase() const override { return EGeoBotPhase::Lobby; }
		virtual void Tick(const FGeoBotContext& Context) override
		{
			if (bDone || !Context.Me->IsHost() || Context.PlayersInLobby < Players)
			{
				return;
			}
			if (Wait.Tick(Context.Tuning.HostLeaveWaitSeconds, Context.DeltaSeconds))
			{
				bDone = true;
				UE_LOG(LogGeoSync, Display, TEXT("Bot: host leaves the lobby with %d players"), Context.PlayersInLobby);
				Context.Controller.ConsoleCommand(QuitCommand);
			}
		}

	private:
		int32 Players;
		FGeoBotCountdown Wait;
		bool bDone = false;
	};

	/** -geohostshot: screenshot of the lobby screen after this player becomes host by handover. */
	class FHostShotTask : public FGeoBotTask
	{
	public:
		virtual EGeoBotPhase GetPhase() const override { return EGeoBotPhase::Lobby; }
		virtual void Tick(const FGeoBotContext& Context) override
		{
			const FGeoLobbyScreen& Screen = Context.Controller.GetLobbyScreen();
			if (bTaken || !Screen.IsShown())
			{
				return;
			}
			bSawGuest |= !Context.Me->IsHost();
			// Became host by handover: a moment for the screen to show it, then capture.
			if (bSawGuest && Context.Me->IsHost() && Wait.Tick(Context.Tuning.ShotSettleSeconds, Context.DeltaSeconds))
			{
				bTaken = true;
				ShootScreen();
				UE_LOG(LogGeoSync, Display, TEXT("Bot: became host by handover, lobby screenshot with %d players listed"), Screen.GetListedCount());
			}
		}

	private:
		FGeoBotCountdown Wait;
		bool bSawGuest = false;
		bool bTaken = false;
	};

	/** -geohoststart=<N>: the host presses Start once N players are in the lobby. */
	class FHostStartTask : public FGeoBotTask
	{
	public:
		explicit FHostStartTask(int32 InPlayers) : Players(InPlayers) {}
		virtual EGeoBotPhase GetPhase() const override { return EGeoBotPhase::Lobby; }
		virtual void Tick(const FGeoBotContext& Context) override
		{
			if (Context.Memory.bStartPressed || !Context.Me->IsHost() || Context.PlayersInLobby < Players)
			{
				return;
			}
			if (Wait.Tick(Context.Tuning.HostStartWaitSeconds, Context.DeltaSeconds))
			{
				Context.Memory.bStartPressed = true;
				UE_LOG(LogGeoSync, Display, TEXT("Bot: host presses Start with %d players"), Context.PlayersInLobby);
				Context.Controller.RequestStart();
			}
		}

	private:
		int32 Players;
		FGeoBotCountdown Wait;
	};

	/** -geostarttry: a player who is not the host presses Start once (the server must refuse). */
	class FStartTryTask : public FGeoBotTask
	{
	public:
		virtual EGeoBotPhase GetPhase() const override { return EGeoBotPhase::Lobby; }
		virtual void Tick(const FGeoBotContext& Context) override
		{
			if (!Context.Memory.bStartPressed && !Context.Me->IsHost())
			{
				Context.Memory.bStartPressed = true;
				UE_LOG(LogGeoSync, Display, TEXT("Bot: not host, presses Start anyway"));
				Context.Controller.RequestStart();
			}
		}
	};

	/** -geolobbyshot=<N>: screenshot of the lobby screen once it lists N players. */
	class FLobbyShotTask : public FGeoBotTask
	{
	public:
		explicit FLobbyShotTask(int32 InPlayers) : Players(InPlayers) {}
		virtual EGeoBotPhase GetPhase() const override { return EGeoBotPhase::Lobby; }
		virtual void Tick(const FGeoBotContext& Context) override
		{
			const FGeoLobbyScreen& Screen = Context.Controller.GetLobbyScreen();
			if (bTaken || !Screen.IsShown() || Screen.GetListedCount() < Players)
			{
				return;
			}
			// A moment more, so the list and the server's reply have settled on screen.
			if (Wait.Tick(Context.Tuning.ShotSettleSeconds, Context.DeltaSeconds))
			{
				bTaken = true;
				ShootScreen();
				UE_LOG(LogGeoSync, Display, TEXT("Bot: lobby screenshot with %d players listed"), Screen.GetListedCount());
			}
		}

	private:
		int32 Players;
		FGeoBotCountdown Wait;
		bool bTaken = false;
	};

	// ------------------------------------------------------------ field

	/** -geogo=<MGRS>: GeoGo once, a few seconds after the bot has a character. */
	class FGoTask : public FGeoBotTask
	{
	public:
		explicit FGoTask(const FString& InMgrs) : Mgrs(InMgrs) {}
		virtual EGeoBotPhase GetPhase() const override { return EGeoBotPhase::Field; }
		virtual void Tick(const FGeoBotContext& Context) override
		{
			const float Due = Context.Tuning.GoDelaySeconds;
			if (Context.PawnSecondsBefore < Due && Context.PawnSeconds >= Due)
			{
				Context.Controller.GeoGo(Mgrs);
			}
		}

	private:
		FString Mgrs;
	};

	/** -geoshot=<seconds>: views around the character (north first, turning clockwise), a little below the horizon. */
	class FShotsTask : public FGeoBotTask
	{
	public:
		explicit FShotsTask(float InDelay) : Delay(InDelay) {}
		virtual EGeoBotPhase GetPhase() const override { return EGeoBotPhase::Field; }
		virtual void Tick(const FGeoBotContext& Context) override
		{
			const FGeoBotTuning& Tuning = Context.Tuning;
			if (Taken >= Tuning.ShotCount || Context.PawnSeconds < Delay + Tuning.ShotIntervalSeconds * Taken)
			{
				return;
			}
			const double Yaw = Tuning.ShotFirstYawDeg + Tuning.ShotYawStepDeg * Taken;
			Context.Controller.SetControlRotation(FRotator(Tuning.ShotPitchDeg, Yaw, 0.0));
			Context.Controller.ConsoleCommand(FString::Printf(TEXT("%s %s"), HighResShotCommand, *Tuning.ShotResolution));
			UE_LOG(LogGeoSync, Display, TEXT("Bot: screenshot %d at %s, yaw %.0f"), Taken, *Context.Pawn->GetActorLocation().ToString(), Yaw);
			++Taken;
		}

	private:
		float Delay;
		int32 Taken = 0;
	};

	/** -geobot without -geoshot: walk, turning to a new random direction every few seconds. */
	class FWanderTask : public FGeoBotTask
	{
	public:
		virtual EGeoBotPhase GetPhase() const override { return EGeoBotPhase::Field; }
		virtual void Tick(const FGeoBotContext& Context) override
		{
			TurnIn -= Context.DeltaSeconds;
			if (TurnIn <= 0.f)
			{
				TurnIn = Context.Random.FRandRange(Context.Tuning.WanderTurnMinSeconds, Context.Tuning.WanderTurnMaxSeconds);
				Direction = FRotator(0.0, Context.Random.FRandRange(0.f, float(FullTurnDeg)), 0.0).Vector();
			}
			Context.Pawn->AddMovementInput(Direction, 1.f);
		}

	private:
		float TurnIn = 0.f;
		FVector Direction = FVector::ForwardVector;
	};
}

TArray<TSharedRef<FGeoBotTask>> GeoBotTasks::FromCommandLine()
{
	TArray<TSharedRef<FGeoBotTask>> Tasks;
	// Works on any client, bot or not.
	float OpenDelay = UGeoPlaySettings::Get().Bot.AreaEditorOpenDelaySeconds;
	if (FGeoCommandLine::HasOrRead(GeoPlayOptions::OpenAreaEditor, OpenDelay))
	{
		Tasks.Add(MakeShared<FOpenAreaEditorTask>(OpenDelay));
	}
	if (!FGeoCommandLine::Has(GeoPlayOptions::Bot))
	{
		return Tasks;
	}

	Tasks.Add(MakeShared<FReadyTask>());

	// Lobby, in the order they are checked each frame.
	if (const int32 Players = FGeoCommandLine::Get(GeoPlayOptions::HostLeave, 0); Players > 0)
	{
		Tasks.Add(MakeShared<FHostLeaveTask>(Players));
	}
	if (FGeoCommandLine::Has(GeoPlayOptions::HostShot))
	{
		Tasks.Add(MakeShared<FHostShotTask>());
	}
	if (const int32 Players = FGeoCommandLine::Get(GeoPlayOptions::HostStart, 0); Players > 0)
	{
		Tasks.Add(MakeShared<FHostStartTask>(Players));
	}
	if (FGeoCommandLine::Has(GeoPlayOptions::StartTry))
	{
		Tasks.Add(MakeShared<FStartTryTask>());
	}
	if (const int32 Players = FGeoCommandLine::Get(GeoPlayOptions::LobbyShot, 0); Players > 0)
	{
		Tasks.Add(MakeShared<FLobbyShotTask>(Players));
	}

	// Field: a bot that takes pictures stands still; any other wanders.
	if (const FString Mgrs = FGeoCommandLine::Get(GeoPlayOptions::Go, FString()); !Mgrs.IsEmpty())
	{
		Tasks.Add(MakeShared<FGoTask>(Mgrs));
	}
	if (const float ShotDelay = FGeoCommandLine::Get(GeoPlayOptions::Shot, -1.f); ShotDelay >= 0.f)
	{
		Tasks.Add(MakeShared<FShotsTask>(ShotDelay));
	}
	else
	{
		Tasks.Add(MakeShared<FWanderTask>());
	}
	return Tasks;
}
