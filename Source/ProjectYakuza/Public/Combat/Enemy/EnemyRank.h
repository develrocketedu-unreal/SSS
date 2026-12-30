#pragma once

#include "CoreMinimal.h"
#include "EnemyRank.generated.h"

UENUM(BlueprintType)
enum class EEnemyRank : uint8
{
	Normal,
	Elite,
	MiniBoss,
	Boss
};

namespace EnemyCollision
{
	// 프로젝트의 이동 쿼리 마스크 bit 0은 회피 가능한 적 캡슐에만 사용한다.
	inline constexpr uint8 DodgePassMask = 1u << 0;

	constexpr bool CanDodgeThrough(EEnemyRank Rank)
	{
		return Rank == EEnemyRank::Normal;
	}
}
