// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ProjectGameplayAbility.h"
#include "Combat/Targeting/SkillAimTypes.h"
#include "GA_ActiveSkill.generated.h"

/**
 * 액티브 증강으로 획득하는 스킬의 공통 부모 클래스.
 *
 * 기존 프로젝트의 GAS 쿨다운 처리 구조를 재사용한다.
 *
 * 스킬의 조준 설정 및 공통 시전 절차를 관리하고,
 * 실제 공격 및 효과 적용은 개별 스킬에서 구현한다.
 */

// 개별 액티브 스킬에서 상속하여 사용하는 공통 부모 클래스
UCLASS(Abstract, Blueprintable)
class PROJECTYAKUZA_API UGA_ActiveSkill : public UProjectGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_ActiveSkill();

protected:
	/**
	 * 스킬별 조준 범위 설정.
	 *
	 * 범위 형태, 기준 위치, 사거리, 반경 및 확산각을 관리한다.
	 * 강화 단계별 수치는 기존 CurveTable을 사용할 수 있다.
	 *
	 * 조준이 필요하지 않은 즉시 시전 스킬은
	 * Shape을 None으로 설정한다.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Skill|Aim")
	FSkillAimConfig AimConfig;

	/**
	 * 현재 스킬이 조준 범위 계산을 사용하는지 확인한다.
	 *
	 * None으로 설정된 즉시 시전 스킬은
	 * 조준 수치 평가를 생략할 수 있다.
	 */
	bool UsesAim() const;

	/**
	 * 현재 GameplayAbility의 강화 단계를 기준으로
	 * 실제 조준 범위 수치를 계산한다.
	 *
	 * 기존 AbilitySpec의 Level을 사용하므로
	 * GrowthComponent에서 강화 단계를 다시 조회하지 않는다.
	 *
	 * 조준 설정이 없거나 평가에 실패하면
	 * 기존 출력 결과를 유지한다.
	 */
	bool TryEvaluateAimValues(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo, FSkillAimValues& OutValues) const;
};
