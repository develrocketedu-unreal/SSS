#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/GA_ActiveSkill.h"
#include "ScalableFloat.h"
#include "Templates/SubclassOf.h"
#include "GA_FireRound.generated.h"

class UGameplayEffect;
class UProjectileSubsystem;

struct FProjectileSpawnParams;

/**
 * 화염탄 액티브 스킬.
 *
 * 시전자를 중심으로 지정한 부채꼴 방향에
 * 여러 개의 화염탄을 동시에 발사한다.
 *
 * 조준, 취소, 비용 및 쿨다운 처리는
 * 기존 UGA_ActiveSkill의 시전 절차를 재사용한다.
 */
UCLASS(Abstract, Blueprintable)
class PROJECTYAKUZA_API UGA_FireRound : public UGA_ActiveSkill
{
	GENERATED_BODY()

public:
	UGA_FireRound();

protected:
	/**
	 * 비용과 쿨다운을 적용하기 전에
	 * 실제 투사체를 발사할 수 있는지 검사한다.
	 */
	virtual bool CanExecuteSkill(const FSkillAimResult& AimResult) const override;

	/**
	 * GAS 커밋에 성공한 이후
	 * 확정된 조준 방향으로 화염탄을 발사한다.
	 */
	virtual void ExecuteSkill(const FSkillAimResult& AimResult) override;

	// 한 번의 시전으로 발사하는 전체 탄환 수.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "FireRound|Projectile", meta = (ClampMin = "1", ClampMax = "64"))
	int32 ProjectileCount = 5;

	// 투사체의 초당 이동 거리(cm/s).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "FireRound|Projectile", meta = (ClampMin = "1.0"))
	float ProjectileSpeed = 1600.0f;

	// 투사체 충돌 판정에 사용하는 구체 반경(cm).
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "FireRound|Projectile", meta = (ClampMin = "0.1"))
	float ProjectileCollisionRadius = 8.0f;

	// 탄환 한 발의 피해량.
	// 향후 CurveTable을 연결하여 강화 단계별로 조정한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "FireRound|Damage")
	FScalableFloat DamagePerRound = FScalableFloat(20.0f);

	// 기존 투사체의 GAS 피해 GameplayEffect를 재사용한다.
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "FireRound|Damage")
	TSubclassOf<UGameplayEffect> DamageEffectClass;

private:
	/**
	 * 현재 조준 결과와 강화 단계를 바탕으로
	 * 발사에 필요한 공통 데이터를 구성한다.
	 *
	 * 실제 투사체 생성은 수행하지 않는다.
	 * 준비에 실패하면 nullptr을 반환한다.
	 */
	UProjectileSubsystem* TryPrepareShot(const FSkillAimResult& AimResult, FProjectileSpawnParams& OutParams) const;
};
