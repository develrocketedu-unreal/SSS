#include "Combat/Targeting/SkillAim.h"

namespace
{
	// 최대 사거리 및 범위 경계에서 발생하는 부동소수점 계산 오차를 허용한다. Unreal 기본 단위 기준 0.0001cm
	constexpr double AimDistanceTolerance = 1.0e-4;

	/**
	* 기존 무기 개조 수치 평가 방식과 동일하게
	* CurveTable 평가 실패 및 비정상적인 수치를 차단한다.
	*/
	bool TryEvaluateAimValue(const FScalableFloat& Field, int32 Rank, float& OutValue)
	{
		float Value = 0.0f;

		const FRealCurve* EvaluatedCurve = nullptr;

		// 잘못된 커브 경로 및 존재하지 않는 Row를 검사한다.
		if (!Field.EvaluateCurveAtLevel(Value, EvaluatedCurve, static_cast<float>(Rank),
			TEXT("SkillAim::TryEvaluateAimValue"), false))
		{
			return false;
		}

		// NaN, 무한대 및 음수 데이터는 조준 수치로 사용할 수 없다.
		if (!FMath::IsFinite(Value) || Value < 0.0f)
		{
			return false;
		}

		// 정상 평가된 경우에만 출력값을 변경한다.
		OutValue = Value;

		return true;
	}

	/**
	 * 조준 범위 형태에 따라 실제로 필요한 수치를 검사한다.
	 * 수치 평가와 런타임 조준 계산에서 동일한 검증 규칙을 사용한다.
	 */
	bool IsValidAimValues(const FSkillAimValues& Values)
	{
		// 모든 수치는 유한한 음수 아닌 값이어야 한다.
		if (!FMath::IsFinite(Values.Range) || !FMath::IsFinite(Values.Radius) || !FMath::IsFinite(Values.InnerRadius) ||
			!FMath::IsFinite(Values.Angle) || !FMath::IsFinite(Values.Width) || Values.Range < 0.0f ||
			Values.Radius < 0.0f || Values.InnerRadius < 0.0f || Values.Angle < 0.0f ||
			Values.Angle > 360.0f || Values.Width < 0.0f)
		{
			return false;
		}

		// 정의되지 않은 기준점은 허용하지 않는다.
		if (Values.Origin != ESkillAimOrigin::Caster && Values.Origin != ESkillAimOrigin::Cursor)
		{
			return false;
		}

		// 커서 지정형 스킬은 최대 사거리가 필요하다.
		if (Values.Origin == ESkillAimOrigin::Cursor && Values.Range <= 0.0f)
		{
			return false;
		}

		switch (Values.Shape)
		{
		case ESkillAimShape::Cone:
			// 부채꼴은 시전자 기준 사거리와 전체 확산각이 필요하다.
			return Values.Origin == ESkillAimOrigin::Caster &&
				Values.Range > 0.0f &&
				Values.Angle > 0.0f;

		case ESkillAimShape::Line:
			// 직선형 범위에는 길이와 전체 폭이 필요하다.
			return Values.Origin == ESkillAimOrigin::Caster &&
				Values.Range > 0.0f &&
				Values.Width > 0.0f;

		case ESkillAimShape::Circle:
			// 원형 범위는 외부 반경이 필요하다.
			return Values.Radius > 0.0f;

		case ESkillAimShape::Ring:
			// 도넛형은 내부 반경이 외부 반경보다 작아야 한다.
			return Values.InnerRadius > 0.0f &&
				Values.InnerRadius < Values.Radius;

		case ESkillAimShape::None:
		default:
			// 조준이 필요하지 않은 즉시 시전 스킬은
			// 조준 계산 경로를 사용하지 않는다.
			return false;
		}
	}
}

