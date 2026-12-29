#pragma once

#include "GameFramework/CharacterMovementComponent.h"
#include "YakuzaPlayerMovementComponent.generated.h"

// 플레이어의 스윕 이동에만 Mass 캡슐 차단을 더한다. 순간이동과 일반 월드 충돌은 엔진에 맡긴다.
UCLASS()
class UYakuzaPlayerMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

protected:
	/** 첫 이동을 포함한 Mass 충돌 검사 횟수. 1이면 첫 접촉에서 멈추고, 이후 검사마다 미끄러짐을 한 번 더 시도한다. */
	UPROPERTY(EditAnywhere, Category="Mass Collision", meta=(ClampMin="1"))
	int32 MaxMassCollisionIterations = 3;

	virtual bool MoveUpdatedComponentImpl(const FVector& Delta, const FQuat& NewRotation, bool bSweep,
		FHitResult* OutHit, ETeleportType Teleport) override;
};
