// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Combat/Targeting/SkillAimTypes.h"

/**
 * 조준 범위 표시용 Decal의 최종 배치 정보.
 *
 * 실제 스킬 판정 데이터와 렌더링 배치 정보를 분리한다.
 * Actor나 Material에 의존하지 않는 순수 계산 결과다.
 */
struct FAimDecalPlacement
{
	// Decal 투영 박스의 월드 중심 위치.
	FVector Location = FVector::ZeroVector;

	// 로컬 X축은 지면 아래, Z축은 조준 방향을 향한다.
	FQuat Rotation = FQuat::Identity;

	// Decal 투영 박스의 축별 Half Extent(cm).
	// X: 투영 깊이, Y: 좌우 반경, Z: 전후 반경.
	FVector DecalSize = FVector::ZeroVector;

	// 실제 효과 시작점에서 Decal 중심까지의 전방 거리(cm).
	// SDF 머티리얼에서 실제 스킬 기준점을 복원할 때 사용한다.
	float ForwardOffset = 0.0f;
};

/**
 * 실제 조준 데이터를 Decal 배치 정보로 변환한다.
 *
 * 범위 판정, 강화 단계 평가 및 커서 추적은
 * 기존 SkillAim과 AbilityTask의 결과를 재사용한다.
 */
namespace AimDecal
{
	/**
	 * 실제 스킬 효과 범위의 Decal 배치 정보를 계산한다.
	 *
	 * 원형, 도넛, 직선 및 부채꼴을 지원한다.
	 * 계산 실패 시 기존 출력값은 유지한다.
	 */
	bool TryBuildEffect(const FSkillAimValues& Values, const FSkillAimResult& Result, float HalfDepth, FAimDecalPlacement& OutPlacement);

	/**
	 * 커서 지정형 스킬의 최대 시전 사거리를 계산한다.
	 *
	 * 시전자 중심의 보조 원형 Decal에 사용한다.
	 * 보조 사거리가 필요하지 않은 스킬은 false를 반환한다.
	 */
	bool TryBuildRange(const FSkillAimValues& Values, const FSkillAimResult& Result, float HalfDepth, FAimDecalPlacement& OutPlacement);
}
