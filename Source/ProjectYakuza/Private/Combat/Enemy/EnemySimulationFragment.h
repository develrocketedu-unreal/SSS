#pragma once

#include "CoreMinimal.h"
#include "Combat/Enemy/EnemyRank.h"
#include "Mass/EntityElementTypes.h"
#include "EnemySimulationFragment.generated.h"

class ANavigationData;

enum class EEnemyActionState : uint8
{
	Chase,
	Windup,
	Recovery
};

// 일반 적의 위치·체력·이동 상태 원본이다. 표시용 메시에서 게임 상태를 역산하지 않는다.
USTRUCT()
struct FEnemySimulationFragment : public FMassFragment
{
	GENERATED_BODY()

	FTransform Transform;
	FVector Velocity = FVector::ZeroVector;
	FVector Waypoint = FVector::ZeroVector;
	float Repath = 0;
	float Health = 0;
	float MaxHealth = 0;
	float AttackPower = 0;
	EEnemyRank EnemyRank = EEnemyRank::Normal;
	bool bCanAttack = false;
	float AttackRange = 0.f;
	float AttackInterval = 1.f;
	float RemainingAttackCooldown = 0.f;
	EEnemyActionState Action = EEnemyActionState::Chase;
	float AttackElapsed = 0.f;
	float AttackDuration = 0.f;
	float HitTime = 0.f;
	float AttackFacingCos = -1.f;

	bool IsAttacking() const { return Action != EEnemyActionState::Chase; }
	float Speed = 0;
	float AcceptanceRadius = 0;
	float Radius = 0;
	float HalfHeight = 0;
	int32 XP = 0;
	TWeakObjectPtr<UClass> OrbClass;
	TWeakObjectPtr<const ANavigationData> Nav;
};
