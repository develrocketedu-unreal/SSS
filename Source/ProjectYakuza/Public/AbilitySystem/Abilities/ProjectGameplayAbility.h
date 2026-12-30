#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
#include "ScalableFloat.h"
#include "ProjectGameplayAbility.generated.h"

/** 공통 쿨다운 효과를 사용하는 스킬. 시간과 태그는 각 Ability 기본값에서 지정한다. */
UCLASS(Abstract, Blueprintable)
class PROJECTYAKUZA_API UProjectGameplayAbility : public UGameplayAbility
{
	GENERATED_BODY()

public:
	virtual const FGameplayTagContainer* GetCooldownTags() const override;
	virtual bool CheckCooldown(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayTagContainer* OptionalRelevantTags = nullptr) const override;

protected:
	virtual void ApplyCooldown(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FGameplayAbilityActivationInfo ActivationInfo) const override;

	/** 스킬 레벨에 따른 재사용 대기 시간(초). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooldowns")
	FScalableFloat CooldownDuration;

	/** 각 스킬의 전용 태그. 다른 스킬과 같은 태그를 지정하면 대기 시간을 공유한다. */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category="Cooldowns", meta=(Categories="Cooldown"))
	FGameplayTagContainer CooldownTags;
};
