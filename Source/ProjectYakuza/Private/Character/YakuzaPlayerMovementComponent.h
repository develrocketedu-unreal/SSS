#pragma once

#include "GameFramework/CharacterMovementComponent.h"
#include "YakuzaPlayerMovementComponent.generated.h"

// 플레이어의 스윕 이동에만 Mass 캡슐 차단을 더한다. 순간이동과 일반 월드 충돌은 엔진에 맡긴다.
UCLASS()
class UYakuzaPlayerMovementComponent : public UCharacterMovementComponent
{
	GENERATED_BODY()

protected:
	virtual bool MoveUpdatedComponentImpl(const FVector& Delta, const FQuat& NewRotation, bool bSweep,
		FHitResult* OutHit, ETeleportType Teleport) override;
};
