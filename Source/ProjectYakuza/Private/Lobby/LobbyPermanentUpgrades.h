#pragma once

#include "CoreTypes.h"

class APawn;

namespace LobbyPermanentUpgrades
{
	enum class EApplyResult : uint8
	{
		Applied,
		NoUpgrades,
		NoAuthority,
		PlayerNotReady,
		DataUnavailable
	};

	// 기본 능력치 초기화가 끝난 권한 있는 플레이어에게 시작 시 한 번 호출한다.
	EApplyResult ApplyToPlayer(APawn& Player);
}
