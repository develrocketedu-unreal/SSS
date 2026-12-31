#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Combat/Targeting/AimDecal.h"
#include "Combat/Targeting/SkillAim.h"

#include <limits>

/**
 * 조준 범위 표시용 Decal 배치 계산 검증.
 *
 * 실제 SkillAim 계산 결과를 사용하여
 * 범위 형태별 위치, 회전, 투영 크기를 검증한다.
 *
 * 게임 월드 및 렌더링 환경에 의존하지 않는다.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FAimDecalTest, "ProjectYakuza.Growth.AimDecal",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FAimDecalTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TCHAR* Cases[] =
	{
		TEXT("CasterCircle"),
		TEXT("CursorCircle"),
		TEXT("Ring"),
		TEXT("Line"),
		TEXT("Cone60"),
		TEXT("Cone180"),
		TEXT("Cone270"),
		TEXT("Cone360"),
		TEXT("Rotation"),
		TEXT("ProjectionAxes"),
		TEXT("CastRange"),
		TEXT("RangeRejected"),
		TEXT("InvalidInput"),
		TEXT("Preservation")
	};

	// 각 계산 조건을 독립적인 테스트로 등록한다.
	for (const TCHAR* CaseName : Cases)
	{
		OutBeautifiedNames.Add(CaseName);
		OutTestCommands.Add(CaseName);
	}
}

bool FAimDecalTest::RunTest(const FString& Parameters)
{
	// 월드 원점에 의존하는 잘못된 계산을 검출하기 위해
	// 시전자 위치에 임의의 좌표를 적용한다.
	const FVector Caster(100.0, 200.0, 50.0);

	// 시전자 기준 전방 800cm 위치.
	const FVector Cursor = Caster + FVector(800.0, 0.0, 0.0);

	// 전체 투영 깊이 200cm에 해당한다.
	constexpr float HalfDepth = 100.0f;

	// 삼각함수 및 float 변환 과정의 오차를 허용한다.
	constexpr double Tolerance = 1.0e-4;

	// 기본 부채꼴 범위 설정.
	FSkillAimValues Values{};

	Values.Shape = ESkillAimShape::Cone;
	Values.Origin = ESkillAimOrigin::Caster;
	Values.Range = 1000.0f;
	Values.Angle = 60.0f;
	Values.Radius = 500.0f;
	Values.InnerRadius = 200.0f;
	Values.Width = 200.0f;
	Values.bClampToRange = true;

	FSkillAimResult Aim{};

	FAimDecalPlacement Placement{};

	// 기존 SkillAim에서 실제 조준 결과를 계산한 후
	// 해당 결과를 Decal 배치 계산에 전달한다.
	const auto BuildEffect = [&](const FVector& CursorLocation)
	{
		if (!TestTrue(TEXT("실제 조준 결과 계산"),
			SkillAim::TryResolveAim(Values, Caster, CursorLocation, Aim)))
		{
			return false;
		}

		return TestTrue(TEXT("Decal 배치 계산 성공"),
			AimDecal::TryBuildEffect(Values, Aim, HalfDepth, Placement));
	};

	// 모든 도형에서 공통으로 검사하는 배치 결과.
	const auto VerifyPlacement = [&](const FVector& ExpectedLocation, const FVector& ExpectedSize, double ExpectedOffset)
	{
		TestTrue(TEXT("Decal 중심 위치 일치"),
			Placement.Location.Equals(ExpectedLocation, Tolerance));

		TestTrue(TEXT("Decal 투영 크기 일치"),
			Placement.DecalSize.Equals(ExpectedSize, Tolerance));

		TestTrue(TEXT("전방 중심 보정 거리 일치"),
			FMath::IsNearlyEqual(static_cast<double>(Placement.ForwardOffset), ExpectedOffset, Tolerance));

		TestTrue(TEXT("Decal 회전 정규화 확인"), Placement.Rotation.IsNormalized());
	};

	// 1. 시전자 중심 원형 범위.
	// 일반 공격 사거리 표시에도 동일한 계산을 사용한다.
	if (Parameters == TEXT("CasterCircle"))
	{
		Values.Shape = ESkillAimShape::Circle;

		// 시전자 중심 범위는 커서 방향이 없어도 동작해야 한다.
		if (!BuildEffect(Caster))
		{
			return false;
		}

		VerifyPlacement(Caster, FVector(100.0, 500.0, 500.0), 0.0);

		TestTrue(TEXT("시전자와 효과 중심 일치"), Placement.Location.Equals(Aim.CasterLocation, Tolerance));

		return !HasAnyErrors();
	}

	// 2. 커서 지정형 원형 범위.
	// 최대 시전 사거리를 초과한 경우 기존 보정 결과를 사용한다.
	if (Parameters == TEXT("CursorCircle"))
	{
		Values.Shape = ESkillAimShape::Circle;
		Values.Origin = ESkillAimOrigin::Cursor;
		Values.Radius = 250.0f;

		// 사거리 내부에 존재하는 커서 위치.
		if (!BuildEffect(Cursor))
		{
			return false;
		}

		VerifyPlacement(FVector(900.0, 200.0, 50.0), FVector(100.0, 250.0, 250.0), 0.0);

		TestFalse(TEXT("사거리 내부 위치 보정 없음"), Aim.bClamped);

		// 최대 사거리를 500cm 초과한 커서 위치.
		const FVector FarCursor = Caster + FVector(1500.0, 0.0, 0.0);

		if (!BuildEffect(FarCursor))
		{
			return false;
		}

		TestTrue(TEXT("최대 사거리 보정 발생"), Aim.bClamped);

		VerifyPlacement(FVector(1100.0, 200.0, 50.0), FVector(100.0, 250.0, 250.0), 0.0);

		return !HasAnyErrors();
	}

	// 3. 도넛형의 투영 크기는 외부 반경으로 결정된다.
	// 내부 반경 변경은 SDF 머티리얼에서 처리한다.
	if (Parameters == TEXT("Ring"))
	{
		Values.Shape = ESkillAimShape::Ring;

		if (!BuildEffect(Caster))
		{
			return false;
		}

		VerifyPlacement(Caster, FVector(100.0, 500.0, 500.0), 0.0);

		const FVector PreviousSize = Placement.DecalSize;

		// 내부 구멍의 크기만 변경한다.
		Values.InnerRadius = 400.0f;

		if (!BuildEffect(Caster))
		{
			return false;
		}

		TestTrue(TEXT("내부 반경 변경 시 외부 투영 크기 유지"), Placement.DecalSize.Equals(PreviousSize, Tolerance));

		// 기존 실제 전투 판정에서는 내부 영역이 제외되어야 한다.
		TestFalse(TEXT("도넛 중앙 영역 판정 제외"), SkillAim::IsPointInside(Values, Aim, Caster));

		TestTrue(TEXT("도넛 유효 영역 판정"), SkillAim::IsPointInside(Values, Aim, Caster + FVector(450.0, 0.0, 0.0)));

		return !HasAnyErrors();
	}

	// 4. 직선 범위는 전체 사거리의 절반만큼
	// 투영 박스 중심을 전방으로 이동한다.
	if (Parameters == TEXT("Line"))
	{
		Values.Shape = ESkillAimShape::Line;

		if (!BuildEffect(Cursor))
		{
			return false;
		}

		VerifyPlacement(FVector(600.0, 200.0, 50.0), FVector(100.0, 100.0, 500.0), 500.0);

		// 실제 Decal 로컬 Z축을 이용하여
		// 투영 박스의 시작점과 끝점을 복원한다.
		const FVector Forward = Placement.Rotation.GetAxisZ();

		const FVector Start = Placement.Location - Forward * Placement.DecalSize.Z;

		const FVector End = Placement.Location + Forward * Placement.DecalSize.Z;

		TestTrue(TEXT("직선 시작점이 시전자 위치와 일치"), Start.Equals(Caster, Tolerance));

		TestTrue(TEXT("직선 끝점이 실제 최대 사거리와 일치"), End.Equals(Aim.TargetLocation, Tolerance));

		return !HasAnyErrors();
	}

	// 5~8. 부채꼴 각도별 최소 투영 영역 검증.
	if (Parameters == TEXT("Cone60")
		|| Parameters == TEXT("Cone180")
		|| Parameters == TEXT("Cone270")
		|| Parameters == TEXT("Cone360"))
	{
		double ExpectedHalfWidth = 0.0;
		double ExpectedHalfLength = 0.0;
		double ExpectedOffset = 0.0;

		if (Parameters == TEXT("Cone60"))
		{
			Values.Angle = 60.0f;

			ExpectedHalfWidth = 500.0;
			ExpectedHalfLength = 500.0;
			ExpectedOffset = 500.0;
		}
		else if (Parameters == TEXT("Cone180"))
		{
			Values.Angle = 180.0f;

			ExpectedHalfWidth = 1000.0;
			ExpectedHalfLength = 500.0;
			ExpectedOffset = 500.0;
		}
		else if (Parameters == TEXT("Cone270"))
		{
			Values.Angle = 270.0f;

			// 후방 약 707.1068cm까지 확장되는 범위.
			ExpectedHalfWidth = 1000.0;
			ExpectedHalfLength = 853.553390593;
			ExpectedOffset = 146.446609407;
		}
		else
		{
			Values.Angle = 360.0f;

			// 전방위 범위는 시전자 위치를 중심으로 한다.
			ExpectedHalfWidth = 1000.0;
			ExpectedHalfLength = 1000.0;
			ExpectedOffset = 0.0;
		}

		if (!BuildEffect(Cursor))
		{
			return false;
		}

		const FVector ExpectedLocation = Caster + FVector(ExpectedOffset, 0.0, 0.0);

		VerifyPlacement(ExpectedLocation, FVector(HalfDepth, ExpectedHalfWidth, ExpectedHalfLength), ExpectedOffset);

		// 모든 부채꼴은 실제 최대 사거리 끝점을 포함해야 한다.
		const FVector FrontEdge = Placement.Location + Placement.Rotation.GetAxisZ() * Placement.DecalSize.Z;

		TestTrue(TEXT("부채꼴 전방 경계와 실제 사거리 일치"), FrontEdge.Equals(Aim.TargetLocation, Tolerance));

		AddInfo(FString::Printf(TEXT("[AimDecal Cone] Angle=%.0f | HalfWidth=%.4f | HalfLength=%.4f | Offset=%.4f"),
			Values.Angle, Placement.DecalSize.Y, Placement.DecalSize.Z, Placement.ForwardOffset));

		return !HasAnyErrors();
	}

	// 9. 다양한 수평 방향에서 직선형 Decal의
	// 위치와 회전이 실제 조준 방향을 따라가는지 검사한다.
	if (Parameters == TEXT("Rotation"))
	{
		Values.Shape = ESkillAimShape::Line;

		const FVector Directions[] =
		{
			FVector(1.0, 0.0, 0.0),
			FVector(-1.0, 0.0, 0.0),
			FVector(0.0, 1.0, 0.0),
			FVector(0.0, -1.0, 0.0),

			FVector(1.0, 1.0, 0.0),
			FVector(1.0, -1.0, 0.0),
			FVector(-1.0, 1.0, 0.0),
			FVector(-1.0, -1.0, 0.0)
		};

		for (const FVector& Direction : Directions)
		{
			const FVector Forward = Direction.GetSafeNormal2D();

			const FVector Target = Caster + Forward * 800.0;

			if (!BuildEffect(Target))
			{
				return false;
			}

			const FVector ExpectedLocation = Caster + Forward * 500.0;

			VerifyPlacement(ExpectedLocation, FVector(100.0, 100.0, 500.0), 500.0);

			TestTrue(TEXT("회전 이후 조준 방향 일치"), Placement.Rotation.GetAxisZ().Equals(Forward, Tolerance));
		}

		AddInfo(TEXT("[AimDecal Rotation] Directions=8"));

		return !HasAnyErrors();
	}

	// 10. UE Decal의 로컬 좌표축이
	// 프로젝트의 조준 방향 규칙과 일치하는지 검사한다.
	if (Parameters == TEXT("ProjectionAxes"))
	{
		const FVector Diagonal = FVector(1.0, 1.0, 0.0).GetSafeNormal2D();

		if (!BuildEffect(Caster + Diagonal * 800.0))
		{
			return false;
		}

		const FVector AxisX = Placement.Rotation.GetAxisX();
		const FVector AxisY = Placement.Rotation.GetAxisY();
		const FVector AxisZ = Placement.Rotation.GetAxisZ();

		// 조준 방향을 기준으로 한 오른쪽 방향.
		const FVector ExpectedRight = FVector::CrossProduct(FVector::UpVector, Diagonal);

		TestTrue(TEXT("로컬 X축은 지면 아래 방향"), AxisX.Equals(FVector::DownVector, Tolerance));

		TestTrue(TEXT("로컬 Y축은 조준 우측 방향"), AxisY.Equals(ExpectedRight, Tolerance));

		TestTrue(TEXT("로컬 Z축은 조준 전방 방향"), AxisZ.Equals(Diagonal, Tolerance));

		// 세 축이 서로 직교하는지 확인한다.
		TestTrue(TEXT("X축과 Y축 직교"), FMath::IsNearlyZero(FVector::DotProduct(AxisX, AxisY), Tolerance));

		TestTrue(TEXT("Y축과 Z축 직교"), FMath::IsNearlyZero(FVector::DotProduct(AxisY, AxisZ), Tolerance));

		TestTrue(TEXT("Z축과 X축 직교"), FMath::IsNearlyZero(FVector::DotProduct(AxisZ, AxisX), Tolerance));

		return !HasAnyErrors();
	}

	// 11. 커서 지정형 스킬의 효과 위치와
	// 시전자 중심 최대 사거리 표시를 구분한다.
	if (Parameters == TEXT("CastRange"))
	{
		Values.Origin = ESkillAimOrigin::Cursor;
		Values.Radius = 250.0f;
		Values.InnerRadius = 100.0f;

		const ESkillAimShape Shapes[] =
		{
			ESkillAimShape::Circle,
			ESkillAimShape::Ring
		};

		for (const ESkillAimShape Shape : Shapes)
		{
			Values.Shape = Shape;

			if (!BuildEffect(Cursor))
			{
				return false;
			}

			// 실제 효과는 커서 위치에서 발생한다.
			VerifyPlacement(Cursor, FVector(100.0, 250.0, 250.0), 0.0);

			// 보조 사거리는 플레이어 위치를 중심으로 표시한다.
			if (!TestTrue(TEXT("최대 시전 사거리 계산 성공"), AimDecal::TryBuildRange(Values, Aim, HalfDepth, Placement)))
			{
				return false;
			}

			VerifyPlacement(Caster, FVector(100.0, 1000.0, 1000.0), 0.0);
		}

		return !HasAnyErrors();
	}

	// 12. 시전자 중심 스킬에는 별도의
	// 최대 시전 사거리 표시가 생성되지 않아야 한다.
	if (Parameters == TEXT("RangeRejected"))
	{
		const ESkillAimShape Shapes[] =
		{
			ESkillAimShape::Circle,
			ESkillAimShape::Ring,
			ESkillAimShape::Line,
			ESkillAimShape::Cone
		};

		for (const ESkillAimShape Shape : Shapes)
		{
			Values.Shape = Shape;
			Values.Origin = ESkillAimOrigin::Caster;

			// 정상적인 효과 범위 계산이 가능한지 먼저 확인한다.
			if (!BuildEffect(Cursor))
			{
				return false;
			}

			TestFalse(TEXT("시전자 중심 범위의 보조 사거리 차단"),
				AimDecal::TryBuildRange(Values, Aim, HalfDepth, Placement));
		}

		return !HasAnyErrors();
	}

	// 13. 잘못된 투영 크기, 좌표 및 방향을 차단한다.
	if (Parameters == TEXT("InvalidInput"))
	{
		if (!BuildEffect(Cursor))
		{
			return false;
		}

		const float InvalidDepths[] =
		{
			0.0f,
			-100.0f,
			std::numeric_limits<float>::quiet_NaN(),
			std::numeric_limits<float>::infinity()
		};

		for (const float InvalidDepth : InvalidDepths)
		{
			TestFalse(TEXT("비정상 투영 깊이 차단"), AimDecal::TryBuildEffect(Values, Aim, InvalidDepth, Placement));
		}

		// 방향이 필수인 부채꼴에서 영벡터를 차단한다.
		FSkillAimResult InvalidAim = Aim;
		InvalidAim.Direction = FVector::ZeroVector;

		TestFalse(TEXT("부채꼴 영벡터 차단"), AimDecal::TryBuildEffect(Values, InvalidAim, HalfDepth, Placement));

		// 수직 방향은 수평 정규화 이후 영벡터가 된다.
		InvalidAim.Direction = FVector::UpVector;

		TestFalse(TEXT("수직 방향 차단"), AimDecal::TryBuildEffect(Values, InvalidAim, HalfDepth, Placement));

		// 비정상적인 월드 좌표 차단.
		InvalidAim = Aim;
		InvalidAim.Origin.X = std::numeric_limits<double>::quiet_NaN();

		TestFalse(TEXT("NaN 위치 차단"), AimDecal::TryBuildEffect(Values, InvalidAim, HalfDepth, Placement));

		// 기존 SkillAim의 각도 유효성 검사 재사용 여부.
		Values.Angle = 361.0f;

		TestFalse(TEXT("360도 초과 각도 차단"), AimDecal::TryBuildEffect(Values, Aim, HalfDepth, Placement));

		// 지원하지 않는 범위 형태 차단.
		Values.Angle = 60.0f;
		Values.Shape = ESkillAimShape::None;

		TestFalse(TEXT("None 범위 차단"), AimDecal::TryBuildEffect(Values, Aim, HalfDepth, Placement));

		return !HasAnyErrors();
	}

	// 14. 계산 실패 시 기존 정상 배치 정보가
	// 부분적으로 변경되거나 초기화되지 않아야 한다.
	if (Parameters == TEXT("Preservation"))
	{
		if (!BuildEffect(Cursor))
		{
			return false;
		}

		// 이전 정상 계산 결과를 보관한다.
		const FAimDecalPlacement Previous = Placement;

		const auto VerifyPreserved = [&]()
		{
			TestTrue(TEXT("실패 시 위치 보존"), Placement.Location.Equals(Previous.Location, Tolerance));

			TestTrue(TEXT("실패 시 회전 보존"), Placement.Rotation.Equals(Previous.Rotation, Tolerance));

			TestTrue(TEXT("실패 시 투영 크기 보존"), Placement.DecalSize.Equals(Previous.DecalSize, Tolerance));

			TestEqual(TEXT("실패 시 중심 보정 거리 보존"), Placement.ForwardOffset, Previous.ForwardOffset);
		};

		// 유효하지 않은 투영 깊이.
		TestFalse(TEXT("투영 깊이 오류로 계산 실패"), AimDecal::TryBuildEffect(Values, Aim, -1.0f, Placement));

		VerifyPreserved();

		// 유효하지 않은 조준 방향.
		FSkillAimResult InvalidAim = Aim;
		InvalidAim.Direction = FVector::ZeroVector;

		TestFalse(TEXT("조준 방향 오류로 계산 실패"), AimDecal::TryBuildEffect(Values, InvalidAim, HalfDepth, Placement));

		VerifyPreserved();

		// 시전자 중심 범위는 보조 사거리가 필요하지 않다.
		TestFalse(TEXT("보조 사거리 계산 거부"), AimDecal::TryBuildRange(Values, Aim, HalfDepth, Placement));

		VerifyPreserved();

		// 커서 지정형에서도 잘못된 시전자 위치를 차단한다.
		Values.Shape = ESkillAimShape::Circle;
		Values.Origin = ESkillAimOrigin::Cursor;

		InvalidAim = Aim;
		InvalidAim.CasterLocation.X = std::numeric_limits<double>::infinity();

		TestFalse(TEXT("비정상 시전자 위치로 보조 사거리 계산 실패"), AimDecal::TryBuildRange(Values, InvalidAim, HalfDepth, Placement));

		VerifyPreserved();

		return !HasAnyErrors();
	}

	// 등록된 테스트 이름과 실제 실행 분기가 일치하지 않으면 실패한다.
	AddError(FString::Printf(TEXT("지원하지 않는 Decal 배치 테스트 조건: %s"), *Parameters));

	return false;
}

#endif