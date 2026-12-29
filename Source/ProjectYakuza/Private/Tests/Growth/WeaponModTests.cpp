#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Misc/DataValidation.h"
#include "Growth/WeaponModTypes.h"
#include "Engine/CurveTable.h"
#include "Curves/RichCurve.h"
#include "UObject/StrongObjectPtr.h"
#include <limits>

namespace WeaponModTest
{
	/**
	 * 무기 개조 데이터의 유효성 검사 결과와 오류 개수를 검증한다.
	 *
	 * 각 검사마다 새로운 Context를 생성하여
	 * 이전 검사에서 발생한 오류가 누적되지 않도록 한다.
	 */
	static bool VerifyValidation(FAutomationTestBase& Test, const TCHAR* CaseName, const FWeaponModRow& Row, EDataValidationResult ExpectedResult, uint32 ExpectedErrors)
	{
		FDataValidationContext Context;

		// 실제 데이터테이블 행의 유효성 검사 함수를 실행한다.
		const EDataValidationResult Result = Row.IsDataValid(Context);

		// 정상 및 비정상 데이터의 판정 결과를 비교한다.
		const bool bResultMatches = Test.TestTrue(FString::Printf(TEXT("%s - 유효성 검사 결과"),
			CaseName), Result == ExpectedResult);

		// 예상하지 못한 추가 오류 발생 여부도 함께 검사한다.
		const bool bErrorCountMatches = Test.TestEqual(FString::Printf(TEXT("%s - 오류 개수"), CaseName),
			Context.GetNumErrors(), ExpectedErrors);

		return bResultMatches && bErrorCountMatches;
	}
}

