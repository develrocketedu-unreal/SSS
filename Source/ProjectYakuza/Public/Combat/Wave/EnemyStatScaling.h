#pragma once

#include "CoreMinimal.h"
#include "EnemyStatScaling.generated.h"

// 일반 적 생성 시 한 번만 적용한다. 기존 데이터와 보스는 기본 배율을 사용한다.
USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FEnemyStatScaling
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scaling", meta=(ClampMin="0.0001"))
	float HealthMultiplier = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Scaling", meta=(ClampMin="0"))
	float AttackPowerMultiplier = 1.f;

	bool IsValid() const
	{
		return FMath::IsFinite(HealthMultiplier) && HealthMultiplier > 0.f
			&& FMath::IsFinite(AttackPowerMultiplier) && AttackPowerMultiplier >= 0.f;
	}
};
