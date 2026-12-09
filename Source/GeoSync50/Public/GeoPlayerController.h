#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "GeoLobbyScreen.h"
#include "GeoLobbyTypes.h"
#include "GeoPlayerController.generated.h"

class UGeoTestBot;

/**
 * The player's requests to the server (ready, start, GeoGo) and the console commands for them.
 *
 * On a client that renders, the lobby map shows the lobby screen (FGeoLobbyScreen / SGeoLobbyWidget): the
 * waiting list, Ready for everyone, Start for the host. It goes away by itself when the travel reaches the field.
 *
 * Console commands (local player):
 *   GeoReady            mark ready in the lobby (the lobby screen's Ready button toggles it)
 *   GeoStart            start the travel now; host only (the lobby screen's Start button)
 *   GeoGo <MGRS>        move your character to an MGRS reference on the ground
 *   GeoWhere            print your server-computed MGRS
 *
 * Test options on the command line (GeoPlayOptions) are played by UGeoTestBot, which exists only when one is
 * given. Started with -geobot, the client readies itself in the lobby and wanders on the world map:
 *   -geogo=<MGRS>         GeoGo once, 3 s after it has a character
 *   -geoshot=<seconds>    no wandering; four screenshots (N, E, S, W) that long after it has a character
 *   -geohoststart=<N>     if this bot is the host: press Start 5 s after N players are in the lobby
 *   -geostarttry          if this bot is not the host: press Start once (the server must refuse)
 *   -geolobbyshot=<N>     screenshot of the lobby screen (with UI) once N players are listed
 *   -geohostleave=<N>     if this bot is the host: quit the game 3 s after N players are in the lobby
 *   -geohostshot          screenshot of the lobby screen 1 s after this player becomes host by handover
 * Without -geobot:
 *   -geoopenareaeditor[=<s>] press "훈련지역 편집" 2 s (or <s>) after the lobby screen is up
 * (the times are the defaults of UGeoPlaySettings::Bot).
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

	/** Tell the server this player is (not) ready. */
	void SetReady(bool bReady);

	/** Lobby screen: flip this player's ready flag. */
	void ToggleReady();

	/** Lobby screen and GeoStart: ask the server to start; it accepts only from the host. */
	void RequestStart();

	/** Lobby screen "훈련지역 편집": leaves the lobby server for the local area editor level (the lobby address is remembered for the way back). */
	void OpenAreaEditor();

	/** What the server last answered to a lobby request (why a start was refused); empty when nothing. */
	const FText& GetLobbyMessage() const { return LobbyMessage; }

	const FGeoLobbyScreen& GetLobbyScreen() const { return LobbyScreen; }

protected:
	UFUNCTION(Server, Reliable)
	void ServerSetReady(bool bReady);

	UFUNCTION(Server, Reliable)
	void ServerRequestStart();

	UFUNCTION(Server, Reliable)
	void ServerMoveToMgrs(const FString& Mgrs);

	/** A diagnostic line for the player's console and log (GeoGo results). */
	UFUNCTION(Client, Reliable)
	void ClientReport(const FString& Message);

	/** The server refused the start request; the client words the reason. */
	UFUNCTION(Client, Reliable)
	void ClientStartRefused(EGeoLobbyRefusal Refusal);

private:
	FGeoLobbyScreen LobbyScreen;
	FText LobbyMessage;

	UPROPERTY(Transient)
	TObjectPtr<UGeoTestBot> TestBot;
};
