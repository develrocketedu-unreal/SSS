// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Abilities/Tasks/AbilityTask.h"
#include "Combat/Targeting/SkillAimTypes.h"
#include "AbilityTask_AimSkill.generated.h"

/**
 * 현재 조준 결과가 갱신되었을 때 전달한다.
 * 조준 범위 표시 및 목표 위치 갱신에 사용한다.
 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnSkillAimUpdated, const FSkillAimResult&);

/**
 * 유효한 조준 결과가 확정되었을 때 전달한다.
 * 실제 스킬 발동은 GameplayAbility에서 처리한다.
 */
DECLARE_MULTICAST_DELEGATE_OneParam(FOnSkillAimConfirmed, const FSkillAimResult&);

/**
 * 현재 커서 위치에서 유효한 조준 결과를
 * 계산할 수 없을 때 전달한다.
 */
DECLARE_MULTICAST_DELEGATE(FOnSkillAimInvalidated);

/**
 * 조준이 취소되었을 때 전달한다.
 */
DECLARE_MULTICAST_DELEGATE(FOnSkillAimCancelled);

/**
 * 액티브 스킬의 실시간 조준을 처리하는 AbilityTask.
 *
 * 조준이 유지되는 동안에만 마우스 위치를 조회하고,
 * 기존 SkillAim 계산 함수를 통해 조준 결과를 갱신한다.
 *
 * 실제 스킬 실행, 피해 적용 및 쿨다운 처리는
 * 이 Task를 생성한 GameplayAbility에서 담당한다.
 */
UCLASS()
class PROJECTYAKUZA_API UAbilityTask_AimSkill : public UAbilityTask
{
	GENERATED_BODY()

public:
	UAbilityTask_AimSkill(const FObjectInitializer& ObjectInitializer);

	/**
	 * 실시간 조준 Task를 생성한다.
	 *
	 * 강화 단계별 조준 수치는 생성 시 한 번 전달받아
	 * 조준이 종료될 때까지 재사용한다.
	 */
	static UAbilityTask_AimSkill* CreateAimTask(UGameplayAbility* OwningAbility, const FSkillAimValues& InAimValues);

	// 유효한 조준 결과가 갱신될 때 발생한다.
	FOnSkillAimUpdated OnAimUpdated;

	// 유효한 조준 결과가 확정될 때 발생한다.
	FOnSkillAimConfirmed OnAimConfirmed;

	// 조준 결과가 무효 상태로 변경될 때 발생한다.
	FOnSkillAimInvalidated OnAimInvalidated;

	// 조준이 취소될 때 발생한다.
	FOnSkillAimCancelled OnAimCancelled;


	// Task 활성화 직후 최초 조준 결과를 계산한다.
	virtual void Activate() override;

	// 조준 상태가 유지되는 동안 매 프레임 최신 조준 결과를 계산한다.
	virtual void TickTask(float DeltaTime) override;

	// 외부 입력으로 조준 확정을 요청한다. bEndTask가 false이면 확정 결과를 전달한 뒤 조준 Task를 유지할 수 있다.
	virtual void ExternalConfirm(bool bEndTask) override;

	// 외부 입력으로 조준을 취소한다.
	virtual void ExternalCancel() override;

protected:
	/**
	 * Task 종료 시 등록된 이벤트를 정리한다.
	 *
	 * GameplayAbility 자체가 종료된 경우에도 호출된다.
	 */
	virtual void OnDestroy(bool bInOwnerFinished) override;

private:
	/**
	 * 현재 조준 계산의 처리 결과.
	 *
	 * 일시적인 커서 문제와 조준을 계속할 수 없는
	 * 소유자 문제를 구분한다.
	 */
	enum class EAimUpdateResult : uint8
	{
		Valid,
		Invalid,
		OwnerLost
	};

	/**
	 * 현재 시전자 및 마우스 위치를 기준으로
	 * 조준 결과를 계산한다.
	 */
	EAimUpdateResult CalculateAim(FSkillAimResult& OutResult) const;

	/**
	 * 조준 결과를 갱신하고 상태에 맞는 이벤트를 전달한다.
	 */
	void UpdateAim();

	// 생성 시 전달받은 강화 단계별 최종 조준 수치
	FSkillAimValues AimValues;

	// 직전 조준 결과가 유효했는지 기록한다.
	bool bHadValidAim = false;

	// 최초 무효 상태도 한 번 전달하기 위해 사용한다.
	bool bHasEvaluatedAim = false;

	// 확정 및 취소 이벤트 처리 중 중복 호출을 방지한다.
	bool bProcessingInput = false;

};
