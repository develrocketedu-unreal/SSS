#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"
#include "Combat/Enemy/EnemyTarget.h"

class AActor;
class UGameplayEffect;

/**
 * 투사체 발사 요청에 필요한 초기 데이터.
 */
struct FProjectileSpawnParams
{
	AActor* SourceActor = nullptr;

	FVector Position = FVector::ZeroVector;
	FVector Direction = FVector::ZeroVector;

	float Speed = 0.0f;
	float LifeTime = 0.0f;
	float CollisionRadius = 0.0f;
	
	float Damage = 0.0f;
	
	TSubclassOf<UGameplayEffect> DamageEffectClass;

	// 최초 피격 이후 추가로 관통할 수 있는 적의 수.
	// 기본값이 0이면 기존처럼 첫 번째 피격에서 소멸한다.
	int32 PierceCount = 0;
};

/**
 * 활성 투사체의 런타임 상태.
 */
struct FProjectileData
{
	FVector Position = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;

	float RemainingLifeTime = 0.0f;
	float CollisionRadius = 0.0f;
	
	float Damage = 0.0f;

	TWeakObjectPtr<AActor> SourceActor;
	
	TWeakObjectPtr<UClass> DamageEffectClass;

	// 현재 투사체에 남아 있는 관통 횟수.
	// 유효한 대상을 관통할 때마다 1씩 감소한다.
	int32 RemainingPierceCount = 0;

	/**
	 * 해당 탄환이 이전에 관통한 대상인지 확인한다.
	 *
	 * 동일 탄환이 여러 프레임에 걸쳐 적과 겹치더라도
	 * 같은 대상에게 반복해서 피해를 적용하지 않도록 한다.
	 */
	bool HasHitTarget(const FEnemyTarget& Target) const
	{
		return HitTargets.Contains(Target);
	}

	/**
	 * 해당 탄환에 이전 관통 이력이 존재하는지 확인한다.
	 *
	 * 잔여 관통 횟수가 0이 되더라도 이전에 관통한 대상과
	 * 계속 겹쳐 있을 수 있으므로 피격 이력을 유지해야 한다.
	 */
	bool HasHitHistory() const
	{
		return !HitTargets.IsEmpty();
	}

	/**
	 * 유효한 대상에 대한 관통을 기록하고
	 * 잔여 관통 횟수를 1회 소비한다.
	 *
	 * 호출 전 충돌 처리 단계에서 실제 대상의 생존 여부와
	 * 피해 적용 조건을 확인해야 한다.
	 *
	 * 성공 시 피격 이력 추가와 관통 횟수 차감을 함께 수행한다.
	 * 실패 시 기존 상태를 변경하지 않는다.
	 *
	 * @return 관통이 정상적으로 기록되었으면 true.
	 */
	bool TryRecordPierce(const FEnemyTarget& Target)
	{
		// 잔여 관통 횟수가 없으면 이력을 추가하지 않는다.
		if (RemainingPierceCount <= 0)
		{
			return false;
		}

		// 유효한 식별 정보가 없는 대상은 기록하지 않는다.
		if (!Target.IsSet())
		{
			return false;
		}

		// 동일 탄환이 같은 대상을 반복해서 관통하거나
		// 관통 횟수를 중복으로 소비하는 것을 방지한다.
		if (HasHitTarget(Target))
		{
			return false;
		}

		// 실제 관통이 발생한 경우에만 대상을 저장한다.
		HitTargets.Add(Target);

		// 기록에 성공한 경우에만 관통 횟수를 소비한다.
		--RemainingPierceCount;

		return true;
	}

private:

	// 해당 탄환이 이미 관통한 대상의 이력.
	// 다른 탄환의 피격 이력과 공유하지 않는다.
	//
	// GAS 적은 약한 액터 참조로 식별하고,
	// Mass 적은 월드와 엔티티 핸들로 식별한다.
	//
	// 일반 탄환에서는 원소 저장 공간을 할당하지 않도록
	// 실제 관통이 발생했을 때만 대상을 추가한다.
	TArray<FEnemyTarget> HitTargets;
};