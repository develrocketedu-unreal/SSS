#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "WeaponModTestHelpers.h"
#include "Misc/AutomationTest.h"
#include "Growth/WeaponModTypes.h"
#include "Engine/CurveTable.h"
#include "Curves/RichCurve.h"
#include "UObject/StrongObjectPtr.h"
#include <limits>

/**
 * 무기 개조 증강의 강화 단계별 수치 계산을 검증한다.
 *
 * 고정값과 CurveTable 기반 수치가 함께 설정된 경우에도
 * 각 강화 단계에 맞는 최종 결과가 반환되어야 한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModRankEvaluationTest, "ProjectYakuza.Growth.WeaponMod.RankEvaluation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModRankEvaluationTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	// 1. 아무런 무기 개조 수치가 설정되지 않은 경우
	// 기존 무기의 성능을 변경하지 않아야 한다.
	{
		FWeaponModRow Row;
		FWeaponMods Result;

		bPassed &= TestTrue(TEXT("기본 무기 개조 수치 계산 성공"), Row.Evaluate(1, Result));

		bPassed &= TestEqual(TEXT("기본 추가 탄환 수"), Result.ExtraProjectiles, 0);
		bPassed &= TestEqual(TEXT("기본 확산각"), Result.SpreadAngle, 0.0f);
		bPassed &= TestEqual(TEXT("기본 피해량 배율"), Result.DamageMultiplier, 1.0f);
		bPassed &= TestEqual(TEXT("기본 탄속 배율"), Result.SpeedMultiplier, 1.0f);
		bPassed &= TestEqual(TEXT("기본 사거리 배율"), Result.RangeMultiplier, 1.0f);
		bPassed &= TestEqual(TEXT("기본 충돌 반경 배율"), Result.RadiusMultiplier, 1.0f);
		bPassed &= TestEqual(TEXT("기본 관통 횟수"), Result.PierceCount, 0);
	}

	// 2. 실제 프로젝트 에셋에 의존하지 않도록
	// 강화 단계별 수치를 가진 임시 CurveTable을 생성한다.
	TStrongObjectPtr<UCurveTable> CurveTable(NewObject<UCurveTable>());

	if (!TestNotNull(TEXT("강화 단계 테스트 CurveTable 생성"), CurveTable.Get()))
	{
		return false;
	}

	const FName ExtraName(TEXT("Test_ExtraProjectiles"));
	const FName DamageName(TEXT("Test_DamageMultiplier"));

	// 강화 단계에 따라 추가 탄환 수가 증가한다.
	{
		FRichCurve& Curve = CurveTable->AddRichCurve(ExtraName);

		Curve.AddKey(1.0f, 2.0f);
		Curve.AddKey(2.0f, 4.0f);
		Curve.AddKey(3.0f, 6.0f);
	}

	// 피해량은 FScalableFloat 기본값에 곱해지는
	// 강화 단계별 커브 배율을 설정한다.
	{
		FRichCurve& Curve = CurveTable->AddRichCurve(DamageName);

		Curve.AddKey(1.0f, 1.0f);
		Curve.AddKey(2.0f, 1.25f);
		Curve.AddKey(3.0f, 1.5f);
	}

	// 3. 고정값과 CurveTable 기반 수치를 함께 설정한다.
	FWeaponModRow Row;

	// 추가 탄환 수는 강화 단계별 커브 값을 그대로 사용한다.
	Row.ExtraProjectiles.Value = 1.0f;
	Row.ExtraProjectiles.Curve.CurveTable = CurveTable.Get();
	Row.ExtraProjectiles.Curve.RowName = ExtraName;

	// 기본 피해량 배율에 강화 단계별 커브 값을 곱한다.
	Row.DamageMultiplier.Value = 0.5f;
	Row.DamageMultiplier.Curve.CurveTable = CurveTable.Get();
	Row.DamageMultiplier.Curve.RowName = DamageName;

	// 나머지 수치는 강화 단계와 관계없이 고정값을 사용한다.
	Row.SpreadAngle.Value = 60.0f;
	Row.SpeedMultiplier.Value = 1.25f;
	Row.RangeMultiplier.Value = 0.75f;
	Row.RadiusMultiplier.Value = 1.5f;
	Row.PierceCount.Value = 1.0f;

	// 4. 각 강화 단계의 예상 결과를 검증한다.
	// 동일한 출력 객체를 재사용하여 이전 단계의 수치가
	// 누적되거나 남아 있는 문제도 함께 확인한다.
	FWeaponMods Result;

	const auto VerifyRank = [this, &Row, &Result, &bPassed](int32 Rank, int32 ExpectedExtra, float ExpectedDamage)
	{
		const FString Label = FString::Printf(TEXT("%d단계"), Rank);

		// 계산에 실패한 경우 이전 결과와 비교하지 않는다.
		if (!TestTrue(Label + TEXT(" 계산 성공"), Row.Evaluate(Rank, Result)))
		{
			bPassed = false;

			return;
		}

		// 강화 단계에 따라 변경되는 수치를 검증한다.
		bPassed &= TestEqual(Label + TEXT(" 추가 탄환 수"), Result.ExtraProjectiles, ExpectedExtra);

		bPassed &= TestEqual(Label + TEXT(" 피해량 배율"), Result.DamageMultiplier, ExpectedDamage);

		// 고정값은 강화 단계가 변경되어도 유지되어야 한다.
		bPassed &= TestEqual(Label + TEXT(" 확산각"), Result.SpreadAngle, 60.0f);
		bPassed &= TestEqual(Label + TEXT(" 탄속 배율"), Result.SpeedMultiplier, 1.25f);
		bPassed &= TestEqual(Label + TEXT(" 사거리 배율"), Result.RangeMultiplier, 0.75f);
		bPassed &= TestEqual(Label + TEXT(" 충돌 반경 배율"), Result.RadiusMultiplier, 1.5f);
		bPassed &= TestEqual(Label + TEXT(" 관통 횟수"), Result.PierceCount, 1);

		AddInfo(FString::Printf(TEXT("[WeaponModRankEvaluation] Rank=%d | Extra=%d | Damage=%.3f"),
			Rank, Result.ExtraProjectiles, Result.DamageMultiplier));
	};

	// 정상적인 강화 단계를 순서대로 검증한다.
	VerifyRank(1, 2, 0.5f);
	VerifyRank(2, 4, 0.625f);
	VerifyRank(3, 6, 0.75f);

	// 높은 단계 계산 이후 낮은 단계를 다시 계산해도
	// 이전 강화 수치가 누적되지 않아야 한다.
	VerifyRank(1, 2, 0.5f);

	return bPassed;
}

/**
 * 잘못된 강화 단계 및 무기 개조 수치의 적용을 차단한다.
 *
 * 계산 도중 오류가 발생하더라도 기존에 정상적으로
 * 계산된 무기 개조 결과가 변경되지 않아야 한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModInvalidEvaluationTest, "ProjectYakuza.Growth.WeaponMod.InvalidEvaluation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModInvalidEvaluationTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;
	int32 CaseCount = 0;

	// 계산 실패 시 기존 결과가 유지되는지 확인하기 위해
	// 기본값과 구분되는 임의의 정상 수치를 설정한다.
	FWeaponMods Original;

	Original.ExtraProjectiles = 4;
	Original.SpreadAngle = 90.0f;
	Original.DamageMultiplier = 1.5f;
	Original.SpeedMultiplier = 1.25f;
	Original.RangeMultiplier = 2.0f;
	Original.RadiusMultiplier = 1.75f;
	Original.PierceCount = 3;

	// 계산 실패 여부와 기존 출력 데이터의 보존 여부를 검사한다.
	const auto VerifyFailure = [this, &bPassed, &CaseCount, &Original](const TCHAR* CaseName, const FWeaponModRow& Row, int32 Rank)
	{
		FWeaponMods Result = Original;

		bPassed &= TestFalse(FString::Printf(TEXT("%s - 계산 실패"), CaseName), Row.Evaluate(Rank, Result));

		// 일부 필드만 변경되는 문제까지 확인한다.
		const bool bUnchanged =
			Result.ExtraProjectiles == Original.ExtraProjectiles
			&& Result.SpreadAngle == Original.SpreadAngle
			&& Result.DamageMultiplier == Original.DamageMultiplier
			&& Result.SpeedMultiplier == Original.SpeedMultiplier
			&& Result.RangeMultiplier == Original.RangeMultiplier
			&& Result.RadiusMultiplier == Original.RadiusMultiplier
			&& Result.PierceCount == Original.PierceCount;

		bPassed &= TestTrue(FString::Printf(TEXT("%s - 기존 출력값 보존"), CaseName), bUnchanged);

		++CaseCount;
	};

	// 1. 강화 단계는 1 이상이어야 한다.
	{
		FWeaponModRow Row;

		VerifyFailure(TEXT("0단계 차단"), Row, 0);
		VerifyFailure(TEXT("음수 단계 차단"), Row, -1);
	}

	// 2. 추가 탄환 수에 소수점이 포함되면 안 된다.
	{
		FWeaponModRow Row;

		Row.ExtraProjectiles.Value = 2.5f;

		VerifyFailure(TEXT("소수점 추가 탄환 차단"), Row, 1);
	}

	// 3. 관통 횟수에 음수를 허용하지 않는다.
	{
		FWeaponModRow Row;

		Row.PierceCount.Value = -1.0f;

		VerifyFailure(TEXT("음수 관통 횟수 차단"), Row, 1);
	}

	// 4. int32로 변환할 수 없는 수치를 차단한다.
	{
		FWeaponModRow Row;

		Row.ExtraProjectiles.Value = 2147483648.0f;

		VerifyFailure(TEXT("int32 범위 초과 차단"), Row, 1);
	}

	// 5. 전체 확산각은 360도를 초과할 수 없다.
	{
		FWeaponModRow Row;

		Row.SpreadAngle.Value = 361.0f;

		VerifyFailure(TEXT("확산각 범위 초과 차단"), Row, 1);
	}

	// 6. 피해량 배율은 0보다 커야 한다.
	{
		FWeaponModRow Row;

		Row.DamageMultiplier.Value = 0.0f;

		VerifyFailure(TEXT("피해량 배율 0 차단"), Row, 1);
	}

	// 7. 비정상 실수의 적용을 차단한다.
	{
		FWeaponModRow Row;

		Row.SpeedMultiplier.Value = std::numeric_limits<float>::quiet_NaN();

		VerifyFailure(TEXT("NaN 탄속 차단"), Row, 1);
	}

	// 8. 마지막 필드에서 계산에 실패하더라도
	// 앞에서 계산된 수치가 출력 데이터에 반영되면 안 된다.
	{
		FWeaponModRow Row;

		Row.ExtraProjectiles.Value = 10.0f;
		Row.DamageMultiplier.Value = 3.0f;
		Row.RadiusMultiplier.Value = -1.0f;

		VerifyFailure(TEXT("마지막 필드 오류 및 부분 적용 차단"), Row, 1);
	}

	// 9. CurveTable 없이 행 이름만 지정된 경우를 차단한다.
	{
		FWeaponModRow Row;

		Row.DamageMultiplier.Curve.RowName = FName(TEXT("MissingCurve"));

		VerifyFailure(TEXT("불완전한 커브 참조 차단"), Row, 1);
	}

	// 10. 최초 강화 단계가 정상이더라도 이후 단계에서
	// 잘못된 커브 값이 반환되면 적용을 차단한다.
	{
		TStrongObjectPtr<UCurveTable> CurveTable(
			NewObject<UCurveTable>());

		if (!TestNotNull(TEXT("비정상 강화 테스트 CurveTable 생성"), CurveTable.Get()))
		{
			return false;
		}

		const FName CurveName(TEXT("Test_InvalidRank"));

		FRichCurve& Curve = CurveTable->AddRichCurve(CurveName);

		Curve.AddKey(1.0f, 2.0f);
		Curve.AddKey(2.0f, 2.5f);

		FWeaponModRow Row;

		Row.ExtraProjectiles.Value = 1.0f;
		Row.ExtraProjectiles.Curve.CurveTable = CurveTable.Get();
		Row.ExtraProjectiles.Curve.RowName = CurveName;

		FWeaponMods Result;

		// 동일한 커브의 1단계는 정상적으로 계산되어야 한다.
		bPassed &= TestTrue(TEXT("정상적인 1단계 계산 허용"), Row.Evaluate(1, Result));

		bPassed &= TestEqual(TEXT("1단계 추가 탄환 수 확인"), Result.ExtraProjectiles, 2);

		// 2단계에서 탄환 수가 소수점이 되므로 계산을 거부해야 한다.
		VerifyFailure(TEXT("강화 이후 소수점 탄환 차단"), Row, 2);
	}

	AddInfo(FString::Printf(TEXT("[WeaponModInvalidEvaluation] Cases=%d | Passed=%s"),
		CaseCount, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 여러 무기 개조 증강의 정상적인 수치 결합을 검증한다.
 *
 * 탄환 수 및 관통 횟수는 합산하고,
 * 확산각은 최대 360도로 제한하며,
 * 각 투사체 관련 배율은 독립적으로 곱연산한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModCombineTest, "ProjectYakuza.Growth.WeaponMod.Combine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModCombineTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	// 첫 번째 무기 개조 증강을 구성한다.
	FWeaponMods First;

	First.ExtraProjectiles = 2;
	First.SpreadAngle = 30.0f;
	First.DamageMultiplier = 0.7f;
	First.SpeedMultiplier = 0.8f;
	First.RangeMultiplier = 0.5f;
	First.RadiusMultiplier = 1.5f;
	First.PierceCount = 1;

	// 두 번째 무기 개조 증강을 구성한다.
	FWeaponMods Second;

	Second.ExtraProjectiles = 4;
	Second.SpreadAngle = 60.0f;
	Second.DamageMultiplier = 1.5f;
	Second.SpeedMultiplier = 1.25f;
	Second.RangeMultiplier = 1.5f;
	Second.RadiusMultiplier = 2.0f;
	Second.PierceCount = 2;

	// 실제 결합 함수와 독립적으로 예상 결과를 지정한다.
	FWeaponMods Expected;

	Expected.ExtraProjectiles = 6;
	Expected.SpreadAngle = 90.0f;
	Expected.DamageMultiplier = 1.05f;
	Expected.SpeedMultiplier = 1.0f;
	Expected.RangeMultiplier = 0.75f;
	Expected.RadiusMultiplier = 3.0f;
	Expected.PierceCount = 3;

	// 1. 기본값에 무기 개조를 결합하면 원본 수치가 유지되어야 한다.
	FWeaponMods Result;

	bPassed &= TestTrue(TEXT("첫 번째 무기 개조 결합 성공"), Result.TryCombine(First));

	bPassed &= WeaponModTest::VerifyMods(*this, TEXT("기본값과 결합"), Result, First);

	// 2. 서로 다른 무기 개조의 수치를 결합한다.
	bPassed &= TestTrue(TEXT("두 번째 무기 개조 결합 성공"), Result.TryCombine(Second));

	bPassed &= WeaponModTest::VerifyMods(*this, TEXT("복합 무기 개조 결과"), Result, Expected);

	// 3. 기본값을 추가로 결합해도 결과는 변경되지 않아야 한다.
	bPassed &= TestTrue(TEXT("기본값 추가 결합 성공"), Result.TryCombine(FWeaponMods{}));

	bPassed &= WeaponModTest::VerifyMods(*this, TEXT("기본값 추가 후 결과 유지"), Result, Expected);

	// 4. 확산각 합산 결과가 360도를 초과하면 최대값으로 제한한다.
	FWeaponMods WideSpread;
	WideSpread.SpreadAngle = 300.0f;

	bPassed &= TestTrue(TEXT("전방위 확산각 결합 성공"), Result.TryCombine(WideSpread));

	Expected.SpreadAngle = 360.0f;

	bPassed &= WeaponModTest::VerifyMods(*this, TEXT("확산각 최대값 제한"), Result, Expected);

	AddInfo(FString::Printf(TEXT("[WeaponModCombine] Extra=%d | Spread=%.1f | Damage=%.3f | Pierce=%d"),
		Result.ExtraProjectiles, Result.SpreadAngle, Result.DamageMultiplier, Result.PierceCount));

	return bPassed;
}

/**
 * 동일한 무기 개조 증강을 서로 다른 순서로 결합해도
 * 허용 오차 범위에서 동일한 결과가 계산되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModCombineOrderTest, "ProjectYakuza.Growth.WeaponMod.CombineOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModCombineOrderTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;
	int32 CaseCount = 0;

	// 서로 다른 효과를 가진 무기 개조 3개를 준비한다.
	FWeaponMods Mods[3];

	// 다중 발사
	Mods[0].ExtraProjectiles = 2;
	Mods[0].SpreadAngle = 30.0f;
	Mods[0].DamageMultiplier = 0.7f;
	Mods[0].RangeMultiplier = 0.8f;

	// 중량 탄두
	Mods[1].DamageMultiplier = 1.5f;
	Mods[1].SpeedMultiplier = 0.8f;
	Mods[1].RadiusMultiplier = 1.5f;

	// 철갑탄
	Mods[2].DamageMultiplier = 0.9f;
	Mods[2].SpeedMultiplier = 1.25f;
	Mods[2].PierceCount = 2;

	// 실제 결합 순서와 관계없이 기대하는 최종 결과이다.
	FWeaponMods Expected;

	Expected.ExtraProjectiles = 2;
	Expected.SpreadAngle = 30.0f;
	Expected.DamageMultiplier = 0.945f;
	Expected.SpeedMultiplier = 1.0f;
	Expected.RangeMultiplier = 0.8f;
	Expected.RadiusMultiplier = 1.5f;
	Expected.PierceCount = 2;

	// 세 증강의 모든 획득 순서를 검사한다.
	const int32 Orders[6][3] =
	{
		{0, 1, 2},
		{0, 2, 1},
		{1, 0, 2},
		{1, 2, 0},
		{2, 0, 1},
		{2, 1, 0}
	};

	for (const auto& Order : Orders)
	{
		// 각 순서를 독립적으로 검증하기 위해 초기화한다.
		FWeaponMods Result;

		const FString Label = FString::Printf(TEXT("결합 순서 %d → %d → %d"), Order[0], Order[1], Order[2]);

		// 지정된 순서에 따라 무기 개조를 결합한다.
		for (const int32 Index : Order)
		{
			bPassed &= TestTrue(FString::Printf(TEXT("%s - 증강 %d 결합 성공"), *Label, Index),
				Result.TryCombine(Mods[Index]));
		}

		// 모든 결합 순서에서 동일한 예상 결과가 나와야 한다.
		bPassed &= WeaponModTest::VerifyMods(*this, *Label, Result, Expected);

		++CaseCount;
	}

	AddInfo(FString::Printf(TEXT("[WeaponModCombineOrder] Cases=%d | Passed=%s"),
		CaseCount, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 무기 개조 수치의 정수 및 실수 연산 범위를 검증한다.
 *
 * 표현 가능한 최대 정수는 허용하고,
 * 오버플로 및 0으로 감소한 배율의 적용은 차단한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModCombineOverflowTest, "ProjectYakuza.Growth.WeaponMod.CombineOverflow",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModCombineOverflowTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	// 1. int32 최대값에 정확히 도달하는 경우는 허용한다.
	{
		FWeaponMods Result;
		Result.ExtraProjectiles = MAX_int32 - 1;
		Result.PierceCount = MAX_int32 - 1;

		FWeaponMods Incoming;
		Incoming.ExtraProjectiles = 1;
		Incoming.PierceCount = 1;

		bPassed &= TestTrue(TEXT("int32 최대값 결합 허용"), Result.TryCombine(Incoming));

		bPassed &= TestEqual(TEXT("추가 탄환 수 최대값"), Result.ExtraProjectiles, MAX_int32);

		bPassed &= TestEqual(TEXT("관통 횟수 최대값"), Result.PierceCount, MAX_int32);
	}

	// 2. 추가 탄환 수의 정수 오버플로를 차단한다.
	{
		FWeaponMods Original;
		Original.ExtraProjectiles = MAX_int32;

		FWeaponMods Incoming;
		Incoming.ExtraProjectiles = 1;

		bPassed &= WeaponModTest::VerifyCombineFailure(*this, TEXT("추가 탄환 오버플로"), Original, Incoming);
	}

	// 3. 관통 횟수의 정수 오버플로를 차단한다.
	{
		FWeaponMods Original;
		Original.PierceCount = MAX_int32;

		FWeaponMods Incoming;
		Incoming.PierceCount = 1;

		bPassed &= WeaponModTest::VerifyCombineFailure(*this, TEXT("관통 횟수 오버플로"), Original, Incoming);
	}

	// 4. 유효한 두 배율의 곱이 float 범위를 초과하는 경우를 차단한다.
	{
		FWeaponMods Original;
		Original.DamageMultiplier = std::numeric_limits<float>::max();

		FWeaponMods Incoming;
		Incoming.DamageMultiplier = 2.0f;

		bPassed &= WeaponModTest::VerifyCombineFailure(*this, TEXT("피해량 배율 오버플로"), Original, Incoming);
	}

	// 5. 두 양수의 곱이 표현 범위보다 작아져
	// 0으로 변환되는 경우를 차단한다.
	{
		FWeaponMods Original;
		Original.SpeedMultiplier = std::numeric_limits<float>::min();

		FWeaponMods Incoming;
		Incoming.SpeedMultiplier = std::numeric_limits<float>::min();

		bPassed &= WeaponModTest::VerifyCombineFailure(*this, TEXT("탄속 배율 언더플로"), Original, Incoming);
	}

	AddInfo(FString::Printf(TEXT("[WeaponModCombineOverflow] Cases=5 | Passed=%s"),
		bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 잘못된 무기 개조 입력값의 결합을 차단하고
 * 기존에 정상적으로 계산된 수치가 보존되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModCombineFailureTest, "ProjectYakuza.Growth.WeaponMod.CombineFailure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModCombineFailureTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;
	int32 CaseCount = 0;

	// 기존에 적용된 무기 개조 결과를 구성한다.
	FWeaponMods Original;

	Original.ExtraProjectiles = 4;
	Original.SpreadAngle = 90.0f;
	Original.DamageMultiplier = 1.5f;
	Original.SpeedMultiplier = 1.25f;
	Original.RangeMultiplier = 2.0f;
	Original.RadiusMultiplier = 1.75f;
	Original.PierceCount = 3;

	// 각 사례의 결합 실패 및 기존 데이터 보존을 검사한다.
	const auto Verify = [this, &bPassed, &CaseCount, &Original](const TCHAR* CaseName, const FWeaponMods& Incoming)
	{
		bPassed &= WeaponModTest::VerifyCombineFailure(*this, CaseName, Original, Incoming);

		++CaseCount;
	};

	// 1. 음수 추가 탄환 수를 차단한다.
	{
		FWeaponMods Incoming;
		Incoming.ExtraProjectiles = -1;

		Verify(TEXT("음수 추가 탄환"), Incoming);
	}

	// 2. 음수 관통 횟수를 차단한다.
	{
		FWeaponMods Incoming;
		Incoming.PierceCount = -1;

		Verify(TEXT("음수 관통 횟수"), Incoming);
	}

	// 3. 음수 확산각을 차단한다.
	{
		FWeaponMods Incoming;
		Incoming.SpreadAngle = -1.0f;

		Verify(TEXT("음수 확산각"), Incoming);
	}

	// 4. 개별 입력값이 360도를 초과하면 차단한다.
	{
		FWeaponMods Incoming;
		Incoming.SpreadAngle = 361.0f;

		Verify(TEXT("개별 확산각 범위 초과"), Incoming);
	}

	// 5. 피해량 배율 0을 차단한다.
	{
		FWeaponMods Incoming;
		Incoming.DamageMultiplier = 0.0f;

		Verify(TEXT("피해량 배율 0"), Incoming);
	}

	// 6. 음수 탄속 배율을 차단한다.
	{
		FWeaponMods Incoming;
		Incoming.SpeedMultiplier = -1.0f;

		Verify(TEXT("음수 탄속 배율"), Incoming);
	}

	// 7. NaN 사거리 배율을 차단한다.
	{
		FWeaponMods Incoming;
		Incoming.RangeMultiplier = std::numeric_limits<float>::quiet_NaN();

		Verify(TEXT("NaN 사거리 배율"), Incoming);
	}

	// 8. 무한대 충돌 반경 배율을 차단한다.
	{
		FWeaponMods Incoming;
		Incoming.RadiusMultiplier = std::numeric_limits<float>::infinity();

		Verify(TEXT("무한대 충돌 반경 배율"), Incoming);
	}

	// 9. 마지막 필드에서 결합에 실패하더라도
	// 먼저 계산된 나머지 수치가 부분 적용되지 않아야 한다.
	{
		FWeaponMods Incoming;

		Incoming.ExtraProjectiles = 10;
		Incoming.SpreadAngle = 120.0f;
		Incoming.DamageMultiplier = 3.0f;
		Incoming.SpeedMultiplier = 2.0f;
		Incoming.RangeMultiplier = 4.0f;
		Incoming.PierceCount = 5;

		// 마지막으로 검사하는 필드에 잘못된 값 지정
		Incoming.RadiusMultiplier = 0.0f;

		Verify(TEXT("마지막 필드 오류 및 부분 적용 차단"), Incoming);
	}

	// 10. 기존 결과 자체가 유효하지 않은 경우에도
	// 새로운 증강과의 결합을 허용하지 않는다.
	{
		FWeaponMods InvalidOriginal = Original;
		InvalidOriginal.DamageMultiplier = -1.0f;

		FWeaponMods Incoming;
		Incoming.ExtraProjectiles = 2;

		bPassed &= WeaponModTest::VerifyCombineFailure(*this, TEXT("잘못된 기존 무기 개조 수치"),
			InvalidOriginal, Incoming);

		++CaseCount;
	}

	AddInfo(FString::Printf(TEXT("[WeaponModCombineFailure] Cases=%d | Passed=%s"),
		CaseCount, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
