#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "TimerManager.h"
#include "GA_BasicFire.generated.h"

class UAbilitySystemComponent;
class UWorld;

struct FOnAttributeChangeData;

UCLASS(Abstract, Blueprintable)
class PROJECTYAKUZA_API UGA_BasicFire : public UGameplayAbility
{
	GENERATED_BODY()
	
public:
	UGA_BasicFire();
	
protected:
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
};