bool SkillAim::TryEvaluate(const FSkillAimConfig& Config, int32 Rank, FSkillAimValues& OutValues)
{
	// 증강 강화 단계는 1부터 시작한다.
	if (Rank < 1)
	{
		return false;
	}

	// 평가 도중 실패해도 기존 출력값이 변경되지 않도록
	// 임시 결과에 먼저 저장한다.
	FSkillAimValues Result;

	Result.Shape = Config.Shape;
	Result.Origin = Config.Origin;
	Result.bClampToRange = Config.bClampToRange;

	// 현재 강화 단계에 해당하는 각 조준 수치를 평가한다.
	if (!TryEvaluateAimValue(Config.Range, Rank, Result.Range) || !TryEvaluateAimValue(Config.Radius, Rank, Result.Radius)
		|| !TryEvaluateAimValue(Config.InnerRadius, Rank, Result.InnerRadius)
		|| !TryEvaluateAimValue(Config.Angle, Rank, Result.Angle)
		|| !TryEvaluateAimValue(Config.Width, Rank, Result.Width))
	{
		return false;
	}

	// 평가된 수치가 현재 스킬 범위의 조건을 만족하는지 검사한다.
	if (!IsValidAimValues(Result))
	{
		return false;
	}

	// 모든 평가 및 검증에 성공한 경우에만 결과를 확정한다.
	OutValues = Result;

	return true;
}

bool SkillAim::TryProjectToPlane(const FVector& RayOrigin, const FVector& RayDirection, double PlaneZ, FVector& OutPoint)
{
	// 비정상적인 광선 정보와 평면 높이를 차단한다.
	if (RayOrigin.ContainsNaN() || RayDirection.ContainsNaN() || !FMath::IsFinite(PlaneZ))
	{
		return false;
	}

	// 입력 벡터의 크기에 영향을 받지 않도록 방향을 정규화한다.
	const FVector Direction = RayDirection.GetSafeNormal();

	// 방향이 없거나 광선이 지면과 평행하면 교차점을 구할 수 없다.
	if (Direction.ContainsNaN() || Direction.IsNearlyZero() || FMath::IsNearlyZero(Direction.Z))
	{
		return false;
	}

	// 캐릭터 발 높이를 기준으로 수평 평면을 생성한다.
	const FPlane GroundPlane(FVector(0.0, 0.0, PlaneZ), FVector::UpVector);

	// UE 엔진의 광선 및 평면 교차 계산을 재사용한다.
	const double T = FMath::RayPlaneIntersectionParam(RayOrigin, Direction, GroundPlane);

	// 광선 시작점 뒤쪽에 존재하는 교차점은 사용하지 않는다.
	if (!FMath::IsFinite(T) || T <= 0.0)
	{
		return false;
	}

	// 교차 거리와 광선 방향을 이용해 월드 위치를 계산한다.
	FVector Result = RayOrigin + Direction * T;

	if (Result.ContainsNaN())
	{
		return false;
	}

	// 부동소수점 계산 오차로 인한 높이 차이를 제거한다.
	Result.Z = PlaneZ;

	OutPoint = Result;

	return true;
}

