#pragma once

#include "CoreMinimal.h"
#include "System/ProjectYakuzaPlayerController.h"
#include "AimTestPlayerController.generated.h"

/**
 * 조준 범위 표시 연동 검증을 위한 테스트 전용 컨트롤러.
 *
 * 프로젝트의 실제 PlayerController를 상속하여
 * Indicator 생성, 재사용 및 제거 경로를 그대로 검증한다.
 *
 * 입력 에셋이나 플레이어 BP에는 의존하지 않는다.
 */
UCLASS(Transient, NotBlueprintable)
class AAimTestPlayerController
	: public AProjectYakuzaPlayerController
{
	GENERATED_BODY()

protected:
	// 자동화 테스트에서는 Enhanced Input 에셋을 설정하지 않는다.
	// 엔진의 기본 입력 컴포넌트 초기화만 수행한다.
	virtual void SetupInputComponent() override
	{
		APlayerController::SetupInputComponent();
	}
};