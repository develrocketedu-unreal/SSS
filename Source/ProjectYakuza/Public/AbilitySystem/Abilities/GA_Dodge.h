#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/ProjectGameplayAbility.h"
#include "Character/DodgeTrailComponent.h"
#include "GA_Dodge.generated.h"

/** 지상에서 커서 방향으로 짧게 이동한다. 조준과 사격은 독립적으로 계속된다. */
UCLASS()
class PROJECTYAKUZA_API UGA_Dodge : public UProjectGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_Dodge();

protected:
	virtual void ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;
	virtual void EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

private:
	UPROPERTY(EditDefaultsOnly, Category="Dodge", meta=(ClampMin="0.01", Units="cm"))
	float Distance = 300.f;

	UPROPERTY(EditDefaultsOnly, Category="Dodge", meta=(ClampMin="0.01", Units="s"))
	float Duration = 0.2f;

	UPROPERTY(EditDefaultsOnly, Category="Dodge")
	FDodgeTrailSettings Afterimages;

	TWeakObjectPtr<UDodgeTrailComponent> ActiveTrail;
	bool bAddedPassMask = false;

	UFUNCTION()
	void FinishDodge();
};
