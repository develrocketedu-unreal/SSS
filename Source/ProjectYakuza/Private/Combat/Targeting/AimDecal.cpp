// Fill out your copyright notice in the Description page of Project Settings.

#include "AimDecal.h"

#include "SkillAim.h"
#include "Math/RotationMatrix.h"

namespace
{
	/**
	 * 수평 방향과 범위 크기를 사용하여
	 * 지면 투영용 Decal의 최종 위치 및 회전을 계산한다.
	 */
	bool TryBuildPlacement(const FVector& Origin, const FVector& Direction, double HalfDepth, double HalfWidth,
		double HalfLength, double ForwardOffset, FAimDecalPlacement& OutPlacement)
	{
		// 비정상적인 월드 좌표를 차단한다.
		if (Origin.ContainsNaN() || Direction.ContainsNaN())
		{
			return false;
		}

		// 모든 투영 크기는 유한한 양수여야 한다.
		if (!FMath::IsFinite(HalfDepth)
			|| !FMath::IsFinite(HalfWidth)
			|| !FMath::IsFinite(HalfLength)
			|| !FMath::IsFinite(ForwardOffset)
			|| HalfDepth <= 0.0
			|| HalfWidth <= 0.0
			|| HalfLength <= 0.0
			|| ForwardOffset < 0.0)
		{
			return false;
		}

		// 실제 조준 판정과 동일하게 수평 방향만 사용한다.
		const FVector Forward = Direction.GetSafeNormal2D();

		if (Forward.IsNearlyZero())
		{
			return false;
		}

		// 계산 실패 시 기존 출력값을 보존하기 위해
		// 지역 변수에서 최종 배치 정보를 구성한다.
		FAimDecalPlacement Placement{};

		// 실제 스킬 기준점에서 투영 박스의 중심으로 이동한다.
		Placement.Location = Origin + Forward * ForwardOffset;

		// Decal 로컬 X축은 지면 아래를 향하도록 고정하고
		// 로컬 Z축에는 실제 조준 방향을 적용한다.
		Placement.Rotation = FRotationMatrix::MakeFromXZ(FVector::DownVector, Forward).ToQuat();

		// UE DecalSize는 축별 Half Extent를 사용한다.
		Placement.DecalSize = FVector(HalfDepth, HalfWidth, HalfLength);

		// 머티리얼에서 스킬의 실제 시작점을 복원할 때 사용한다.
		Placement.ForwardOffset = static_cast<float>(ForwardOffset);

		// 좌표 계산 과정에서 발생할 수 있는 비정상 수치를 차단한다.
		if (Placement.Location.ContainsNaN()
			|| Placement.Rotation.ContainsNaN()
			|| !Placement.Rotation.IsNormalized()
			|| Placement.DecalSize.ContainsNaN()
			|| !FMath::IsFinite(Placement.ForwardOffset))
		{
			return false;
		}

		OutPlacement = Placement;

		return true;
	}

	/**
	 * 원형 및 도넛형 범위가 사용하는 공통 투영 박스를 계산한다.
	 *
	 * 도넛 내부 반경은 머티리얼에서 처리하므로
	 * 실제 투영 크기에는 외부 반경만 사용한다.
	 */
	bool TryBuildCirclePlacement(const FVector& Origin, float Radius, float HalfDepth, FAimDecalPlacement& OutPlacement)
	{
		// 원형은 조준 방향에 영향을 받지 않으므로
		// 고정된 월드 전방 방향을 사용한다.
		return TryBuildPlacement(Origin, FVector::ForwardVector,
			HalfDepth, Radius, Radius, 0.0, OutPlacement);
	}