bool SkillAim::TryResolveAim(const FSkillAimValues& Values, const FVector& CasterLocation,
	const FVector& CursorLocation, FSkillAimResult& OutResult)
{
	// 스킬 설정과 시전자 위치가 유효한지 먼저 검사한다.
	if (!IsValidAimValues(Values) || CasterLocation.ContainsNaN())
	{
		return false;
	}

	// 계산 실패 시 기존 출력 결과를 유지하기 위해
	// 모든 계산을 임시 구조체에서 수행한다.
	FSkillAimResult Result;

	Result.CasterLocation = CasterLocation;
	Result.Origin = CasterLocation;

	// 자기 중심 원형 및 도넛형 스킬은
	// 마우스 조준 방향이나 목표 위치가 필요하지 않다.
	const bool bSelfCentered = Values.Origin == ESkillAimOrigin::Caster && (Values.Shape == ESkillAimShape::Circle
		|| Values.Shape == ESkillAimShape::Ring);

	if (bSelfCentered)
	{
		// 범위 중심과 최종 목표 위치를 시전자 위치로 고정한다.
		Result.TargetLocation = CasterLocation;

		Result.Direction = FVector::ZeroVector;
		Result.Distance = 0.0f;
		Result.bClamped = false;

		OutResult = Result;

		return true;
	}

	// 방향 지정 및 위치 지정 스킬은
	// 유효한 커서 월드 좌표가 필요하다.
	if (CursorLocation.ContainsNaN())
	{
		return false;
	}

	// 탑다운 조준은 높이 차이를 제외한 XY 평면에서 계산한다.
	FVector Delta = CursorLocation - CasterLocation;

	Delta.Z = 0.0;

	// 정상적인 좌표끼리 계산하더라도
	// 연산 과정에서 비정상적인 값이 발생할 수 있다.
	if (Delta.ContainsNaN())
	{
		return false;
	}

	// 시전자와 커서 사이의 수평 거리
	const double CursorDistance = Delta.Size2D();

	if (!FMath::IsFinite(CursorDistance))
	{
		return false;
	}

	// 방향형 스킬은 커서와 시전자 사이의 방향이 필요하다.
	// 원형 위치 지정 스킬은 자기 위치에도 사용할 수 있다.
	const bool bDirectional = Values.Shape == ESkillAimShape::Cone || Values.Shape == ESkillAimShape::Line;

	// 이미 수평 거리를 계산했으므로
	// 추가적인 벡터 길이 계산 없이 방향을 정규화한다.
	if (!FMath::IsNearlyZero(CursorDistance))
	{
		Result.Direction = Delta / CursorDistance;
	}
	else
	{
		// 방향을 결정할 수 없는 부채꼴 및 직선 스킬은 차단한다.
		if (bDirectional)
		{
			return false;
		}

		// 커서 지정 원형 스킬은 시전자 위치에도 발동할 수 있다.
		Result.Direction = FVector::ZeroVector;
	}

	// 비정상적인 방향 데이터가 후속 계산에 전달되는 것을 방지한다.
	if (Result.Direction.ContainsNaN())
	{
		return false;
	}

	// 부채꼴 및 직선형 스킬은 커서까지의 실제 거리가 아닌
	// 설정된 최대 사거리를 기준으로 범위 끝점을 결정한다.
	if (bDirectional)
	{
		Result.Distance = Values.Range;

		// 시전자 위치에서 조준 방향으로 최대 사거리만큼 확장한다.
		Result.TargetLocation = CasterLocation + Result.Direction * static_cast<double>(Values.Range);

		// 방향형 스킬은 커서 거리 자체를 제한하지 않는다.
		Result.bClamped = false;

		// 계산 결과에 비정상적인 좌표가 포함되면 적용하지 않는다.
		if (Result.TargetLocation.ContainsNaN())
		{
			return false;
		}

		OutResult = Result;

		return true;
	}

	// 이후 경로는 커서 지정형 원형 및 도넛형 스킬만 처리한다.
	// 향후 새로운 범위가 추가되었을 때 잘못된 경로로
	// 처리되는 것을 방지한다.
	if (Values.Origin != ESkillAimOrigin::Cursor || (Values.Shape != ESkillAimShape::Circle && Values.Shape != ESkillAimShape::Ring))
	{
		return false;
	}

	// 최대 사거리 경계에서 발생하는 미세한 계산 오차를 허용한다.
	const bool bOutOfRange = CursorDistance > static_cast<double>(Values.Range) + AimDistanceTolerance;
	// 사거리 보정을 허용하지 않는 스킬은
	// 범위 바깥의 위치를 조준할 수 없다.
	if (bOutOfRange && !Values.bClampToRange)
	{
		return false;
	}

	if (bOutOfRange)
	{
		// 최대 사거리를 넘어선 경우 조준 방향을 유지하면서
		// 목표 위치를 허용된 최대 거리로 제한한다.
		Result.TargetLocation =
			CasterLocation +
			Result.Direction * static_cast<double>(Values.Range);

		Result.Distance = Values.Range;
		Result.bClamped = true;
	}
	else
	{
		// 사거리 안에서는 실제 커서 위치를 그대로 사용한다.
		// 조준 기준 평면과 동일한 높이를 유지한다.
		Result.TargetLocation = CursorLocation;
		Result.TargetLocation.Z = CasterLocation.Z;

		Result.Distance = static_cast<float>(CursorDistance);
		Result.bClamped = false;
	}

	// 커서 지정형 범위는 최종 목표 위치가
	// 실제 범위 표시 및 피해 판정의 중심이 된다.
	Result.Origin = Result.TargetLocation;

	// 계산된 위치와 거리가 정상인지 마지막으로 검사한다.
	if (Result.TargetLocation.ContainsNaN() || !FMath::IsFinite(Result.Distance))
	{
		return false;
	}

	// 모든 계산이 완료된 이후에만 결과를 확정한다.
	OutResult = Result;

	return true;
}

