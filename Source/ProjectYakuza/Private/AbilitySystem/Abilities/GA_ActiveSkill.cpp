// Fill out your copyright notice in the Description page of Project Settings.


#include "AbilitySystem/Abilities/GA_ActiveSkill.h"

#include "AbilitySystem/ProjectGameplayTags.h"
#include "Combat/Targeting/SkillAim.h"
#include "AbilitySystemComponent.h"

UGA_ActiveSkill::UGA_ActiveSkill()
{
	// ASC마다 독립적인 Ability 인스턴스를 유지한다.
	// 조준 진행 상태 및 AbilityTask를 스킬별로 관리하기 위함이다.
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;

	// 기존 GA_Dodge와 동일하게 로컬 플레이어의
	// 마우스 입력을 사용하는 실행 정책을 적용한다.
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;

	// 조준 중 동일 Ability를 다시 활성화하여
	// 기존 조준 상태가 초기화되는 것을 방지한다.
	bRetriggerInstancedAbility = false;

	// 기존 프로젝트의 상태 태그를 재사용한다.
	// 사망 및 기절 상태에서는 신규 스킬 발동을 차단한다.
	ActivationBlockedTags.AddTag(ProjectGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ProjectGameplayTags::State_Stunned);
}

bool UGA_ActiveSkill::UsesAim() const
{
	// 조준 형태가 지정된 스킬만 범위 계산을 수행한다.
	return AimConfig.Shape != ESkillAimShape::None;
}

bool UGA_ActiveSkill::TryEvaluateAimValues(FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, FSkillAimValues& OutValues) const
{
	// 조준이 필요하지 않은 스킬은 계산을 생략한다.
	if (!UsesAim())
	{
		return false;
	}

	// 유효하지 않은 핸들과 ActorInfo 접근을 차단한다.
	if (!Handle.IsValid() || !ActorInfo)
	{
		return false;
	}

	// 현재 Ability가 등록된 ASC를 조회한다.
	UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get();

	if (!IsValid(ASC))
	{
		return false;
	}

	// 핸들에 대응하는 실제 AbilitySpec을 조회한다.
	// 제거된 Ability는 유효한 핸들 값이 남아 있을 수 있다.
	const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handle);

	// 존재하지 않거나 제거 예정인 Ability는 사용하지 않는다.
	if (!Spec || !IsValid(Spec->Ability) || Spec->PendingRemove || Spec->RemoveAfterActivation)
	{
		return false;
	}

	// 다른 스킬의 핸들을 전달하여 해당 스킬의
	// 강화 단계가 잘못 적용되는 것을 방지한다.
	if (Spec->GetPrimaryInstance() != this)
	{
		return false;
	}

	// 이미 조회한 AbilitySpec의 강화 단계를 재사용한다.
	// GetAbilityLevel을 다시 호출하여 중복 조회하지 않는다.
	const int32 Rank = Spec->Level;

	if (Rank < 1)
	{
		return false;
	}

	// 기존 조준 수학 모듈에서 CurveTable 평가와
	// 범위 유효성 검사 및 실패 시 결과 보존을 처리한다.
	return SkillAim::TryEvaluate(AimConfig, Rank, OutValues);
}