	/**
	 * 부채꼴 범위를 완전히 포함하는 방향 정렬 투영 박스를 계산한다.
	 *
	 * 좁은 부채꼴의 불필요한 투영 면적을 줄이고
	 * 180도 초과 및 360도 범위도 지원한다.
	 */
	bool TryBuildConePlacement(const FSkillAimValues& Values, const FSkillAimResult& Result,
		float HalfDepth, FAimDecalPlacement& OutPlacement)
	{
		const double Range = static_cast<double>(Values.Range);

		// 전체 확산각을 중심선 기준 절반 각도로 변환한다.
		const double HalfAngle = static_cast<double>(Values.Angle) * 0.5;

		const double HalfAngleRadians = FMath::DegreesToRadians(HalfAngle);

		// 부채꼴은 항상 최대 사거리까지 전방으로 확장된다.
		const double MaxForward = Range;

		// 180도 이하에서는 시전자 위치가 후방 경계다.
		// 180도를 초과하면 시전자 뒤쪽까지 범위가 확장된다.
		const double MinForward = HalfAngle <= 90.0 ? 0.0 : Range * FMath::Cos(HalfAngleRadians);

		// 절반 각도가 90도 이상이면
		// 좌우 최대 반경은 전체 사거리와 동일하다.
		const double HalfWidth = HalfAngle >= 90.0 ? Range : Range * FMath::Sin(HalfAngleRadians);

		// 전방 및 후방 경계를 이용해 투영 박스의 크기를 계산한다.
		const double HalfLength = (MaxForward - MinForward) * 0.5;

		// 실제 시전자 위치를 기준으로 한 투영 박스 중심 거리.
		const double ForwardOffset = (MaxForward + MinForward) * 0.5;

		return TryBuildPlacement(Result.Origin, Result.Direction, HalfDepth, HalfWidth, HalfLength,
			ForwardOffset, OutPlacement);
	}
}

bool AimDecal::TryBuildEffect(const FSkillAimValues& Values, const FSkillAimResult& Result,
	float HalfDepth, FAimDecalPlacement& OutPlacement)
{
	// 기존 스킬 판정과 동일한 수치 검증 규칙을 사용한다.
	if (!SkillAim::IsValidAimValues(Values))
	{
		return false;
	}

	switch (Values.Shape)
	{
	case ESkillAimShape::Circle:
	case ESkillAimShape::Ring:

		// 원형 및 도넛형은 기존 조준 계산에서 결정한
		// 최종 범위 중심을 그대로 사용한다.
		return TryBuildCirclePlacement(Result.Origin, Values.Radius, HalfDepth, OutPlacement);

	case ESkillAimShape::Line:
		{
			// 직선형은 시전자 위치부터 최대 사거리까지 확장된다.
			const double HalfLength = static_cast<double>(Values.Range) * 0.5;

			// Width는 전체 폭이므로 절반만 사용한다.
			const double HalfWidth = static_cast<double>(Values.Width) * 0.5;

			return TryBuildPlacement(Result.Origin, Result.Direction, HalfDepth, HalfWidth, HalfLength,
				HalfLength, OutPlacement);
		}

	case ESkillAimShape::Cone:

		// 확산각에 맞춰 투영 영역을 계산한다.
		return TryBuildConePlacement(Values, Result, HalfDepth, OutPlacement);

	case ESkillAimShape::None:
	default:

		// 조준을 사용하지 않거나 지원하지 않는 범위.
		return false;
	}
}

bool AimDecal::TryBuildRange(const FSkillAimValues& Values, const FSkillAimResult& Result,
	float HalfDepth, FAimDecalPlacement& OutPlacement)
{
	// 기존 스킬 범위 데이터의 유효성을 재사용한다.
	if (!SkillAim::IsValidAimValues(Values))
	{
		return false;
	}

	// 커서 지정형 스킬에만 최대 시전 거리 보조 표시가 필요하다.
	if (Values.Origin != ESkillAimOrigin::Cursor)
	{
		return false;
	}

	// 현재 커서 지정형으로 지원하는 범위는 원형과 도넛형이다.
	if (Values.Shape != ESkillAimShape::Circle && Values.Shape != ESkillAimShape::Ring)
	{
		return false;
	}

	// 실제 효과 중심과 구분하여
	// 시전자 위치에서 최대 시전 사거리를 표시한다.
	return TryBuildCirclePlacement(Result.CasterLocation, Values.Range, HalfDepth, OutPlacement);
}