bool SkillAim::IsPointInside(const FSkillAimValues& Values, const FSkillAimResult& Aim, const FVector& Point)
{
	// 기존 조준 데이터 검증 규칙을 재사용한다.
	if (!IsValidAimValues(Values) || Aim.Origin.ContainsNaN() || Point.ContainsNaN())
	{
		return false;
	}

	// 범위 중심에서 검사 대상까지의 수평 위치 차이를 계산한다.
	FVector Delta = Point - Aim.Origin;
	Delta.Z = 0.0;

	if (Delta.ContainsNaN())
	{
		return false;
	}

	// 거리 비교에는 제곱 거리를 사용하여
	// 불필요한 제곱근 계산을 줄인다.
	const double DistanceSquared = Delta.SizeSquared2D();

	if (!FMath::IsFinite(DistanceSquared))
	{
		return false;
	}

	// 원형 및 도넛형 범위는 조준 방향과 관계없이
	// 범위 중심으로부터의 수평 거리만 검사한다.
	if (Values.Shape == ESkillAimShape::Circle || Values.Shape == ESkillAimShape::Ring)
	{
		// 외부 반경 경계에 위치한 대상이
		// 부동소수점 오차로 제외되지 않도록 한다.
		const double OuterRadiusSquared = FMath::Square(static_cast<double>(Values.Radius) + AimDistanceTolerance);

		// 외부 반경을 벗어난 대상은 제외한다.
		if (DistanceSquared > OuterRadiusSquared)
		{
			return false;
		}

		// 도넛형은 내부 반경보다 가까운 대상도 제외한다.
		if (Values.Shape == ESkillAimShape::Ring)
		{
			// 내부 반경의 경계선은 적중 범위에 포함한다. 보정 과정에서 반경이 음수가 되지 않도록 제한한다.
			const double InnerRadiusSquared =
				FMath::Square(FMath::Max(0.0, static_cast<double>(Values.InnerRadius) - AimDistanceTolerance));

			return DistanceSquared >= InnerRadiusSquared;
		}

		// 일반 원형 범위는 외부 반경 이내의 모든 대상을 포함한다.
		return true;
	}

	// 부채꼴 및 직선형 스킬은 유효한 조준 방향이 필요하다.
	if (Aim.Direction.ContainsNaN())
	{
		return false;
	}

	// 외부에서 직접 구성한 조준 결과가 전달되는 경우에도
	// 방향 벡터의 크기가 판정에 영향을 주지 않도록 한다.
	const FVector Forward = Aim.Direction.GetSafeNormal2D();

	if (Forward.ContainsNaN() || Forward.IsNearlyZero())
	{
		return false;
	}

	// 조준 방향을 기준으로 대상이 전방에 있는 거리를 계산한다.
	// 음수이면 시전자 뒤쪽에 위치한 대상이다.
	const double ForwardDistance = FVector::DotProduct(Forward, Delta);

	if (!FMath::IsFinite(ForwardDistance))
	{
		return false;
	}

	const double Range = static_cast<double>(Values.Range);

	// 직선형 스킬의 직사각형 범위를 검사한다.
	if (Values.Shape == ESkillAimShape::Line)
	{
		// 직선 범위의 시작점과 최대 사거리 경계 오차를 허용한다.
		if (ForwardDistance < -AimDistanceTolerance || ForwardDistance > Range + AimDistanceTolerance)
		{
			return false;
		}

		// 2차원 외적의 절댓값으로 중심선과 대상 사이의
		// 수직 거리를 계산한다.
		const double SideDistance = FMath::Abs(Forward.X * Delta.Y - Forward.Y * Delta.X);

		// Width는 전체 폭이므로 실제 좌우 허용 거리는 절반이다.
		const double HalfWidth = static_cast<double>(Values.Width) * 0.5;

		// 직선 범위의 좌우 경계선도 포함한다.
		return SideDistance <= HalfWidth + AimDistanceTolerance;
	}

	// 부채꼴 범위의 거리 및 각도 조건을 검사한다.
	if (Values.Shape == ESkillAimShape::Cone)
	{
		// 정규화된 조준 방향으로 계산한 사거리 끝점이 부동소수점 오차로 제외되지 않도록 한다.
		if (DistanceSquared > FMath::Square(Range + AimDistanceTolerance))
		{
			return false;
		}

		// 범위 시작점에 위치한 대상은 각도를 계산할 수 없으므로
		// 범위 내부로 처리한다.
		if (DistanceSquared == 0.0)
		{
			return true;
		}

		// 전방위 범위는 추가적인 각도 검사가 필요하지 않다.
		if (Values.Angle == 360.0f)
		{
			return true;
		}

		// 전체 확산각의 절반을 라디안으로 변환한다.
		const double HalfAngleRadians = FMath::DegreesToRadians(static_cast<double>(Values.Angle) * 0.5);

		// 부채꼴 내부에 포함되기 위한 최소 내적값
		const double MinDot = FMath::Cos(HalfAngleRadians);

		// 이미 계산한 전방 거리와 실제 거리를 이용하여
		// 정규화된 대상 방향과 조준 방향의 내적을 계산한다.
		const double DirectionDot = ForwardDistance / FMath::Sqrt(DistanceSquared);

		// 경계선의 부동소수점 계산 오차를 허용한다.
		constexpr double AngleTolerance = 1.0e-8;

		return DirectionDot >= MinDot - AngleTolerance;
	}

	// 지원하지 않는 범위 형태는 판정하지 않는다.
	return false;
}

