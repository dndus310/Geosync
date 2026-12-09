#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GeoPlayerController.generated.h"

class SGeoLobbyWidget;
class SWidget;

/**
 * Lobby screen and requests, MGRS commands, and the test bot.
 *
 * On a client that renders, the lobby map shows the lobby screen (SGeoLobbyWidget): the waiting list,
 * Ready for everyone, Start for the host. It goes away by itself when the travel reaches the field.
 *
 * Console commands (local player):
 *   GeoReady            mark ready in the lobby (the lobby screen's Ready button toggles it)
 *   GeoStart            start the travel now; host only (the lobby screen's Start button)
 *   GeoGo <MGRS>        move your character to an MGRS reference on the ground
 *   GeoWhere            print your server-computed MGRS
 *
 * Started with -geobot, the client readies itself in the lobby and wanders on the world map.
 * Test options for a bot:
 *   -geogo=<MGRS>         GeoGo once, 3 s after it has a character
 *   -geoshot=<seconds>    no wandering; four screenshots (N, E, S, W) that long after it has a character
 *   -geohoststart=<N>     if this bot is the host: press Start 5 s after N players are in the lobby
 *   -geostarttry          if this bot is not the host: press Start once (the server must refuse)
 *   -geolobbyshot=<N>     screenshot of the lobby screen (with UI) once N players are listed
 *   -geohostleave=<N>     if this bot is the host: quit the game 3 s after N players are in the lobby
 *   -geoopenareaeditor[=<s>] press "훈련지역 편집" 2 s (or <s>) after the lobby screen is up
 *   -geohostshot          screenshot of the lobby screen 1 s after this player becomes host by handover
 */
UCLASS()
class GEOSYNC50_API AGeoPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	AGeoPlayerController();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;

	UFUNCTION(Exec)
	void GeoReady();

	UFUNCTION(Exec)
	void GeoStart();

	UFUNCTION(Exec)
	void GeoGo(const FString& Mgrs);

	UFUNCTION(Exec)
	void GeoWhere();

	/** Lobby screen: flip this player's ready flag. */
	void ToggleReady();

	/** Lobby screen and GeoStart: ask the server to start; it accepts only from the host. */
	void RequestStart();

	/** Lobby screen "훈련지역 편집": leaves the lobby server for the local area editor level (remembers the lobby address). */
	void OpenAreaEditor();

	/** Last message from the server about a lobby request (e.g. why a start was refused). */
	const FString& GetLobbyMessage() const { return LobbyMessage; }

protected:
	UFUNCTION(Server, Reliable)
	void ServerSetReady(bool bReady);

	UFUNCTION(Server, Reliable)
	void ServerRequestStart();

	UFUNCTION(Server, Reliable)
	void ServerMoveToMgrs(const FString& Mgrs);

	UFUNCTION(Client, Reliable)
	void ClientReport(const FString& Message);

	UFUNCTION(Client, Reliable)
	void ClientLobbyMessage(const FString& Message);

private:
	void UpdateLobbyScreen();
	void ShowLobbyScreen();
	void HideLobbyScreen();
	void TickBot(float DeltaSeconds);
	void TickBotLobby(float DeltaSeconds);

	TSharedPtr<SGeoLobbyWidget> LobbyWidget;
	TSharedPtr<SWidget> LobbyViewportContent;
	FString LobbyMessage;
	float AreaEditorOptionWait = 0.f;

	bool bBot = false;
	bool bBotReadySent = false;
	FString BotGoMgrs;
	float BotShotDelay = -1.f;
	float BotPawnSeconds = 0.f;
	int32 BotShotsTaken = 0;
	float BotTurnIn = 0.f;
	FVector BotDirection = FVector::ForwardVector;
	FRandomStream BotRandom;
	int32 BotHostStartAt = 0;
	float BotHostStartWait = -1.f;
	bool bBotStartTry = false;
	bool bBotStartSent = false;
	int32 BotLobbyShotAt = 0;
	float BotLobbyShotWait = -1.f;
	bool bBotLobbyShotTaken = false;
	int32 BotHostLeaveAt = 0;
	float BotHostLeaveWait = -1.f;
	bool bBotHostShot = false;
	bool bBotSawGuest = false;
	float BotHostShotWait = -1.f;
	bool bBotHostShotTaken = false;
};
