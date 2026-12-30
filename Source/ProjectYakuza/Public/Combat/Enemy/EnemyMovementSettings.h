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

	/** 실제 평면 속도가 이 값 이상일 때만 이동 방향으로 회전을 시작한다. */
	UPROPERTY(EditAnywhere, Category="Facing", meta=(ClampMin="0", Units="cm/s"))
	float FacingStartSpeed = 12.f;

	/** 회전 중에는 더 낮은 속도까지 허용해 정지 경계에서의 반복 전환을 방지한다. */
	UPROPERTY(EditAnywhere, Category="Facing", meta=(ClampMin="0", Units="cm/s"))
	float FacingStopSpeed = 5.f;

	UPROPERTY(EditAnywhere, Category="Facing", meta=(ClampMin="0.01", Units="deg/s"))
	float TurnRate = 360.f;

	/** 플레이어 중심 기준 포위 위치 배정 범위. 0이면 기존 직접 추적을 사용한다. */
	UPROPERTY(EditAnywhere, Category="Surround", meta=(ClampMin="0", Units="cm"))
	float SurroundRadius = 450.f;

	/** 같은 공격 위치를 유지하면서 주변 점유와 지형을 다시 확인하는 주기. */
	UPROPERTY(EditAnywhere, Category="Surround", meta=(ClampMin="0.01", Units="s"))
	float SlotRefreshInterval = 0.35f;

	/** 서로 다른 크기의 적도 실제 반경에 이 여유 거리를 더해 간격을 확보한다. */
	UPROPERTY(EditAnywhere, Category="Surround", meta=(ClampMin="0", Units="cm"))
	float SlotSpacing = 2.f;

	/** 작은 적이 많을 때 한 번의 위치 갱신에서 탐색할 후보 수 상한. */
	UPROPERTY(EditAnywhere, Category="Surround", meta=(ClampMin="1"))
	int32 MaxSlotCandidates = 24;

	/** 진행 방향 앞의 이웃을 미리 피할 거리. 0이면 접촉 시 미끄러짐만 사용한다. */
	UPROPERTY(EditAnywhere, Category="Avoidance", meta=(ClampMin="0", Units="cm"))
	float AvoidanceLookAhead = 65.f;

	UPROPERTY(EditAnywhere, Category="Avoidance", meta=(ClampMin="0"))
	float AvoidanceWeight = 1.2f;

	/** 목표 방향 진행 속도가 설정 속도의 이 비율 미만이면 정체 시간을 누적한다. */
	UPROPERTY(EditAnywhere, Category="Avoidance", meta=(ClampMin="0", ClampMax="1"))
	float MinProgressRatio = 0.12f;

	UPROPERTY(EditAnywhere, Category="Avoidance", meta=(ClampMin="0.01", Units="s"))
	float StuckRetryInterval = 0.6f;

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