bool SkillAim::TryGetDistanceRatio(const FSkillAimValues& Values, const FSkillAimResult& Aim,
	const FVector& Point, float& OutRatio)
{
	// 실제 범위에 포함되는 대상에 대해서만
	// 피해 보정용 거리 비율을 계산한다.
	if (!IsPointInside(Values, Aim, Point))
	{
		return false;
	}

	// 높이 차이를 제외한 수평 위치를 계산한다.
	FVector Delta = Point - Aim.Origin;
	Delta.Z = 0.0;

	double Distance = 0.0;
	double MaxDistance = 0.0;

	switch (Values.Shape)
	{
	case ESkillAimShape::Cone:
		// 부채꼴은 시전자 중심에서 대상까지의 거리 비율을 사용한다.
		Distance = Delta.Size2D();
		MaxDistance = static_cast<double>(Values.Range);
		break;

	case ESkillAimShape::Line:
		{
			// 직선형은 중심선 기준 전방 거리를 사용한다.
			// 좌우 위치에 따라 거리 보정값이 달라지지 않도록 한다.
			const FVector Forward = Aim.Direction.GetSafeNormal2D();

			Distance = FVector::DotProduct(Forward, Delta);
			MaxDistance = static_cast<double>(Values.Range);
			break;
		}

	case ESkillAimShape::Circle:
	case ESkillAimShape::Ring:
		// 원형 및 도넛형은 최종 범위 중심에서부터
		// 외부 반경까지의 거리 비율을 사용한다.
		Distance = Delta.Size2D();
		MaxDistance = static_cast<double>(Values.Radius);
		break;

	case ESkillAimShape::None:
	default:
		return false;
	}

	// 0으로 나누거나 비정상적인 비율이 생성되는 것을 방지한다.
	if (!FMath::IsFinite(Distance) || !FMath::IsFinite(MaxDistance) || MaxDistance <= 0.0)
	{
		return false;
	}

	// 범위 중심은 0, 최대 사거리 또는 외부 반경은 1이다.
	const double Ratio = Distance / MaxDistance;

	if (!FMath::IsFinite(Ratio))
	{
		return false;
	}

	// 부동소수점 오차로 인해 허용 범위를 미세하게
	// 벗어나는 경우에도 최종 결과를 0~1로 제한한다.
	OutRatio = static_cast<float>(FMath::Clamp(Ratio, 0.0, 1.0));

	return true;
}