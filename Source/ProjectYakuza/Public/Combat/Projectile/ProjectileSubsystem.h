#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Combat/Projectile/ProjectileTypes.h"
#include "ProjectileSubsystem.generated.h"

struct FHitResult;

// Private 충돌 구현 헤더를 Public 헤더에 포함하지 않도록
// 참조 및 포인터로 사용할 타입만 전방 선언한다.
class UMassEnemySubsystem;

namespace ProjectileCollision
{
	struct FWorldHits;
	struct FOrderedHit;
}

UCLASS()
class PROJECTYAKUZA_API UProjectileSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;

	virtual TStatId GetStatId() const override;

	bool SpawnProjectile(const FProjectileSpawnParams& Params);

	int32 GetActiveProjectileCount() const { return ActiveProjectiles.Num(); }

protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
	// 실제 피격 콜백 중 투사체 배열의 용량 및 주소 변경을
	// 검증하기 위해 통합 자동화 테스트에만 접근을 허용한다.
	friend class FProjectilePierceIntegrationTest;
#endif

	/**
	 * 기존 GAS 피해 GameplayEffect를 대상에게 적용한다.
	 *
	 * Instant GameplayEffect를 포함하여
	 * 실제 효과의 적용 또는 실행 성공 여부를 반환한다.
	 */
	bool ApplyProjectileDamage(const FProjectileData& Projectile, const FHitResult& HitResult);

	/**
	 * 통합 충돌 후보에 대해 실제 피해를 적용한다.
	 *
	 * 충돌 탐색 이후 대상이 사망하거나 제거됐을 수 있으므로
	 * 피해 적용 직전에 대상의 유효성을 다시 확인한다.
	 *
	 * @return 실제 피해 처리 성공 여부
	 */
	bool TryApplyPiercingDamage(const FProjectileData& Projectile, const ProjectileCollision::FOrderedHit& Hit,
		const ProjectileCollision::FWorldHits& WorldHits, UMassEnemySubsystem* Mass);

	/**
	 * 하나의 유효한 피격 이후 탄환의 관통 상태를 갱신한다.
	 *
	 * 남은 관통 횟수가 있으면 피격 이력을 기록하고
	 * 다음 대상으로 진행할 수 있도록 처리한다.
	 *
	 * @return 추가 충돌 탐색 및 이동을 계속할 수 있는지 여부
	 */
	bool TryContinuePierce(FProjectileData& Projectile, const FEnemyTarget& Target) const;

	TArray<FProjectileData> ActiveProjectiles;

	// 피해 적용 및 후속 효과 처리 중 동일한 투사체 Tick이
	// 중첩 실행되어 배열 상태가 변경되는 상황을 방지한다.
	bool bProcessingProjectiles = false;
};