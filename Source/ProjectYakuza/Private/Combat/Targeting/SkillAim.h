#pragma once

#include "CoreMinimal.h"
#include "Combat/Targeting/SkillAimTypes.h"

/**
 * 액티브 스킬 공통 조준 계산.
 *
 * 게임 월드, ASC, 입력 컴포넌트 및 렌더링에 의존하지 않는
 * 순수 계산 함수로 구성하여 자동화 테스트가 가능하도록 한다.
 */
namespace SkillAim
{
	/**
	 * 강화 단계가 적용된 조준 범위 수치의 유효성을 검사한다.
	 *
	 * 조준 계산, 실제 범위 판정 및 범위 시각화에서
	 * 동일한 데이터 검증 규칙을 사용한다.
	 */
	bool IsValidAimValues(const FSkillAimValues& Values);

	/**
	* 스킬 강화 단계에 대응하는 조준 수치를 평가한다.
	* 실패 시 기존 출력 결과를 유지한다.
	*/
	bool TryEvaluate(const FSkillAimConfig& Config, int32 Rank, FSkillAimValues& OutValues);

	/**
	* 월드 공간의 광선과 지정된 높이의 수평 평면이
	* 교차하는 위치를 계산한다.
	*/
	bool TryProjectToPlane(const FVector& RayOrigin, const FVector& RayDirection, double PlaneZ, FVector& OutPoint);

	/**
	* 시전자 위치와 커서 위치를 이용하여
	* 최종 조준 방향 및 범위 중심을 계산한다.
	*/
	bool TryResolveAim(const FSkillAimValues& Values, const FVector& CasterLocation,
		const FVector& CursorLocation, FSkillAimResult& OutResult);

	/**
	* 지정된 위치가 현재 스킬의 기하학적 범위에 포함되는지 검사한다.
	* 대상의 충돌 반경 및 장애물은 별도의 전투 판정에서 처리한다.
	*/
	bool IsPointInside(const FSkillAimValues& Values, const FSkillAimResult& Aim, const FVector& Point);

	/**
	* 범위 중심으로부터 지정 위치까지의 정규화된 거리를 계산한다.
	* 부채꼴 외곽 강화 및 원형 중심부 강화에 사용한다.
	*/
	bool TryGetDistanceRatio(const FSkillAimValues& Values, const FSkillAimResult& Aim, const FVector& Point, float& OutRatio);
}