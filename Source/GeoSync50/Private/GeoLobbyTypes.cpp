#include "GeoLobbyTypes.h"

#define LOCTEXT_NAMESPACE "GeoLobby"

FText GeoLobbyText::Describe(EGeoLobbyRefusal Refusal)
{
	switch (Refusal)
	{
	case EGeoLobbyRefusal::AlreadyStarting: return LOCTEXT("RefusedStarting", "이미 필드로 이동하는 중입니다.");
	case EGeoLobbyRefusal::NotHost: return LOCTEXT("RefusedNotHost", "방장만 시작할 수 있습니다.");
	case EGeoLobbyRefusal::NotInLobby: return LOCTEXT("RefusedNotInLobby", "시작은 대기실에서만 할 수 있습니다.");
	default: return FText::GetEmpty();
	}
}

#undef LOCTEXT_NAMESPACE
