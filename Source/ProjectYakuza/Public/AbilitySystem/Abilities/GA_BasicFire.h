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

struct FOnAttributeChangeData;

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
