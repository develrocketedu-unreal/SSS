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

struct FOnAttributeChangeData;
struct FProjectileSpawnParams;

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
#endif

	void FireAndScheduleNext();
	bool FireProjectile();
	bool CalculateAimDirection(FVector& OutPosition, FVector& OutDirection) const;
	float GetAttackInterval() const;
	void ScheduleNextAttack();
	void OnAttackSpeedChanged(const FOnAttributeChangeData& ChangeData);
	void StopAttackLoop();
	
	FTimerHandle AttackTimerHandle;
	FDelegateHandle AttackSpeedChangedHandle;
	
	TWeakObjectPtr<UAbilitySystemComponent> BoundASC;
	TWeakObjectPtr<UWorld> AttackWorld;
	
	float ScheduledInterval = 0.0f;
	
	TWeakObjectPtr<UTargetingComponent> BoundTargeting;
};
