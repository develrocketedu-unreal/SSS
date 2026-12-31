#pragma once

#include "CoreMinimal.h"
#include "AbilitySystem/Abilities/GA_FireRound.h"
#include "GameplayEffect.h"
#include "GameplayTagContainer.h"
#include "GA_FireRoundTest.generated.h"

/**
 * 화염탄 자동화 테스트 전용 GameplayAbility.
 *
 * 실제 화염탄의 조준, 커밋 및 투사체 생성 기능을
 * 그대로 사용하면서 테스트 조건만 변경한다.
 *
 * 실제 게임 콘텐츠에는 사용하지 않는다.
 */
UCLASS(Transient, NotBlueprintable)
class UGA_FireRoundTest : public UGA_FireRound
{
	GENERATED_BODY()

public:
	/**
	 * 실제 피해 및 쿨다운 GameplayEffect를 설정한다.
	 * ASC에 지급된 테스트 인스턴스에만 적용한다.
	 */
	void ConfigureTest(UClass* InDamageEffect, UClass* InCooldownEffect, const FGameplayTag& InCooldownTag)
	{
		DamageEffectClass = InDamageEffect;

		CooldownGameplayEffectClass = InCooldownEffect;
		CooldownDuration = FScalableFloat(4.0f);

		CooldownTags.Reset();
		CooldownTags.AddTag(InCooldownTag);
	}

	// 잘못된 탄환 수에 대한 실행 차단 검증에 사용한다.
	void SetTestProjectileCount(int32 InCount)
	{
		ProjectileCount = InCount;
	}

	// 피해 GameplayEffect가 설정되지 않은 상황을 재현한다.
	void ClearTestDamageEffect()
	{
		DamageEffectClass = nullptr;
	}

	// 실제 화염탄의 조준 수치 평가 기능을 재사용한다.
	bool GetTestAimValues(FSkillAimValues& OutValues) const
	{
		return TryEvaluateAimValues(CurrentSpecHandle, GetCurrentActorInfo(), OutValues);
	}

	// 실제 실행 함수가 호출된 횟수.
	int32 ExecutionCount = 0;

protected:
	virtual void ExecuteSkill(const FSkillAimResult& AimResult) override
	{
		// 실행 요청과 실제 탄환 생성 성공을 구분하여 측정한다.
		++ExecutionCount;

		// 실제 화염탄 발사 로직을 실행한다.
		Super::ExecuteSkill(AimResult);
	}
};
