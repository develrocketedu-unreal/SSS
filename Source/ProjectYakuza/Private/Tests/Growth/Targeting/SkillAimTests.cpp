#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Combat/Targeting/SkillAim.h"
#include "Engine/CurveTable.h"
#include "Curves/RichCurve.h"
#include "UObject/StrongObjectPtr.h"
#include <limits>

/**
 * 액티브 스킬 조준 수학 검증.
 *
 * 게임 월드 및 캐릭터를 생성하지 않고
 * 조준 수치 평가, 위치 계산, 범위 판정을 독립적으로 검증한다.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FSkillAimMathTest, "ProjectYakuza.Growth.SkillAim",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FSkillAimMathTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	// 각 계산 조건을 독립적인 자동화 테스트로 등록한다.
	const TCHAR* Cases[] =
	{
		TEXT("Evaluate"),
		TEXT("InvalidConfig"),
		TEXT("Projection"),
		TEXT("InvalidProjection"),
		TEXT("Directional"),
		TEXT("Cursor"),
		TEXT("Self"),
		TEXT("Cone"),
		TEXT("FullCircle"),
		TEXT("Line"),
		TEXT("Circle"),
		TEXT("Ring"),
		TEXT("DistanceRatio"),
		TEXT("Boundary"),
		TEXT("Preservation")
	};

	for (const TCHAR* CaseName : Cases)
	{
		OutBeautifiedNames.Add(CaseName);
		OutTestCommands.Add(CaseName);
	}
}

bool FSkillAimMathTest::RunTest(const FString& Parameters)
{
	// 모든 테스트에서 사용할 기본 부채꼴 설정
	FSkillAimValues Values;

	Values.Shape = ESkillAimShape::Cone;
	Values.Origin = ESkillAimOrigin::Caster;
	Values.Range = 800.0f;
	Values.Angle = 60.0f;
	Values.Radius = 500.0f;
	Values.InnerRadius = 200.0f;
	Values.Width = 200.0f;
	Values.bClampToRange = true;

	// 월드 원점에서 X축 양의 방향을 바라보는 상태
	const FVector Caster = FVector::ZeroVector;

	FSkillAimResult Aim;

	Aim.CasterLocation = Caster;
	Aim.Origin = Caster;
	Aim.Direction = FVector::ForwardVector;
	Aim.TargetLocation = FVector(800.0, 0.0, 0.0);
	Aim.Distance = 800.0f;

	// 위치 비교에 사용할 허용 오차
	constexpr double PositionTolerance = 1.0e-4;

	// 1. 강화 단계별 CurveTable 수치 평가
	if (Parameters == TEXT("Evaluate"))
	{
		// 실제 게임 데이터에 영향을 주지 않는 임시 CurveTable
		TStrongObjectPtr<UCurveTable> Table(NewObject<UCurveTable>());

		if (!TestNotNull(TEXT("테스트 CurveTable 생성"), Table.Get()))
		{
			return false;
		}

		const FName RangeName(TEXT("TestRange"));
		const FName AngleName(TEXT("TestAngle"));

		// 강화 단계별 사거리
		{
			FRichCurve& Curve = Table->AddRichCurve(RangeName);

			Curve.AddKey(1.0f, 800.0f);
			Curve.AddKey(2.0f, 900.0f);
			Curve.AddKey(3.0f, 1000.0f);
		}

		// 강화 단계별 부채꼴 전체 각도
		{
			FRichCurve& Curve = Table->AddRichCurve(AngleName);

			Curve.AddKey(1.0f, 40.0f);
			Curve.AddKey(2.0f, 50.0f);
			Curve.AddKey(3.0f, 60.0f);
		}

		FSkillAimConfig Config;

		Config.Shape = ESkillAimShape::Cone;
		Config.Origin = ESkillAimOrigin::Caster;

		// FScalableFloat의 기본 배율을 1로 지정한다.
		Config.Range = FScalableFloat(1.0f);
		Config.Range.Curve.CurveTable = Table.Get();
		Config.Range.Curve.RowName = RangeName;

		Config.Angle = FScalableFloat(1.0f);
		Config.Angle.Curve.CurveTable = Table.Get();
		Config.Angle.Curve.RowName = AngleName;

		const float ExpectedRanges[] =
		{
			800.0f, 900.0f, 1000.0f
		};

		const float ExpectedAngles[] =
		{
			40.0f, 50.0f, 60.0f
		};

		for (int32 Rank = 1; Rank <= 3; ++Rank)
		{
			FSkillAimValues Result;

			if (!TestTrue(TEXT("강화 단계별 조준 수치 평가"), SkillAim::TryEvaluate(Config, Rank, Result)))
			{
				return false;
			}

			TestEqual(TEXT("강화 단계별 사거리"), Result.Range, ExpectedRanges[Rank - 1]);

			TestEqual(TEXT("강화 단계별 확산각"), Result.Angle, ExpectedAngles[Rank - 1]);

			AddInfo(FString::Printf(TEXT("[SkillAim] Rank=%d | Range=%.1f | Angle=%.1f"),
				Rank, Result.Range, Result.Angle));
		}

		return !HasAnyErrors();
	}

	// 2. 잘못된 강화 단계 및 범위 설정 차단
	if (Parameters == TEXT("InvalidConfig"))
	{
		FSkillAimConfig Config;

		Config.Shape = ESkillAimShape::Cone;
		Config.Range = FScalableFloat(800.0f);
		Config.Angle = FScalableFloat(60.0f);

		FSkillAimValues Result;

		TestFalse(TEXT("0단계 차단"), SkillAim::TryEvaluate(Config, 0, Result));

		TestFalse(TEXT("음수 단계 차단"), SkillAim::TryEvaluate(Config, -1, Result));

		Config.Angle = FScalableFloat(361.0f);

		TestFalse(TEXT("360도 초과 차단"), SkillAim::TryEvaluate(Config, 1, Result));

		Config.Angle = FScalableFloat(0.0f);

		TestFalse(TEXT("0도 부채꼴 차단"), SkillAim::TryEvaluate(Config, 1, Result));

		Config.Angle = FScalableFloat(60.0f);
		Config.Range = FScalableFloat(-100.0f);

		TestFalse(TEXT("음수 사거리 차단"), SkillAim::TryEvaluate(Config, 1, Result));

		Config.Range = FScalableFloat(std::numeric_limits<float>::quiet_NaN());

		TestFalse(TEXT("NaN 사거리 차단"), SkillAim::TryEvaluate(Config, 1, Result));

		Config.Range = FScalableFloat(800.0f);
		Config.Shape = ESkillAimShape::Ring;

		Config.Radius = FScalableFloat(300.0f);
		Config.InnerRadius = FScalableFloat(300.0f);

		TestFalse(TEXT("동일한 내부 및 외부 반경 차단"), SkillAim::TryEvaluate(Config, 1, Result));

		Config.Shape = ESkillAimShape::Line;
		Config.Width = FScalableFloat(0.0f);

		TestFalse(TEXT("0 폭 직선 범위 차단"), SkillAim::TryEvaluate(Config, 1, Result));

		Config.Shape = ESkillAimShape::None;

		TestFalse(TEXT("조준 형태 미지정 차단"), SkillAim::TryEvaluate(Config, 1, Result));

		return !HasAnyErrors();
	}

	// 3. 정상적인 광선과 지면의 교차점 계산
	if (Parameters == TEXT("Projection"))
	{
		FVector Point = FVector::ZeroVector;

		TestTrue(TEXT("수직 광선 투영"), SkillAim::TryProjectToPlane(FVector(100.0, 200.0, 1000.0),
				FVector(0.0, 0.0, -1.0), 0.0, Point));

		TestTrue(TEXT("수직 광선 교차 위치"), Point.Equals(FVector(100.0, 200.0, 0.0),
				PositionTolerance));

		// 방향 벡터가 정규화되지 않은 경우도 검증한다.
		TestTrue(TEXT("대각선 광선 투영"), SkillAim::TryProjectToPlane(FVector(0.0, 0.0, 1000.0),
				FVector(1.0, 0.0, -1.0), 0.0, Point));

		TestTrue(TEXT("대각선 광선 교차 위치"), Point.Equals(FVector(1000.0, 0.0, 0.0),
				PositionTolerance));

		TestTrue(TEXT("높이가 다른 평면 투영"), SkillAim::TryProjectToPlane(FVector(0.0, 0.0, 1000.0),
				FVector(0.0, 0.0, -1.0), 200.0, Point));

		TestTrue(TEXT("입력한 평면 높이 유지"),
			Point.Equals(FVector(0.0, 0.0, 200.0), PositionTolerance));

		return !HasAnyErrors();
	}

	// 4. 정상적인 교차점을 만들 수 없는 광선 차단
	if (Parameters == TEXT("InvalidProjection"))
	{
		const FVector Origin(0.0, 0.0, 1000.0);

		FVector Point = FVector::ZeroVector;

		TestFalse(TEXT("평면과 평행한 광선"), SkillAim::TryProjectToPlane(Origin,
			FVector::ForwardVector, 0.0, Point));

		TestFalse(TEXT("영벡터 광선 차단"), SkillAim::TryProjectToPlane(Origin,
			FVector::ZeroVector, 0.0, Point));

		TestFalse(TEXT("반대 방향 광선 차단"), SkillAim::TryProjectToPlane(Origin,
			FVector::UpVector, 0.0, Point));

		TestFalse(TEXT("비정상적인 평면 높이 차단"), SkillAim::TryProjectToPlane(Origin,
				-FVector::UpVector, std::numeric_limits<double>::infinity(), Point));

		return !HasAnyErrors();
	}

	// 5. 방향형 스킬은 커서 거리와 관계없이 최대 사거리를 사용한다.
	if (Parameters == TEXT("Directional"))
	{
		FSkillAimResult Result;

		TestTrue(TEXT("대각선 부채꼴 조준"),
			SkillAim::TryResolveAim(Values, Caster, FVector(300.0, 400.0, 100.0), Result));

		TestTrue(TEXT("높이 차이를 제외한 수평 방향"),
			Result.Direction.Equals(FVector(0.6, 0.8, 0.0), PositionTolerance));

		TestTrue(TEXT("최대 사거리 끝점"),
			Result.TargetLocation.Equals(FVector(480.0, 640.0, 0.0), PositionTolerance));

		TestEqual(TEXT("최대 사거리 유지"), Result.Distance, 800.0f);

		TestFalse(TEXT("방향 없는 부채꼴 차단"),
			SkillAim::TryResolveAim(Values, Caster, Caster, Result));

		Values.Shape = ESkillAimShape::Line;

		TestTrue(TEXT("직선형 조준"),
			SkillAim::TryResolveAim(Values, Caster, FVector(0.0, -200.0, 0.0), Result));

		TestTrue(TEXT("직선 최대 사거리 끝점"),
			Result.TargetLocation.Equals(FVector(0.0, -800.0, 0.0), PositionTolerance));

		return !HasAnyErrors();
	}

	// 6. 커서 지정형 스킬의 사거리 제한 및 보정
	if (Parameters == TEXT("Cursor"))
	{
		Values.Shape = ESkillAimShape::Circle;
		Values.Origin = ESkillAimOrigin::Cursor;

		FSkillAimResult Result;

		TestTrue(TEXT("정상 범위 위치 지정"),
			SkillAim::TryResolveAim(Values, Caster, FVector(300.0, 0.0, 50.0), Result));

		TestTrue(TEXT("범위 중심 위치 확인"),
			Result.Origin.Equals(FVector(300.0, 0.0, 0.0), PositionTolerance));

		TestFalse(TEXT("불필요한 보정 방지"), Result.bClamped);

		TestTrue(TEXT("최대 사거리 초과 위치 보정"),
			SkillAim::TryResolveAim(Values, Caster, FVector(1200.0, 0.0, 0.0), Result));

		TestTrue(TEXT("보정 여부 확인"), Result.bClamped);

		TestEqual(TEXT("보정된 최대 거리"), Result.Distance, 800.0f);

		TestTrue(TEXT("보정된 중심 위치"),
			Result.Origin.Equals(FVector(800.0, 0.0, 0.0), PositionTolerance));

		Values.bClampToRange = false;

		TestFalse(TEXT("보정 미허용 시 사거리 초과 차단"),
			SkillAim::TryResolveAim(Values, Caster, FVector(1200.0, 0.0, 0.0), Result));

		TestTrue(TEXT("커서 지정형 스킬의 자기 위치 지정 허용"),
			SkillAim::TryResolveAim(Values, Caster, Caster, Result));

		return !HasAnyErrors();
	}

	// 7. 자기 중심 스킬은 커서 위치에 영향을 받지 않는다.
	if (Parameters == TEXT("Self"))
	{
		const FVector SelfLocation(100.0, 200.0, 50.0);

		Values.Origin = ESkillAimOrigin::Caster;
		Values.Range = 0.0f;

		for (const ESkillAimShape Shape : { ESkillAimShape::Circle, ESkillAimShape::Ring })
		{
			Values.Shape = Shape;

			FSkillAimResult Result;

			TestTrue(TEXT("자기 중심 범위 계산"),
				SkillAim::TryResolveAim(Values, SelfLocation, FVector(5000.0, 0.0, 0.0), Result));

			TestTrue(TEXT("시전자 중심 유지"), Result.Origin.Equals(SelfLocation, PositionTolerance));

			TestTrue(TEXT("자기 중심 목표 위치 유지"), Result.TargetLocation.Equals(SelfLocation, PositionTolerance));

			TestTrue(TEXT("조준 방향 불필요"), Result.Direction.IsNearlyZero());

			TestEqual(TEXT("목표 거리 0"), Result.Distance, 0.0f);
		}

		return !HasAnyErrors();
	}

	// 8. 부채꼴 범위의 각도 및 사거리 검증
	if (Parameters == TEXT("Cone"))
	{
		// 전체 확산각 60도이므로 좌우 30도까지 포함한다.
		const auto PointAtAngle = [](double Angle)
		{
			return FVector::ForwardVector.RotateAngleAxis(Angle, FVector::UpVector) * 500.0;
		};

		TestTrue(TEXT("정면 적중"), SkillAim::IsPointInside(Values, Aim, PointAtAngle(0.0)));

		TestTrue(TEXT("좌측 경계 적중"), SkillAim::IsPointInside(Values, Aim, PointAtAngle(-30.0)));

		TestTrue(TEXT("우측 경계 적중"), SkillAim::IsPointInside(Values, Aim, PointAtAngle(30.0)));

		TestFalse(TEXT("각도 초과 대상 제외"), SkillAim::IsPointInside(Values, Aim, PointAtAngle(31.0)));

		TestFalse(TEXT("후방 대상 제외"), SkillAim::IsPointInside(Values, Aim, PointAtAngle(180.0)));

		TestTrue(TEXT("최대 사거리 경계 포함"),
			SkillAim::IsPointInside(Values, Aim, FVector(800.0, 0.0, 0.0)));

		TestFalse(TEXT("최대 사거리 초과 제외"),
			SkillAim::IsPointInside(Values, Aim, FVector(801.0, 0.0, 0.0)));

		TestTrue(TEXT("범위 시작점 포함"), SkillAim::IsPointInside(Values, Aim, Caster));

		// 180도를 초과하는 부채꼴의 후방 일부가 포함되는지 확인한다.
		Values.Angle = 270.0f;

		TestTrue(TEXT("270도 부채꼴 내부"), SkillAim::IsPointInside(Values, Aim, PointAtAngle(120.0)));

		TestFalse(TEXT("270도 부채꼴 외부"), SkillAim::IsPointInside(Values, Aim, PointAtAngle(150.0)));

		return !HasAnyErrors();
	}

	// 9. 360도 부채꼴은 모든 방향을 포함한다.
	if (Parameters == TEXT("FullCircle"))
	{
		Values.Angle = 360.0f;

		// 1도 간격으로 360개 방향의 적중 여부를 검증한다.
		for (int32 Angle = 0; Angle < 360; ++Angle)
		{
			const FVector Point = FVector::ForwardVector.RotateAngleAxis(static_cast<double>(Angle),
					FVector::UpVector) * 500.0;

			TestTrue(FString::Printf(TEXT("전방위 %d도 적중"), Angle),
				SkillAim::IsPointInside(Values, Aim, Point));
		}

		TestFalse(TEXT("전방위 사거리 초과 대상 제외"),
			SkillAim::IsPointInside(Values, Aim, FVector(-801.0, 0.0, 0.0)));

		return !HasAnyErrors();
	}

	// 10. 직선 범위의 전방 거리 및 좌우 폭 검사
	if (Parameters == TEXT("Line"))
	{
		Values.Shape = ESkillAimShape::Line;

		TestTrue(TEXT("직선 중앙 적중"),
			SkillAim::IsPointInside(Values, Aim, FVector(400.0, 0.0, 0.0)));

		TestTrue(TEXT("좌우 경계선 포함"),
			SkillAim::IsPointInside(Values, Aim, FVector(400.0, 100.0, 0.0)));

		TestTrue(TEXT("직선 끝 모서리 포함"),
			SkillAim::IsPointInside(Values, Aim, FVector(800.0, -100.0, 0.0)));

		TestFalse(TEXT("좌우 폭 초과 제외"),
			SkillAim::IsPointInside(Values, Aim, FVector(400.0, 101.0, 0.0)));

		TestFalse(TEXT("후방 대상 제외"),
			SkillAim::IsPointInside(Values, Aim, FVector(-1.0, 0.0, 0.0)));

		TestFalse(TEXT("전방 거리 초과 제외"),
			SkillAim::IsPointInside(Values, Aim, FVector(801.0, 0.0, 0.0)));

		return !HasAnyErrors();
	}

	// 11. 이동된 중심점을 가진 원형 범위 검사
	if (Parameters == TEXT("Circle"))
	{
		Values.Shape = ESkillAimShape::Circle;
		Values.Origin = ESkillAimOrigin::Cursor;

		Aim.Origin = FVector(1000.0, 200.0, 0.0);

		TestTrue(TEXT("원형 중심 적중"), SkillAim::IsPointInside(Values, Aim, Aim.Origin));

		TestTrue(TEXT("원형 경계 적중"),
			SkillAim::IsPointInside(Values, Aim, FVector(1500.0, 200.0, 0.0)));

		TestFalse(TEXT("원형 외부 제외"),
			SkillAim::IsPointInside(Values, Aim, FVector(1501.0, 200.0, 0.0)));

		TestTrue(TEXT("XY 평면 판정 시 높이 차이 무시"),
			SkillAim::IsPointInside(Values, Aim, FVector(1100.0, 200.0, 500.0)));

		return !HasAnyErrors();
	}

	// 12. 도넛형 내부 제외 및 내외부 경계 검사
	if (Parameters == TEXT("Ring"))
	{
		Values.Shape = ESkillAimShape::Ring;

		TestFalse(TEXT("도넛형 중심 제외"), SkillAim::IsPointInside(Values, Aim, Caster));

		TestFalse(TEXT("내부 반경 미만 제외"),
			SkillAim::IsPointInside(Values, Aim, FVector(199.0, 0.0, 0.0)));

		TestTrue(TEXT("내부 경계 포함"),
			SkillAim::IsPointInside(Values, Aim, FVector(200.0, 0.0, 0.0)));

		TestTrue(TEXT("도넛형 중간 영역 적중"),
			SkillAim::IsPointInside(Values, Aim, FVector(350.0, 0.0, 0.0)));

		TestTrue(TEXT("외부 경계 포함"),
			SkillAim::IsPointInside(Values, Aim, FVector(500.0, 0.0, 0.0)));

		TestFalse(TEXT("외부 반경 초과 제외"),
			SkillAim::IsPointInside(Values, Aim, FVector(501.0, 0.0, 0.0)));

		return !HasAnyErrors();
	}

	// 13. 중심부 및 외곽 강화에 사용할 거리 비율 검증
	if (Parameters == TEXT("DistanceRatio"))
	{
		float Ratio = -1.0f;

		TestTrue(TEXT("부채꼴 거리 비율 계산"),
			SkillAim::TryGetDistanceRatio(Values, Aim, FVector(560.0, 0.0, 0.0), Ratio));

		TestTrue(TEXT("부채꼴 외곽 70% 지점"), FMath::IsNearlyEqual(Ratio, 0.7f));

		Values.Shape = ESkillAimShape::Line;

		TestTrue(TEXT("직선 측면 대상 거리 비율 계산"),
			SkillAim::TryGetDistanceRatio(Values, Aim, FVector(400.0, 100.0, 0.0), Ratio));

		TestTrue(TEXT("측면 거리가 전방 거리 비율에 영향을 주지 않음"), FMath::IsNearlyEqual(Ratio, 0.5f));

		Values.Shape = ESkillAimShape::Circle;

		TestTrue(TEXT("원형 중심 거리 비율 계산"), SkillAim::TryGetDistanceRatio(Values, Aim, Caster, Ratio));

		TestTrue(TEXT("원형 중심 비율 0"), FMath::IsNearlyZero(Ratio));

		Values.Shape = ESkillAimShape::Ring;

		TestTrue(TEXT("도넛형 내부 경계 비율 계산"),
			SkillAim::TryGetDistanceRatio(Values, Aim, FVector(200.0, 0.0, 0.0), Ratio));

		TestTrue(TEXT("도넛형 외부 반경 기준 비율 0.4"), FMath::IsNearlyEqual(Ratio, 0.4f));

		return !HasAnyErrors();
	}

	// 14. 조준 계산으로 생성한 최대 사거리 끝점의 오차 검증
	if (Parameters == TEXT("Boundary"))
	{
		int32 FailedPoints = 0;

		// 여러 방향으로 직접 조준 결과를 계산한 후
		// 해당 끝점이 자신의 범위에 포함되는지 확인한다.
		for (int32 Angle = 0; Angle < 360; ++Angle)
		{
			const FVector Cursor =
				FVector::ForwardVector.RotateAngleAxis(static_cast<double>(Angle), FVector::UpVector) * 300.0;

			FSkillAimResult Result;

			if (!SkillAim::TryResolveAim(Values, Caster, Cursor, Result))
			{
				++FailedPoints;
				continue;
			}

			if (!SkillAim::IsPointInside(Values, Result, Result.TargetLocation))
			{
				++FailedPoints;
			}
		}

		TestEqual(TEXT("최대 사거리 끝점 판정 실패 횟수"), FailedPoints, 0);

		AddInfo(FString::Printf(TEXT("[SkillAim] Boundary | Directions=360 | Failed=%d"), FailedPoints));

		return !HasAnyErrors();
	}

	// 15. 조준 계산 실패 시 기존 출력값 보존
	if (Parameters == TEXT("Preservation"))
	{
		FSkillAimResult Result;

		Result.TargetLocation = FVector(123.0, 456.0, 789.0);
		Result.Distance = 777.0f;
		Result.bClamped = true;

		const FSkillAimResult Original = Result;

		// 방향을 계산할 수 없는 부채꼴 입력
		TestFalse(TEXT("잘못된 방향 계산 실패"),
			SkillAim::TryResolveAim(Values, Caster, Caster, Result));

		TestTrue(TEXT("기존 목표 위치 보존"),
			Result.TargetLocation.Equals(Original.TargetLocation, PositionTolerance));

		TestEqual(TEXT("기존 거리 보존"), Result.Distance, Original.Distance);

		TestEqual(TEXT("기존 사거리 보정 상태 보존"), Result.bClamped, Original.bClamped);

		// 유효하지 않은 광선 투영 시 기존 좌표 유지
		FVector Point(100.0, 200.0, 300.0);
		const FVector OriginalPoint = Point;

		TestFalse(TEXT("잘못된 광선 투영 실패"),
			SkillAim::TryProjectToPlane(Caster, FVector::ZeroVector, 0.0, Point));

		TestTrue(TEXT("기존 투영 좌표 보존"),
			Point.Equals(OriginalPoint, PositionTolerance));

		// 범위 밖 대상은 거리 비율을 변경하지 않는다.
		float Ratio = 0.75f;

		TestFalse(TEXT("범위 밖 거리 비율 계산 실패"),
			SkillAim::TryGetDistanceRatio(Values, Aim, FVector(2000.0, 0.0, 0.0), Ratio));

		TestEqual(TEXT("기존 거리 비율 보존"), Ratio, 0.75f);

		// 잘못된 설정 평가 시 기존 수치 유지
		FSkillAimConfig InvalidConfig;

		FSkillAimValues PreviousValues;
		PreviousValues.Range = 1234.0f;

		TestFalse(TEXT("잘못된 설정 평가 실패"), SkillAim::TryEvaluate(InvalidConfig, 1, PreviousValues));

		TestEqual(TEXT("기존 평가 결과 보존"), PreviousValues.Range, 1234.0f);

		return !HasAnyErrors();
	}

	// 등록되지 않은 테스트 이름은 실패로 처리한다.
	AddError(FString::Printf(TEXT("Unknown skill aim test case: %s"), *Parameters));

	return false;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR