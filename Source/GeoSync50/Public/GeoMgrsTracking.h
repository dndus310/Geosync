#pragma once

#include "CoreMinimal.h"

class AGameStateBase;
class FGeoFrame;
struct FGeoMgrsFix;

/** The MGRS logs Tools/compare_mgrs_logs.py and Tools/terrain/check_session_ground.py read: names and precision. */
namespace GeoMgrsLog
{
	/** MGRS digits written to the logs: 10 = 1 m. */
	inline constexpr int32 Digits = 10;
	/** Saved/Logs/mgrs-server-<yyyymmdd-hhmmss>.jsonl */
	GEOSYNC50_API FString ServerLogPath(const FDateTime& Started);
	/** Saved/Logs/mgrs-client-<pid>.jsonl */
	GEOSYNC50_API FString ClientLogPath(uint32 ProcessId);
}

/**
 * Computes every player's MGRS fix on the server (the only place MGRS is computed) and hands it to the player
 * state, which replicates it. Only a new 1 m square or elevation is set, so the time stamp alone never replicates.
 */
class GEOSYNC50_API FGeoMgrsFixUpdater
{
public:
	FGeoMgrsFixUpdater(const FGeoFrame& InFrame, double InGeoidUndulationM) : Frame(InFrame), GeoidUndulationM(InGeoidUndulationM) {}

	void Update(const AGameStateBase* GameState, int32 NowMs) const;

private:
	const FGeoFrame& Frame;
	double GeoidUndulationM;
};

/** The server's side of the MGRS check: one JSON line per player and tick, appended to a file. */
class GEOSYNC50_API FGeoMgrsServerLog
{
public:
	/** Starts a new log file named after the current time. */
	void Open();
	bool IsOpen() const { return !Path.IsEmpty(); }
	const FString& GetPath() const { return Path; }

	void Append(const AGameStateBase* GameState, const FGeoFrame& Frame, double GeoidUndulationM, int32 NowMs) const;

private:
	FString Path;
};

/** A client's side of the MGRS check (-geomgrslog): every fix it receives, one JSON line each. */
class GEOSYNC50_API FGeoMgrsClientLog
{
public:
	/** The process's log; writes nothing unless the client was started with -geomgrslog. */
	static const FGeoMgrsClientLog& Get();

	void Append(int32 PlayerId, const FGeoMgrsFix& Fix) const;

private:
	FString Path;
};
