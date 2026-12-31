#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/GA_ActiveSkill.h"
#include "GA_ActiveSkillTest.generated.h"

/**
 * 액티브 증강 발동 검증 전용 GameplayAbility.
 *
 * 실제 전투 캐릭터, 투사체, 타겟팅 및 VFX에 의존하지 않고
 * GAS를 통한 실제 발동 여부와 강화 단계를 검증한다.
 *
 * 게임 콘텐츠에는 사용하지 않는다.
 */
UCLASS(Transient, NotBlueprintable)
class UGA_ActiveSkillTest : public UGA_ActiveSkill
{
	GENERATED_BODY()

public:
	UGA_ActiveSkillTest()
	{
		// 실제 액티브 스킬의 인스턴스 정책과
		// 상태 태그 설정은 공통 부모 클래스에서 상속한다.

		// 테스트 환경에는 로컬 플레이어 컨트롤러가 없으므로
		// Authority Actor에서도 실행할 수 있도록 변경한다.
		NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	}

	/**
	 * 테스트 인스턴스의 조준 설정을 변경한다.
	 *
	 * 실제 게임의 Ability 기본값 및 에셋에는 영향을 주지 않는다.
	 */
	void SetTestAimConfig(const FSkillAimConfig& Config)
	{
		AimConfig = Config;
	}

	/**
	 * 공통 부모 클래스의 조준 사용 여부를 검증한다.
	 */
	bool TestUsesAim() const
	{
		return UsesAim();
	}

	/**
	 * 실제 공통 부모 클래스의 조준 평가 함수를 호출한다.
	 *
	 * 테스트 코드에서 별도의 수치 계산을 구현하지 않는다.
	 */
	bool EvaluateTestAim(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		FSkillAimValues& OutValues) const
	{
		return TryEvaluateAimValues(Handle, ActorInfo, OutValues);
	}

	/**
	 * 조준 Task의 생명주기를 검증할 때만
	 * Ability를 즉시 종료하지 않고 유지한다.
	 *
	 * 기존 발동 테스트의 동작은 그대로 유지한다.
	 */
	bool bKeepActiveForTaskTest = false;

	/**
	 * GA와 조준 Task의 통합 검증에서만
	 * 실제 공통 부모 클래스의 활성화 절차를 실행한다.
	 *
	 * 기본값을 false로 유지하여 기존 테스트에 영향을 주지 않는다.
	 */
	bool bUseParentActivation = false;

	// 개별 스킬의 실행 준비 상태를 테스트에서 제어한다.
	bool bAllowSkillExecution = true;

	// 실제 스킬 효과 실행 횟수를 기록한다.
	int32 ExecutionCount = 0;

	// 마지막으로 실행된 스킬의 조준 결과를 보관한다.
	FSkillAimResult LastExecutedAim{};

	// 실제 ActivateAbility 호출 횟수
	int32 ActivationCount = 0;

	// 마지막 발동 시 적용된 강화 단계
	int32 LastActivatedLevel = 0;

	// 실제 발동에 사용된 Ability 핸들
	FGameplayAbilitySpecHandle LastActivatedHandle;

protected:
	virtual void ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
		const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData) override
	{
		// 실제 GAS 발동 경로에 진입했음을 기록한다.
		++ActivationCount;

		// 현재 AbilitySpec에 설정된 강화 단계를 기록한다.
		LastActivatedLevel = GetAbilityLevel(Handle, ActorInfo);

		// 선택한 슬롯의 Ability가 실행되었는지 검증하기 위한 핸들이다.
		LastActivatedHandle = Handle;

		// 통합 테스트에서는 실제 공통 부모 클래스의
		// 조준 및 스킬 실행 절차를 그대로 사용한다.
		if (bUseParentActivation)
		{
			Super::ActivateAbility(Handle, ActorInfo, ActivationInfo, TriggerEventData);

			return;
		}

		// 일반 발동 테스트에서는 기존처럼 즉시 종료한다.
		// 조준 Task 테스트에서는 외부에서 종료할 때까지 유지한다.
		if (!bKeepActiveForTaskTest)
		{
			EndAbility(Handle, ActorInfo, ActivationInfo, false, false);
		}
	}

	/**
	 * 실제 투사체 및 데이터 에셋 없이
	 * 개별 스킬의 실행 준비 여부를 제어한다.
	 */
	virtual bool CanExecuteSkill(const FSkillAimResult& AimResult) const override
	{
		return bAllowSkillExecution;
	}

	/**
	 * 실제 공격 효과 대신 발동 횟수와
	 * 최종 조준 결과를 기록한다.
	 */
	virtual void ExecuteSkill(const FSkillAimResult& AimResult) override
	{
		++ExecutionCount;

		LastExecutedAim = AimResult;
	}
};

/**
 * 서로 다른 액티브 슬롯 간 입력을 검증하기 위한
 * 두 번째 테스트용 GameplayAbility.
 *
 * 기존 테스트 GA의 실행 및 조준 검증 기능을 그대로 상속한다.
 *
 * 성장 시스템에서 동일한 AbilityClass의 중복 지급을
 * 차단하므로 별도의 클래스 식별자가 필요하다.
 */
UCLASS(Transient, NotBlueprintable)
class UGA_ActiveSkillSecondaryTest : public UGA_ActiveSkillTest
{
	GENERATED_BODY()
};