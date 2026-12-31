// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "ProjectGameplayAbility.h"
#include "Combat/Targeting/SkillAimTypes.h"
#include "GA_ActiveSkill.generated.h"

class AAimIndicator;
class UAbilityTask_AimSkill;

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

	/**
	 * 현재 액티브 스킬이 조준 중인지 확인한다.
	 * 동일 슬롯 재입력 및 조준 취소 처리에 사용한다.
	 */
	bool IsAiming() const;

	/**
	 * 현재 커서 위치를 기준으로 조준 확정을 요청한다.
	 * 최종 위치의 유효성 검사는 조준 Task가 담당한다.
	 */
	void ConfirmAim();

	/**
	 * 현재 조준을 취소한다.
	 * 스킬 비용과 쿨다운은 적용하지 않는다.
	 */
	void CancelAim();

	/**
	 * 현재 유효한 조준 결과를 조회한다.
	 * 향후 범위 표시 및 조준 UI에서 사용한다.
	 */
	bool TryGetAimPreview(FSkillAimResult& OutResult) const;

protected:
	/**
	 * 액티브 스킬의 실행을 시작한다.
	 * 조준 설정에 따라 즉시 시전 또는 조준 상태로 진입한다.
	 */
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override;

	/**
	 * 스킬 종료 시 조준 상태를 초기화한다.
	 * 활성 AbilityTask의 종료는 기존 GAS 기능에 맡긴다.
	 */
	virtual void EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled) override;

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

	/**
	 * 개별 스킬의 실행 준비 상태를 확인한다.
	 *
	 * 투사체 설정이나 필수 데이터가 누락된 경우
	 * 비용과 쿨다운이 적용되기 전에 발동을 차단한다.
	 */
	virtual bool CanExecuteSkill(const FSkillAimResult& AimResult) const;

	/**
	 * 비용 및 쿨다운 적용에 성공한 이후
	 * 개별 스킬의 실제 효과를 실행한다.
	 *
	 * 투사체 생성, 범위 공격 등의 처리는
	 * 각 액티브 스킬에서 재정의한다.
	 */
	virtual void ExecuteSkill(const FSkillAimResult& AimResult);

private:
	/**
	 * 현재 실행 중인 조준 Task.
	 * Task의 생명주기는 GAS가 관리한다.
	 */
	TWeakObjectPtr<UAbilityTask_AimSkill> AimTask;

	/**
	 * PlayerController가 소유하는 조준 표시 Actor.
	 *
	 * Ability는 표시 요청만 관리하므로 Actor의 수명을 소유하지 않는다.
	 */
	TWeakObjectPtr<AAimIndicator> AimIndicator;

	// 현재 Ability가 시작한 표시 요청의 고유 식별자.
	// 이전 스킬의 지연 이벤트가 다른 표시를 변경하지 못하게 한다.
	FGuid AimRequestId;

	// 현재 스킬의 조준 범위 표시를 시작한다.
	void BeginAimIndicator(const FGameplayAbilityActorInfo* ActorInfo, const FSkillAimValues& AimValues);

	// 현재 스킬이 시작한 표시 요청만 종료한다.
	void EndAimIndicator();

	// 범위 표시를 위해 마지막으로 계산된 조준 결과를 보관한다.
	FSkillAimResult CachedAimResult{};

	// 현재 보관 중인 조준 결과의 유효 여부.
	bool bHasValidAim = false;

	// 동일한 스킬 실행에서 중복 확정 및 중복 비용 적용을 방지한다.
	bool bResolvingSkill = false;

	// 유효한 조준 결과가 계산되었을 때 호출된다.
	void HandleAimUpdated(const FSkillAimResult& AimResult);

	// 조준 위치가 유효하지 않은 상태로 변경되었을 때 호출된다.
	void HandleAimInvalidated();

	// 최종 조준 위치가 확정되었을 때 호출된다.
	void HandleAimConfirmed(const FSkillAimResult& AimResult);

	// 조준 취소 또는 시전자 소실 시 호출된다.
	void HandleAimCancelled();

	// 즉시 시전과 조준 확정의 공통 스킬 실행 절차를 처리한다.
	void ResolveSkill(const FSkillAimResult& AimResult);

	// 현재 실행 중인 스킬을 종료한다.
	void FinishSkill(bool bWasCancelled);

	// 다음 스킬 실행을 위해 조준 상태를 초기화한다.
	void ResetAimState();
};
