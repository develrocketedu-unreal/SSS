#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "TimerManager.h"
#include "Templates/SubclassOf.h"
#include "GA_BasicFire.generated.h"

class UAbilitySystemComponent;
class UWorld;
class UGameplayEffect;
class UTargetingComponent;
class UProjectileSubsystem;
class UGrowthComponent;

struct FOnAttributeChangeData;
struct FProjectileSpawnParams;
struct FWeaponMods;

UCLASS(Abstract, Blueprintable)
class PROJECTYAKUZA_API UGA_BasicFire : public UGameplayAbility
{
	GENERATED_BODY()
	
public:
	UGA_BasicFire();
	
protected:
	// 실제 발사에 성공했을 때만 연출에 현재 공격 간격(초)을 전달한다.
	UFUNCTION(BlueprintImplementableEvent, Category = "Combat|Animation")
	void OnProjectileFired(float AttackInterval);

	virtual void ActivateAbility(
		const FGameplayAbilitySpecHandle Handle,
		const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo,
		const FGameplayEventData* TriggerEventData) override;
	
	virtual void EndAbility(
		const FGameplayAbilitySpecHandle Handle, 
		const FGameplayAbilityActorInfo* ActorInfo, 
		const FGameplayAbilityActivationInfo ActivationInfo, 
		bool bReplicateEndAbility, 
		bool bWasCancelled) override;
	
	UPROPERTY(EditDefaultsOnly, Category = "Projectile", meta = (ClampMin = "1.0"))
	float ProjectileSpeed = 1800.0f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Projectile", meta = (ClampMin = "0.01"))
	float ProjectileLifeTime = 2.0f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Projectile", meta = (ClampMin = "0.1"))
	float ProjectileCollisionRadius = 8.0f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Damage", meta = (ClampMin = "0.0"))
	float ProjectileDamage = 20.0f;
	
	UPROPERTY(EditDefaultsOnly, Category = "Targeting", meta = (ClampMin = "1.0", Units = "cm"))
	float TargetSearchRadius = 1500.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Targeting")
	bool bRequireClearShot = true;

	UPROPERTY(EditDefaultsOnly, Category = "Damage")
	TSubclassOf<UGameplayEffect> DamageEffectClass;
	
private:
	/**
	 * 무기 개조 수치를 적용한 기본 공격의 최종 탐색 반경을 계산한다.
	 *
	 * 기존 탐색 반경과 투사체 최대 이동 거리에
	 * 동일한 사거리 배율을 적용한다.
	 *
	 * 실제 투사체가 도달할 수 없는 적을 탐색하지 않도록
	 * 두 거리 중 더 작은 값을 사용한다.
	 *
	 * 계산 실패 시 기존 출력값을 유지한다.
	 */
	static bool TryCalculateSearchRadius(const FWeaponMods& WeaponMods, float BaseSearchRadius,
		float BaseTravelDistance, float& OutSearchRadius);

	/**
	 * 기본 투사체 데이터에 발사 주체의 무기 개조 수치를 적용한다.
	 *
	 * 성장 컴포넌트가 없거나 무기 개조 계산에 실패한 경우
	 * 기존 기본 공격 데이터를 사용하여 발사한다.
	 *
	 * @param ProjectileSubsystem 투사체 생성 및 관리를 담당하는 서브시스템
	 * @param Params 기본 공격의 투사체 발사 데이터
	 * @return 하나 이상의 투사체 생성 성공 여부
	 */
	static bool FireWithWeaponMods(UProjectileSubsystem* ProjectileSubsystem, const FProjectileSpawnParams& Params);

#if WITH_DEV_AUTOMATION_TESTS
	// 실제 기본 공격의 무기 개조 적용 및 발사 경로를
	// 자동화 테스트에서 직접 검증하기 위한 접근 권한이다.
	friend class FBasicFireDefaultTest;
	friend class FBasicFireMultiShotTest;
	friend class FBasicFireUpgradeTest;
	friend class FBasicFireFallbackTest;

	// 기본 공격의 탐색 반경 계산 및 실패 시 출력값 보존을 검증한다.
	friend class FBasicFireSearchRadiusTest;
	friend class FBasicFireSearchRadiusInvalidTest;

	// 실제 기본 공격 활성화 및 종료 과정에서
	// 탐색 거리, 타이머 및 델리게이트 생명주기를 검증한다.
	friend struct FBasicFireRangeTestContext;
#endif

	void FireAndScheduleNext();
	bool FireProjectile();
	bool CalculateAimDirection(FVector& OutPosition, FVector& OutDirection) const;
	float GetAttackInterval() const;
	void ScheduleNextAttack();
	void OnAttackSpeedChanged(const FOnAttributeChangeData& ChangeData);
	// 무기 개조 변경 시 현재 기본 공격의 탐색 반경을 다시 계산한다.
	void OnWeaponModsChanged();
	void StopAttackLoop();
	
	FTimerHandle AttackTimerHandle;
	FDelegateHandle AttackSpeedChangedHandle;
	
	// 기본 공격 종료 시 무기 개조 이벤트 등록을 해제하기 위한 핸들.
	FDelegateHandle WeaponModsChangedHandle;

	TWeakObjectPtr<UAbilitySystemComponent> BoundASC;
	TWeakObjectPtr<UWorld> AttackWorld;
	
	float ScheduledInterval = 0.0f;
	
	TWeakObjectPtr<UTargetingComponent> BoundTargeting;
	// 이벤트를 등록한 성장 컴포넌트를 약한 참조로 보관한다.
	// 기본 공격 종료 시 동일한 객체에서 델리게이트를 해제한다.
	TWeakObjectPtr<UGrowthComponent> BoundGrowth;
};
