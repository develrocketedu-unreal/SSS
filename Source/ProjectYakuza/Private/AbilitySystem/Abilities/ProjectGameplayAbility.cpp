#include "AbilitySystem/Abilities/ProjectGameplayAbility.h"

#include "AbilitySystem/ProjectGameplayTags.h"
#include "GameplayEffect.h"
#include "NativeGameplayTags.h"
#include "ProjectYakuza.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(CooldownRoot, "Cooldown");

const FGameplayTagContainer* UProjectGameplayAbility::GetCooldownTags() const
{
	// UE 5.9의 GE 검증용 상위 태그는 제외해야 다른 스킬의 쿨다운이 발동을 막지 않는다.
	return &CooldownTags;
}

bool UProjectGameplayAbility::CheckCooldown(FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, FGameplayTagContainer* OptionalRelevantTags) const
{
	if (!ActorInfo || !Super::CheckCooldown(Handle, ActorInfo, OptionalRelevantTags))
	{
		return false;
	}

	const UGameplayEffect* Effect = GetCooldownGameplayEffect();
	const float Seconds = CooldownDuration.GetValueAtLevel(GetAbilityLevel(Handle, ActorInfo));
	if (!Effect && CooldownTags.IsEmpty() && Seconds == 0.f)
	{
		return true;
	}

	if (!Effect || CooldownTags.IsEmpty() || CooldownTags.HasTagExact(CooldownRoot)
		|| !FMath::IsFinite(Seconds) || Seconds <= 0.f
		|| Effect->DurationPolicy != EGameplayEffectDurationType::HasDuration
		|| Effect->DurationMagnitude.GetMagnitudeCalculationType() != EGameplayEffectMagnitudeCalculation::SetByCaller
		|| Effect->DurationMagnitude.GetSetByCallerFloat().DataTag != ProjectGameplayTags::Data_Cooldown
		|| Effect->GetStackingType() != EGameplayEffectStackingType::None
		|| Effect->GetGrantedTags().Num() != 1 || !Effect->GetGrantedTags().HasTagExact(CooldownRoot))
	{
		UE_LOG(LogProjectYakuza, Error, TEXT("%s: expected skill-specific Cooldown tags, positive duration and a non-stacking Data.Cooldown effect granting only Cooldown."), *GetName());
		return false;
	}
	return true;
}

void UProjectGameplayAbility::ApplyCooldown(FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, FGameplayAbilityActivationInfo ActivationInfo) const
{
	if (!CooldownGameplayEffectClass)
	{
		return;
	}

	const int32 Level = GetAbilityLevel(Handle, ActorInfo);
	const FGameplayEffectSpecHandle Spec = MakeOutgoingGameplayEffectSpec(
		Handle, ActorInfo, ActivationInfo, CooldownGameplayEffectClass, Level);
	if (!Spec.IsValid())
	{
		UE_LOG(LogProjectYakuza, Error, TEXT("%s: could not create cooldown spec."), *GetName());
		return;
	}

	// 공용 GE 원본은 그대로 두고 이번 발동에만 시간과 소유 태그를 설정한다.
	Spec.Data->SetSetByCallerMagnitude(ProjectGameplayTags::Data_Cooldown, CooldownDuration.GetValueAtLevel(Level));
	Spec.Data->DynamicGrantedTags.AppendTags(CooldownTags);
	ApplyGameplayEffectSpecToOwner(Handle, ActorInfo, ActivationInfo, Spec);
}
