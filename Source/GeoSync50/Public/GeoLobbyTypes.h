#pragma once

#include "CoreMinimal.h"
#include "GeoLobbyTypes.generated.h"

/** Why the server refused a start request. Sent to the client as this value; the client words it (localised). */
UENUM()
enum class EGeoLobbyRefusal : uint8
{
	None,
	/** The travel to the field has already begun. */
	AlreadyStarting,
	/** Only the host may start. */
	NotHost,
	/** The request reached a server that is not on the lobby map. */
	NotInLobby
};

namespace GeoLobbyText
{
	/** The sentence shown to the player for a refusal. */
	GEOSYNC50_API FText Describe(EGeoLobbyRefusal Refusal);
}
