#pragma once

#include "CoreMinimal.h"
#include "Abilities/GameplayAbility.h"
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
class UGA_ActiveSkillTest : public UGameplayAbility
{
	GENERATED_BODY()

public:
	UGA_ActiveSkillTest()
	{
		// ASC마다 독립적인 Ability 인스턴스를 사용한다.
		InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;

		// 테스트 월드의 Authority Actor에서 실행할 수 있도록 설정한다.
		NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::ServerOnly;
	}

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

		// 다음 발동 테스트가 가능하도록 즉시 정상 종료한다.
		EndAbility(Handle, ActorInfo, ActivationInfo, false, false);
	}
};