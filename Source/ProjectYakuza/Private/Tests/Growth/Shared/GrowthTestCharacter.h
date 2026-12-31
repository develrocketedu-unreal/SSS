#pragma once

#include "CoreMinimal.h"
#include "Character/ProjectYakuzaCharacter.h"
#include "Growth/GrowthComponent.h"
#include "GrowthTestCharacter.generated.h"

/**
 * 성장 및 기본 공격 통합 자동화 테스트 전용 플레이어.
 *
 * 실제 플레이어의 GAS, 타기팅 및 기본 공격 기능을 상속한다.
 * Blueprint의 HUD 및 증강 선택창 생성에 의존하지 않는다.
 *
 * 게임 콘텐츠에는 사용하지 않는다.
 */
UCLASS(Transient, NotBlueprintable)
class AGrowthTestCharacter : public AProjectYakuzaCharacter
{
	GENERATED_BODY()

public:
	AGrowthTestCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get()) : Super(ObjectInitializer)
	{
		// 실제 성장 시스템을 이용하여 무기 개조 변경을 검증한다.
		CreateDefaultSubobject<UGrowthComponent>(TEXT("GrowthComponent"));
	}
};