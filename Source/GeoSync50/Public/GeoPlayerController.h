#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GeoPlayerController.generated.h"

/**
 * Lobby readiness, MGRS commands, and the test bot.
 *
 * Console commands (local player):
 *   GeoReady            mark ready in the lobby
 *   GeoStart            start the travel now (test / operator)
 *   GeoGo <MGRS>        move your character to an MGRS reference on the ground
 *   GeoWhere            print your server-computed MGRS
 *
 * Started with -geobot, the client readies itself in the lobby and wanders on the world map.
 * Test options for a bot: -geogo=<MGRS> runs GeoGo once 3 s after it has a character;
 * -geoshot=<seconds> stops wandering and, that long after it has a character, takes four
 * screenshots looking north, east, south and west, slightly down (Saved/Screenshots).
 */
UCLASS()
class GEOSYNC50_API AGeoPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AGeoPlayerController();

	virtual void BeginPlay() override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(Exec)
	void GeoReady();

	UFUNCTION(Exec)
	void GeoStart();

	UFUNCTION(Exec)
	void GeoGo(const FString& Mgrs);

	UFUNCTION(Exec)
	void GeoWhere();

protected:
	UFUNCTION(Server, Reliable)
	void ServerSetReady(bool bReady);

	UFUNCTION(Server, Reliable)
	void ServerForceStart();

	UFUNCTION(Server, Reliable)
	void ServerMoveToMgrs(const FString& Mgrs);

	UFUNCTION(Client, Reliable)
	void ClientReport(const FString& Message);

private:
	void TickBot(float DeltaSeconds);

	bool bBot = false;
	bool bBotReadySent = false;
	FString BotGoMgrs;
	float BotShotDelay = -1.f;
	float BotPawnSeconds = 0.f;
	int32 BotShotsTaken = 0;
	float BotTurnIn = 0.f;
	FVector BotDirection = FVector::ForwardVector;
	FRandomStream BotRandom;
};
