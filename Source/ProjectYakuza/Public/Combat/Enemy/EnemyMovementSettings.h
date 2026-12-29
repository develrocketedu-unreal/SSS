#pragma once

#include "CoreMinimal.h"
#include "EnemyMovementSettings.generated.h"

/** 스포너별 이동 및 내비게이션 설정. 길이는 cm, 갱신 주기는 초다. */
USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FEnemyMovementSettings
{
	GENERATED_BODY()

	/** 긴 이동을 나눠 검사할 때 목표로 하는 구간 길이. 속도 상한이 아니다. */
	UPROPERTY(EditAnywhere, Category="Movement", meta=(ClampMin="0.01", Units="cm"))
	float PreferredStepLength = 25.f;

	/** 개체당 프레임 내 최대 이동 검사 횟수. 마지막 검사에 남은 거리를 포함한다. */
	UPROPERTY(EditAnywhere, Category="Movement", meta=(ClampMin="1"))
	int32 MaxMovementSteps = 8;

	/** 캡슐 하단과 지면 사이의 여유. 스폰과 추적에 동일하게 적용한다. */
	UPROPERTY(EditAnywhere, Category="Movement", meta=(ClampMin="0", Units="cm"))
	float GroundClearance = 2.f;

	/** 경로 모서리를 돌 때 반경에 곱하는 여유 배율. */
	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="0"))
	float CornerClearanceRatio = 0.5f;

	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="0.01", Units="cm"))
	float EdgeInset = 2.f;

	/** 보행 중 같은 층의 NavMesh를 찾는 수직 반범위. */
	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="0.01", Units="cm"))
	float ProjectionHalfHeight = 45.f;

	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="0.01", Units="cm"))
	float StepSearchExtent = 3.f;

	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="0.01", Units="cm"))
	float CornerSearchExtent = 4.f;

	UPROPERTY(EditAnywhere, Category="Navigation", meta=(ClampMin="0.01", Units="cm"))
	float EdgeSearchExtent = 1.f;

	/** 한 프레임에 모든 적이 공유하는 동기 우회 경로 탐색 예산. */
	UPROPERTY(EditAnywhere, Category="Pathfinding", meta=(ClampMin="1"))
	int32 MaxPathQueriesPerFrame = 8;

	UPROPERTY(EditAnywhere, Category="Pathfinding", meta=(ClampMin="0", Units="s"))
	float DirectRefreshInterval = 0.12f;

	UPROPERTY(EditAnywhere, Category="Pathfinding", meta=(ClampMin="0", Units="s"))
	float DetourRefreshInterval = 0.6f;

	UPROPERTY(EditAnywhere, Category="Pathfinding", meta=(ClampMin="0", Units="s"))
	float FailedPathRetryInterval = 0.5f;

	/** 공간 인덱스의 셀 한 변 길이. 충돌 반경과 무관하다. */
	UPROPERTY(EditAnywhere, Category="Spatial Grid", meta=(ClampMin="1", Units="cm"))
	float CellSize = 200.f;

	/** 후보 셀 수가 점유 셀 수의 이 배수를 넘으면 점유 셀만 순회한다. */
	UPROPERTY(EditAnywhere, Category="Spatial Grid", meta=(ClampMin="1"))
	float OccupiedCellScanRatio = 4.f;

	bool IsValid() const;
};