/**
 * 무기 개조 데이터의 기본값, 허용 범위,
 * 비정상 실수 및 복수 오류 검출을 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModValueValidationTest, "ProjectYakuza.Growth.WeaponMod.ValueValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModValueValidationTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;
	int32 CaseCount = 0;

	// 각 테스트 사례의 결과를 누적한다.
	// 한 사례가 실패하더라도 나머지 검사를 계속 실행한다.
	const auto Verify = [this, &bPassed, &CaseCount](const TCHAR* CaseName, const FWeaponModRow& Row, uint32 ExpectedErrors)
	{
		// 예상 오류 개수를 기준으로 기대 검증 결과를 결정한다.
		const EDataValidationResult ExpectedResult = ExpectedErrors == 0 ? EDataValidationResult::Valid : EDataValidationResult::Invalid;

		bPassed &= WeaponModTest::VerifyValidation(*this, CaseName, Row, ExpectedResult, ExpectedErrors);

		++CaseCount;
	};

	// 1. 기본 데이터는 기존 무기 성능을 변경하지 않아야 한다.
	{
		FWeaponModRow Row;

		Verify(TEXT("기본 무기 개조 데이터"), Row, 0);
	}

	// 2. 정상적인 무기 개조 수치 조합을 허용한다.
	{
		FWeaponModRow Row;

		Row.ExtraProjectiles.Value = 4.0f;
		Row.SpreadAngle.Value = 60.0f;
		Row.DamageMultiplier.Value = 1.7f;
		Row.SpeedMultiplier.Value = 1.2f;
		Row.RangeMultiplier.Value = 0.6f;
		Row.RadiusMultiplier.Value = 1.2f;
		Row.PierceCount.Value = 2.0f;

		Verify(TEXT("정상 무기 개조 데이터"), Row, 0);
	}

	// 3. 음수 추가 탄환 수를 차단한다.
	{
		FWeaponModRow Row;
		Row.ExtraProjectiles.Value = -1.0f;

		Verify(TEXT("음수 추가 탄환 차단"), Row, 1);
	}

	// 4. 소수점 추가 탄환 수를 차단한다.
	{
		FWeaponModRow Row;
		Row.ExtraProjectiles.Value = 2.5f;

		Verify(TEXT("소수점 추가 탄환 차단"), Row, 1);
	}

	// 5. 음수 관통 횟수를 차단한다.
	{
		FWeaponModRow Row;
		Row.PierceCount.Value = -1.0f;

		Verify(TEXT("음수 관통 횟수 차단"), Row, 1);
	}

	// 6. 소수점 관통 횟수를 차단한다.
	{
		FWeaponModRow Row;
		Row.PierceCount.Value = 1.5f;

		Verify(TEXT("소수점 관통 횟수 차단"), Row, 1);
	}

	// 7. 음수 확산각을 차단한다.
	{
		FWeaponModRow Row;
		Row.SpreadAngle.Value = -10.0f;

		Verify(TEXT("음수 확산각 차단"), Row, 1);
	}

	// 8. 전방위 사격에 사용할 수 있는 360도를 허용한다.
	{
		FWeaponModRow Row;
		Row.SpreadAngle.Value = 360.0f;

		Verify(TEXT("360도 확산각 허용"), Row, 0);
	}

	// 9. 360도를 초과하는 확산각을 차단한다.
	{
		FWeaponModRow Row;
		Row.SpreadAngle.Value = 361.0f;

		Verify(TEXT("확산각 최대 범위 초과 차단"), Row, 1);
	}

	// 10. 피해량 배율 0을 차단한다.
	{
		FWeaponModRow Row;
		Row.DamageMultiplier.Value = 0.0f;

		Verify(TEXT("피해량 배율 0 차단"), Row, 1);
	}

	// 11. 음수 탄속 배율을 차단한다.
	{
		FWeaponModRow Row;
		Row.SpeedMultiplier.Value = -2.0f;

		Verify(TEXT("음수 탄속 배율 차단"), Row, 1);
	}

	// 12. 사거리 배율 0을 차단한다.
	{
		FWeaponModRow Row;
		Row.RangeMultiplier.Value = 0.0f;

		Verify(TEXT("사거리 배율 0 차단"), Row, 1);
	}

	// 13. 음수 충돌 반경 배율을 차단한다.
	{
		FWeaponModRow Row;
		Row.RadiusMultiplier.Value = -1.0f;

		Verify(TEXT("음수 충돌 반경 차단"), Row, 1);
	}

	// 14. NaN이 피해량 계산에 전달되는 것을 방지한다.
	{
		FWeaponModRow Row;

		Row.DamageMultiplier.Value = std::numeric_limits<float>::quiet_NaN();

		Verify(TEXT("NaN 피해 배율 차단"), Row, 1);
	}

	// 15. 무한대가 투사체 이동 계산에 전달되는 것을 방지한다.
	{
		FWeaponModRow Row;

		Row.SpeedMultiplier.Value = std::numeric_limits<float>::infinity();

		Verify(TEXT("무한대 탄속 배율 차단"), Row, 1);
	}

	// 16. int32로 변환할 수 없는 탄환 수를 차단한다.
	{
		FWeaponModRow Row;

		Row.ExtraProjectiles.Value = 2147483648.0f;

		Verify(TEXT("추가 탄환 int32 범위 초과 차단"), Row, 1);
	}

	// 17. 여러 필드가 잘못된 경우 모든 오류를 검출한다.
	{
		FWeaponModRow Row;

		Row.ExtraProjectiles.Value = -2.0f;
		Row.SpreadAngle.Value = 500.0f;
		Row.DamageMultiplier.Value = 0.0f;

		Verify(TEXT("복수 필드 오류 동시 검출"), Row, 3);
	}

	AddInfo(FString::Printf(TEXT("[WeaponModValueValidation] Cases=%d | Passed=%s"), CaseCount, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 무기 개조 데이터의 CurveTable 참조 및
 * 강화 단계별 수치 계산 결과를 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModCurveValidationTest, "ProjectYakuza.Growth.WeaponMod.CurveValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModCurveValidationTest::RunTest(
	const FString& Parameters)
{
	bool bPassed = true;
	int32 CaseCount = 0;

	// 테스트 실행 중 임시 CurveTable이 GC로 제거되지 않도록 유지한다.
	TStrongObjectPtr<UCurveTable> CurveTable(
		NewObject<UCurveTable>());

	if (!TestNotNull(
		TEXT("테스트 CurveTable 생성"),
		CurveTable.Get()))
	{
		return false;
	}

	// 테스트 전용 커브의 행 이름을 정의한다.
	const FName ValidName(TEXT("ValidProjectiles"));
	const FName NegativeName(TEXT("NegativeProjectiles"));
	const FName FractionName(TEXT("FractionProjectiles"));
	const FName MissingName(TEXT("MissingProjectiles"));

	// 정상적인 추가 탄환 수를 반환하는 커브.
	{
		FRichCurve& Curve = CurveTable->AddRichCurve(ValidName);

		Curve.AddKey(1.0f, 4.0f);
		Curve.AddKey(2.0f, 6.0f);
	}

	// 음수 탄환 수를 반환하는 잘못된 커브.
	{
		FRichCurve& Curve = CurveTable->AddRichCurve(NegativeName);

		Curve.AddKey(1.0f, -2.0f);
	}

	// 소수점 탄환 수를 반환하는 잘못된 커브.
	{
		FRichCurve& Curve = CurveTable->AddRichCurve(FractionName);

		Curve.AddKey(1.0f, 2.5f);
	}

	// 각 테스트 사례의 결과를 누적한다.
	const auto Verify = [this, &bPassed, &CaseCount](const TCHAR* CaseName, const FWeaponModRow& Row, uint32 ExpectedErrors)
	{
		const EDataValidationResult ExpectedResult = ExpectedErrors == 0 ? EDataValidationResult::Valid : EDataValidationResult::Invalid;

		bPassed &= WeaponModTest::VerifyValidation(*this, CaseName, Row, ExpectedResult, ExpectedErrors);

		++CaseCount;
	};

	// 1. 정상적인 CurveTable 참조 및 정수 결과를 허용한다.
	{
		FWeaponModRow Row;

		Row.ExtraProjectiles.Value = 1.0f;
		Row.ExtraProjectiles.Curve.CurveTable = CurveTable.Get();
		Row.ExtraProjectiles.Curve.RowName = ValidName;

		Verify(TEXT("정상 CurveTable 참조"), Row, 0);
	}

	// 2. 존재하지 않는 CurveTable 행을 차단한다.
	{
		FWeaponModRow Row;

		Row.ExtraProjectiles.Value = 1.0f;
		Row.ExtraProjectiles.Curve.CurveTable = CurveTable.Get();
		Row.ExtraProjectiles.Curve.RowName = MissingName;

		Verify(TEXT("존재하지 않는 커브 행 차단"), Row, 1);
	}

	// 3. CurveTable만 지정하고 행 이름을 누락한 경우를 차단한다.
	{
		FWeaponModRow Row;

		Row.ExtraProjectiles.Value = 1.0f;
		Row.ExtraProjectiles.Curve.CurveTable = CurveTable.Get();
		Row.ExtraProjectiles.Curve.RowName = NAME_None;

		Verify(TEXT("커브 행 이름 누락 차단"), Row, 1);
	}

	// 4. CurveTable 없이 행 이름만 남아 있는 경우를 차단한다.
	{
		FWeaponModRow Row;

		Row.ExtraProjectiles.Value = 1.0f;
		Row.ExtraProjectiles.Curve.RowName = ValidName;

		Verify(TEXT("CurveTable 누락 차단"), Row, 1);
	}

	// 5. 커브 참조는 정상이지만 계산 결과가 음수인 경우를 차단한다.
	{
		FWeaponModRow Row;

		Row.ExtraProjectiles.Value = 1.0f;
		Row.ExtraProjectiles.Curve.CurveTable = CurveTable.Get();
		Row.ExtraProjectiles.Curve.RowName = NegativeName;

		Verify(TEXT("커브 계산 결과 음수 차단"), Row, 1);
	}

	// 6. 추가 탄환 수의 커브 계산 결과가 소수인 경우를 차단한다.
	{
		FWeaponModRow Row;

		Row.ExtraProjectiles.Value = 1.0f;
		Row.ExtraProjectiles.Curve.CurveTable = CurveTable.Get();
		Row.ExtraProjectiles.Curve.RowName = FractionName;

		Verify(TEXT("커브 계산 결과 소수점 차단"), Row, 1);
	}

	// 7. 기본 배율과 정상 커브를 곱한 최종 결과도 검사한다.
	// 0.6 × 4 = 2.4발이므로 정수 검증에 실패해야 한다.
	{
		FWeaponModRow Row;

		Row.ExtraProjectiles.Value = 0.6f;
		Row.ExtraProjectiles.Curve.CurveTable = CurveTable.Get();
		Row.ExtraProjectiles.Curve.RowName = ValidName;

		Verify(TEXT("기본 배율 적용 후 소수점 차단"), Row, 1);
	}

	AddInfo(FString::Printf(TEXT("[WeaponModCurveValidation] Cases=%d | Passed=%s"), CaseCount,
		bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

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

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR