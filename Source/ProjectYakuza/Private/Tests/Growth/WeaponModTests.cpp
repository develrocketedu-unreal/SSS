#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Misc/DataValidation.h"
#include "Growth/WeaponModTypes.h"
#include "Combat/Projectile/ProjectileTypes.h"
#include "GameplayEffect.h"
#include "GameFramework/Actor.h"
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

	/**
	 * 무기 개조 결과의 모든 필드를 비교한다.
	 *
	 * 정수는 정확히 일치해야 하며,
	 * 실수는 연산 순서에 따른 부동소수점 오차를 허용한다.
	 * 실패 시 결과 보존 검사에서는 허용 오차를 0으로 지정한다.
	 */
	static bool VerifyMods(FAutomationTestBase& Test, const TCHAR* CaseName, const FWeaponMods& Actual, const FWeaponMods& Expected, float Tolerance = 0.0001f)
	{
		bool bPassed = true;

		const FString Label(CaseName);

		// 정수형 수치는 정확히 일치해야 한다.
		bPassed &= Test.TestEqual(Label + TEXT(" - 추가 탄환 수"),
			Actual.ExtraProjectiles, Expected.ExtraProjectiles);

		bPassed &= Test.TestEqual(Label + TEXT(" - 관통 횟수"),
			Actual.PierceCount, Expected.PierceCount);

		// 실수형 수치는 지정된 허용 오차 범위에서 비교한다.
		bPassed &= Test.TestTrue(Label + TEXT(" - 확산각"),
			FMath::IsNearlyEqual(Actual.SpreadAngle, Expected.SpreadAngle, Tolerance));

		// 전체 피해 배율과 별개로 추가 탄환 피해 배율도 비교한다.
		// 결합 실패 시 해당 필드가 변경되지 않았는지도 함께 검증한다.
		bPassed &= Test.TestTrue(Label + TEXT(" - 추가 탄환 피해 배율"),
			FMath::IsNearlyEqual(Actual.ExtraDamageMultiplier,Expected.ExtraDamageMultiplier,Tolerance));

		bPassed &= Test.TestTrue(Label + TEXT(" - 피해량 배율"),
			FMath::IsNearlyEqual(Actual.DamageMultiplier, Expected.DamageMultiplier, Tolerance));

		bPassed &= Test.TestTrue(Label + TEXT(" - 탄속 배율"),
			FMath::IsNearlyEqual(Actual.SpeedMultiplier, Expected.SpeedMultiplier, Tolerance));

		bPassed &= Test.TestTrue(Label + TEXT(" - 사거리 배율"),
			FMath::IsNearlyEqual(Actual.RangeMultiplier, Expected.RangeMultiplier, Tolerance));

		bPassed &= Test.TestTrue(Label + TEXT(" - 충돌 반경 배율"),
			FMath::IsNearlyEqual(Actual.RadiusMultiplier, Expected.RadiusMultiplier, Tolerance));

		return bPassed;
	}

	/**
	 * 무기 개조 결합 실패 및 기존 데이터 보존 여부를 검증한다.
	 *
	 * 잘못된 수치가 포함된 경우 결합이 실패해야 하며,
	 * 기존에 적용된 무기 개조 결과는 변경되지 않아야 한다.
	 */
	static bool VerifyCombineFailure(FAutomationTestBase& Test, const TCHAR* CaseName, const FWeaponMods& Original, const FWeaponMods& Incoming)
	{
		// 원본과 비교할 수 있도록 복사본에서 결합을 수행한다.
		FWeaponMods Result = Original;

		const bool bRejected = Test.TestFalse(FString::Printf(TEXT("%s - 결합 차단"), CaseName), Result.TryCombine(Incoming));

		// 실패 시에는 미세한 수치 변경도 허용하지 않는다.
		const bool bPreserved = VerifyMods(Test, CaseName, Result, Original, 0.0f);

		return bRejected && bPreserved;
	}

	/**
	 * 투사체 발사 수치 계산에 사용할 기본 데이터를 생성한다.
	 *
	 * 실제 기본 공격 설정을 변경하지 않고
	 * 각 테스트에서 동일한 기준 데이터를 사용한다.
	 */
	static FProjectileSpawnParams MakeProjectileParams()
	{
		FProjectileSpawnParams Params;

		// 발사 위치와 방향이 무기 개조 과정에서
		// 의도치 않게 변경되는지 확인하기 위한 값이다.
		Params.Position = FVector(100.0, 200.0, 50.0);
		Params.Direction = FVector::ForwardVector;

		// 현재 기본 공격의 C++ 기본 수치를 기준으로 설정한다.
		Params.Speed = 1800.0f;
		Params.LifeTime = 2.0f;
		Params.CollisionRadius = 8.0f;
		Params.Damage = 20.0f;

		// 실제 월드를 생성하지 않고 참조 보존 여부만 검증한다.
		// 발사 주체로 사용할 테스트용 기본 객체이다.
		Params.SourceActor = GetMutableDefault<AActor>();

		// GameplayEffect 클래스 참조가 유지되는지 검증한다.
		Params.DamageEffectClass = UGameplayEffect::StaticClass();

		return Params;
	}

	/**
	 * 투사체 발사 데이터의 모든 필드를 비교한다.
	 *
	 * 수치뿐만 아니라 발사 주체, 위치, 방향 및
	 * GameplayEffect 클래스 참조의 유지 여부도 확인한다.
	 */
	static bool VerifyProjectileParams(FAutomationTestBase& Test, const TCHAR* CaseName,
		const FProjectileSpawnParams& Actual, const FProjectileSpawnParams& Expected)
	{
		bool bPassed = true;

		const FString Label(CaseName);

		// 무기 개조와 무관한 발사 정보를 검증한다.
		bPassed &= Test.TestTrue(Label + TEXT(" - 발사 주체"), Actual.SourceActor == Expected.SourceActor);

		bPassed &= Test.TestTrue(Label + TEXT(" - 발사 위치"), Actual.Position == Expected.Position);

		bPassed &= Test.TestTrue(Label + TEXT(" - 발사 방향"), Actual.Direction == Expected.Direction);

		bPassed &= Test.TestTrue(Label + TEXT(" - GameplayEffect 클래스"), Actual.DamageEffectClass == Expected.DamageEffectClass);

		// 투사체의 실제 발사 수치를 검증한다.
		bPassed &= Test.TestEqual(Label + TEXT(" - 탄속"), Actual.Speed, Expected.Speed);

		bPassed &= Test.TestEqual(Label + TEXT(" - 투사체 수명"), Actual.LifeTime, Expected.LifeTime);

		bPassed &= Test.TestEqual(Label + TEXT(" - 충돌 반경"), Actual.CollisionRadius, Expected.CollisionRadius);

		// 무기 개조 적용 후 관통 횟수가 예상한 값과 일치하는지 확인한다.
		bPassed &= Test.TestEqual(Label + TEXT(" - 관통 횟수"), Actual.PierceCount, Expected.PierceCount);

		bPassed &= Test.TestEqual(Label + TEXT(" - 피해량"), Actual.Damage, Expected.Damage);

		return bPassed;
	}

	/**
	 * 잘못된 투사체 발사 수치의 계산을 차단하고
	 * 실패 시 기존 출력 데이터가 보존되는지 확인한다.
	 */
	static bool VerifyProjectileFailure(FAutomationTestBase& Test, const TCHAR* CaseName, const FWeaponMods& Mods,
		const FProjectileSpawnParams& BaseParams)
	{
		// 기본 발사 수치와 구분되는 기존 출력 데이터를 준비한다.
		FProjectileSpawnParams Original = MakeProjectileParams();

		Original.Speed = 777.0f;
		Original.LifeTime = 3.0f;
		Original.Damage = 55.0f;
		Original.CollisionRadius = 12.0f;

		// 실패 시 기존 관통 횟수까지 보존되는지 확인하기 위해
		// 기본값과 구분되는 임의의 값을 설정한다.
		Original.PierceCount = 7;

		FProjectileSpawnParams Result = Original;

		const bool bRejected = Test.TestFalse(FString::Printf(TEXT("%s - 계산 차단"), CaseName),
			Mods.TryApplyToProjectile(BaseParams, Result));

		// 계산에 실패하면 출력 데이터 전체가 유지되어야 한다.
		const bool bPreserved = VerifyProjectileParams(Test, CaseName, Result, Original);

		return bRejected && bPreserved;
	}

	/**
	 * 발사 형태별 개별 탄환 피해량과 전체 피해량을 검증한다.
	 *
	 * 기존 투사체 수치 계산 및 방향 생성 함수를 재사용하여
	 * 실제 발사 처리에 사용될 계산 순서를 확인한다.
	 */
	static bool VerifyProjectileDamage(FAutomationTestBase& Test,const TCHAR* CaseName,const FWeaponMods& Mods,const TArray<float>& ExpectedDamages)
	{
		const FString Label(CaseName);

		// 기존 기본 공격 테스트의 투사체 설정을 재사용한다.
		const FProjectileSpawnParams BaseParams = MakeProjectileParams();

		FProjectileSpawnParams ModifiedParams;

		// 전체 무기 개조 배율이 적용된 공통 피해량을 계산한다.
		if (!Test.TestTrue(Label + TEXT(" - 공통 투사체 수치 계산"),Mods.TryApplyToProjectile(BaseParams,ModifiedParams)))
		{
			return false;
		}

		// 실제 발사 방향 배열을 생성하여 인덱스 기준을 확인한다.
		TArray<FVector> Directions;

		if (!Test.TestTrue(Label + TEXT(" - 발사 방향 생성"),Mods.TryBuildFireDirections(BaseParams.Direction,Directions)))
		{
			return false;
		}

		// 기대 피해량 배열과 실제 발사 수가 일치해야 한다.
		if (!Test.TestEqual(Label + TEXT(" - 발사 수"),Directions.Num(),ExpectedDamages.Num()))
		{
			return false;
		}

		bool bPassed = true;

		float ActualTotal = 0.0f;
		float ExpectedTotal = 0.0f;

		// 모든 탄환은 동일한 공통 피해량을 기준으로 계산한다.
		const float CommonDamage = ModifiedParams.Damage;

		for (int32 Index = 0; Index < Directions.Num(); ++Index)
		{
			float ActualDamage = 0.0f;

			const FString ProjectileLabel = FString::Printf(TEXT("%s - 탄환 %d"),CaseName,Index);

			// 실제 탄환별 피해량 계산 함수를 호출한다.
			if (!Test.TestTrue(ProjectileLabel + TEXT(" 피해량 계산"),
				Mods.TryGetProjectileDamage(Index,CommonDamage,ActualDamage)))
			{
				return false;
			}

			// 개별 탄환의 피해량을 기대값과 비교한다.
			bPassed &= Test.TestTrue(ProjectileLabel + TEXT(" 피해량 일치"),
				FMath::IsNearlyEqual(ActualDamage,ExpectedDamages[Index],0.0001f));

			ActualTotal += ActualDamage;
			ExpectedTotal += ExpectedDamages[Index];
		}

		// 전체 피해량이 발사 형태에 따라 의도치 않게
		// 증가하거나 감소하지 않는지 검사한다.
		bPassed &= Test.TestTrue(Label + TEXT(" - 총 피해량 일치"),
			FMath::IsNearlyEqual(ActualTotal,ExpectedTotal,0.001f));

		Test.AddInfo(FString::Printf(TEXT("[ProjectileDamage] %s | Shots=%d | Common=%.2f | Expected=%.2f | Actual=%.2f | Passed=%s"),
			CaseName,Directions.Num(),CommonDamage,ExpectedTotal,ActualTotal,bPassed ? TEXT("True") : TEXT("False")));

		return bPassed;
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

/**
 * 무기 개조가 없는 기본 발사 데이터와
 * 무기 개조 배율이 반영된 최종 발사 수치를 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModProjectileApplyTest, "ProjectYakuza.Growth.WeaponMod.ProjectileApply",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModProjectileApplyTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	const FProjectileSpawnParams Base = WeaponModTest::MakeProjectileParams();

	FProjectileSpawnParams Result;
	FWeaponMods Mods;

	// 1. 무기 개조가 없는 경우 기존 발사 데이터를 유지해야 한다.
	if (!TestTrue(TEXT("기본 투사체 수치 계산 성공"), Mods.TryApplyToProjectile(Base, Result)))
	{
		return false;
	}

	bPassed &= WeaponModTest::VerifyProjectileParams(*this, TEXT("기본 발사 데이터 유지"), Result, Base);

	// 2. 서로 다른 무기 개조 배율을 적용한다.
	Mods.DamageMultiplier = 1.5f;
	Mods.SpeedMultiplier = 2.0f;
	Mods.RangeMultiplier = 0.5f;
	Mods.RadiusMultiplier = 1.5f;

	if (!TestTrue(TEXT("무기 개조 적용 성공"), Mods.TryApplyToProjectile(Base, Result)))
	{
		return false;
	}

	// 실제 계산 함수와 독립적으로 예상 결과를 지정한다.
	FProjectileSpawnParams Expected = Base;

	Expected.Damage = 30.0f;
	Expected.Speed = 3600.0f;
	Expected.LifeTime = 0.5f;
	Expected.CollisionRadius = 12.0f;

	bPassed &= WeaponModTest::VerifyProjectileParams(*this, TEXT("무기 개조 최종 결과"), Result, Expected);

	// 실제 이동 거리도 의도한 사거리와 일치해야 한다.
	bPassed &= TestEqual(TEXT("최종 투사체 사거리"), Result.Speed * Result.LifeTime,
1800.0f);

	AddInfo(FString::Printf(TEXT("[ProjectileApply] Damage=%.1f | Speed=%.1f | LifeTime=%.2f | Radius=%.1f"),
		Result.Damage, Result.Speed, Result.LifeTime, Result.CollisionRadius));

	return bPassed;
}

/**
 * 탄속 배율과 사거리 배율이 독립적으로 적용되는지 검증한다.
 *
 * 탄속 변화에 의해 의도하지 않은 사거리 증가 또는
 * 감소가 발생하지 않아야 한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModProjectileRangeTest, "ProjectYakuza.Growth.WeaponMod.ProjectileRange",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModProjectileRangeTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;
	int32 CaseCount = 0;

	const FProjectileSpawnParams Base = WeaponModTest::MakeProjectileParams();

	// 각 탄속 및 사거리 조합의 예상 결과를 검증한다.
	const auto VerifyRange = [this, &Base, &bPassed, &CaseCount](const TCHAR* CaseName, float SpeedMultiplier,
		float RangeMultiplier, float ExpectedSpeed, float ExpectedLifeTime, float ExpectedRange)
	{
		++CaseCount;

		FWeaponMods Mods;

		Mods.SpeedMultiplier = SpeedMultiplier;
		Mods.RangeMultiplier = RangeMultiplier;

		FProjectileSpawnParams Result;

		const FString Label(CaseName);

		if (!TestTrue(Label + TEXT(" - 계산 성공"), Mods.TryApplyToProjectile(Base, Result)))
		{
			bPassed = false;

			return;
		}

		// 최종 탄속 및 수명을 각각 검증한다.
		bPassed &= TestEqual(Label + TEXT(" - 탄속"), Result.Speed, ExpectedSpeed);

		bPassed &= TestEqual(Label + TEXT(" - 수명"), Result.LifeTime, ExpectedLifeTime);

		// 실제 투사체 이동 거리 계산과 동일한 방식으로 확인한다.
		bPassed &= TestTrue(Label + TEXT(" - 사거리"),
			FMath::IsNearlyEqual(Result.Speed * Result.LifeTime, ExpectedRange, 0.001f));

		// 탄속과 사거리 변경이 다른 수치에 영향을 주면 안 된다.
		bPassed &= TestEqual(Label + TEXT(" - 피해량 유지"), Result.Damage, Base.Damage);

		bPassed &= TestEqual(Label + TEXT(" - 충돌 반경 유지"), Result.CollisionRadius, Base.CollisionRadius);
	};

	// 탄속 배율, 사거리 배율, 예상 탄속, 예상 수명, 예상 사거리
	VerifyRange(TEXT("기본"),
		1.0f, 1.0f, 1800.0f, 2.0f, 3600.0f);

	VerifyRange(TEXT("탄속 증가"),
		2.0f, 1.0f, 3600.0f, 1.0f, 3600.0f);

	VerifyRange(TEXT("사거리 증가"),
		1.0f, 2.0f, 1800.0f, 4.0f, 7200.0f);

	VerifyRange(TEXT("탄속 및 사거리 증가"),
		2.0f, 2.0f, 3600.0f, 2.0f, 7200.0f);

	VerifyRange(TEXT("근거리 고속탄"),
		2.0f, 0.5f, 3600.0f, 0.5f, 1800.0f);

	VerifyRange(TEXT("저속 장거리탄"),
		0.5f, 2.0f, 900.0f, 8.0f, 7200.0f);

	AddInfo(FString::Printf(TEXT("[ProjectileRange] Cases=%d | Passed=%s"),
		CaseCount, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 잘못된 기본 발사 데이터와 무기 개조 배율을 차단한다.
 *
 * 계산 과정에서 발생하는 오버플로 및 비정상 실수도
 * 실제 투사체 발사 데이터에 반영되지 않아야 한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModProjectileInvalidTest, "ProjectYakuza.Growth.WeaponMod.ProjectileInvalid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModProjectileInvalidTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;
	int32 CaseCount = 0;

	const FProjectileSpawnParams Base = WeaponModTest::MakeProjectileParams();

	// 각 실패 사례에서 계산 차단과 출력값 보존을 함께 검증한다.
	const auto Verify = [this, &bPassed, &CaseCount](const TCHAR* CaseName,
		const FWeaponMods& Mods, const FProjectileSpawnParams& Params)
	{
		bPassed &= WeaponModTest::VerifyProjectileFailure(*this, CaseName, Mods, Params);

		++CaseCount;
	};

	// 1. 기본 피해량 0 차단
	{
		FProjectileSpawnParams Params = Base;
		Params.Damage = 0.0f;

		Verify(TEXT("기본 피해량 0"), FWeaponMods{}, Params);
	}

	// 2. 음수 탄속 차단
	{
		FProjectileSpawnParams Params = Base;
		Params.Speed = -1.0f;

		Verify(TEXT("기본 탄속 음수"), FWeaponMods{}, Params);
	}

	// 3. 잘못된 투사체 수명 차단
	{
		FProjectileSpawnParams Params = Base;
		Params.LifeTime = 0.0f;

		Verify(TEXT("기본 수명 0"), FWeaponMods{}, Params);
	}

	// 4. 음수 충돌 반경 차단
	{
		FProjectileSpawnParams Params = Base;
		Params.CollisionRadius = -1.0f;

		Verify(TEXT("기본 충돌 반경 음수"), FWeaponMods{}, Params);
	}

	// 5. NaN 기본 탄속 차단
	{
		FProjectileSpawnParams Params = Base;
		Params.Speed = std::numeric_limits<float>::quiet_NaN();

		Verify(TEXT("기본 탄속 NaN"), FWeaponMods{}, Params);
	}

	// 6. 피해량 배율 0 차단
	{
		FWeaponMods Mods;
		Mods.DamageMultiplier = 0.0f;

		Verify(TEXT("피해량 배율 0"), Mods, Base);
	}

	// 7. 음수 탄속 배율 차단
	{
		FWeaponMods Mods;
		Mods.SpeedMultiplier = -1.0f;

		Verify(TEXT("탄속 배율 음수"), Mods, Base);
	}

	// 8. 무한대 사거리 배율 차단
	{
		FWeaponMods Mods;
		Mods.RangeMultiplier = std::numeric_limits<float>::infinity();

		Verify(TEXT("사거리 배율 무한대"), Mods, Base);
	}

	// 9. NaN 충돌 반경 배율 차단
	{
		FWeaponMods Mods;
		Mods.RadiusMultiplier = std::numeric_limits<float>::quiet_NaN();

		Verify(TEXT("충돌 반경 배율 NaN"), Mods, Base);
	}

	// 10. 피해량 곱연산 오버플로 차단
	{
		FWeaponMods Mods;
		Mods.DamageMultiplier = std::numeric_limits<float>::max();

		Verify(TEXT("피해량 오버플로"), Mods, Base);
	}

	// 11. 탄속 곱연산 오버플로 차단
	{
		FWeaponMods Mods;
		Mods.SpeedMultiplier = std::numeric_limits<float>::max();

		Verify(TEXT("탄속 오버플로"), Mods, Base);
	}

	// 12. 기본 이동 거리 계산 오버플로 차단
	{
		FProjectileSpawnParams Params = Base;
		Params.Speed = std::numeric_limits<float>::max();

		Verify(TEXT("기본 사거리 오버플로"), FWeaponMods{}, Params);
	}

	// 13. 최종 이동 거리 계산 오버플로 차단
	{
		FWeaponMods Mods;
		Mods.RangeMultiplier = std::numeric_limits<float>::max();

		Verify(TEXT("최종 사거리 오버플로"), Mods, Base);
	}

	// 14. 지나치게 낮은 탄속으로 인한 최종 수명 오버플로 차단
	{
		FWeaponMods Mods;
		Mods.SpeedMultiplier = std::numeric_limits<float>::min() * 0.25f;

		Verify(TEXT("최종 수명 범위 초과"), Mods, Base);
	}

	AddInfo(FString::Printf(TEXT("[ProjectileInvalid] Cases=%d | Passed=%s"),
		CaseCount, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 반복적인 무기 개조 계산 과정에서 원본 발사 데이터가 유지되고
 * 이전 계산 결과가 중복 누적되지 않는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModProjectilePreservationTest, "ProjectYakuza.Growth.WeaponMod.ProjectilePreservation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModProjectilePreservationTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	const FProjectileSpawnParams Original = WeaponModTest::MakeProjectileParams();

	FProjectileSpawnParams Base = Original;

	FWeaponMods Mods;

	Mods.DamageMultiplier = 1.5f;
	Mods.SpeedMultiplier = 2.0f;
	Mods.RangeMultiplier = 0.5f;
	Mods.RadiusMultiplier = 1.5f;

	// 추가 탄환 수와 확산각은 발사 방향 생성 단계에서 처리한다.
	Mods.ExtraProjectiles = 4;
	Mods.SpreadAngle = 60.0f;

	// 관통 횟수는 개별 투사체 발사 데이터에 반영되어야 한다.
	Mods.PierceCount = 2;

	FProjectileSpawnParams Expected = Original;

	Expected.Damage = 30.0f;
	Expected.Speed = 3600.0f;
	Expected.LifeTime = 0.5f;
	Expected.CollisionRadius = 12.0f;

	// 100회 반복 계산하더라도 관통 횟수가 누적되지 않아야 한다.
	Expected.PierceCount = 2;

	FProjectileSpawnParams Result;

	constexpr int32 RepeatCount = 100;

	// 동일한 기본 발사 데이터와 출력 객체를 사용하여 반복 계산한다.
	for (int32 Index = 0; Index < RepeatCount; ++Index)
	{
		if (!TestTrue(FString::Printf(TEXT("%d회차 계산 성공"), Index + 1),
			Mods.TryApplyToProjectile(Base, Result)))
		{
			return false;
		}

		// 이전 발사 결과에 배율이 다시 적용되지 않아야 한다.
		bPassed &= WeaponModTest::VerifyProjectileParams(*this,
			*FString::Printf(TEXT("%d회차 최종 결과"), Index + 1),Result,Expected);
	}

	// 반복 계산 이후에도 원본 데이터가 유지되어야 한다.
	bPassed &= WeaponModTest::VerifyProjectileParams(*this, TEXT("원본 발사 데이터 보존"), Base, Original);

	// 정상 계산 이후 잘못된 개조 데이터가 전달되는 상황을 구성한다.
	const FProjectileSpawnParams BeforeFailure = Result;

	FWeaponMods InvalidMods = Mods;

	// 앞선 수치 계산은 성공하더라도
	// 최종 사거리 계산 단계에서 실패하도록 설정한다.
	InvalidMods.RangeMultiplier = std::numeric_limits<float>::max();

	bPassed &= TestFalse(TEXT("비정상 사거리 계산 차단"), InvalidMods.TryApplyToProjectile(Base, Result));

	// 실패한 계산이 직전 정상 결과를 덮어쓰면 안 된다.
	bPassed &= WeaponModTest::VerifyProjectileParams(*this, TEXT("계산 실패 후 기존 출력값 보존"), Result, BeforeFailure);

	AddInfo(FString::Printf(TEXT("[ProjectilePreservation] Repeats=%d | Damage=%.1f | Passed=%s"),
		RepeatCount, Result.Damage, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModFireDirectionDefaultTest, "ProjectYakuza.Growth.WeaponMod.FireDirectionDefault",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModFireDirectionDefaultTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	FWeaponMods Mods;
	TArray<FVector> Directions;

	// 길이가 1이 아닌 방향 벡터를 입력하여
	// 내부 정규화가 정상적으로 수행되는지 확인한다.
	const FVector BaseDirection(10.0, 0.0, 0.0);

	// 무기 개조가 없는 경우 기존 기본 공격과 동일해야 한다.
	if (!TestTrue(TEXT("기본 발사 방향 계산 성공"), Mods.TryBuildFireDirections(BaseDirection, Directions)))
	{
		return false;
	}

	if (!TestEqual(TEXT("기본 탄환 수"), Directions.Num(), 1))
	{
		return false;
	}

	bPassed &= TestTrue(TEXT("기본 발사 방향 정규화"), Directions[0].Equals(FVector::ForwardVector, 0.0001));

	// 확산각이 존재하더라도 탄환이 하나라면
	// 기본 조준 방향으로 발사해야 한다.
	Mods.SpreadAngle = 90.0f;

	if (!TestTrue(TEXT("단일 탄환 확산각 계산 성공"), Mods.TryBuildFireDirections(BaseDirection, Directions)))
	{
		return false;
	}

	if (!TestEqual(TEXT("확산각 적용 후 단일 탄환 유지"), Directions.Num(), 1))
	{
		return false;
	}

	bPassed &= TestTrue(TEXT("단일 탄환 기본 방향 유지"), Directions[0].Equals(FVector::ForwardVector, 0.0001));

	// 확산각이 0도라면 모든 탄환이 동일한 방향을 사용한다.
	Mods.ExtraProjectiles = 3;
	Mods.SpreadAngle = 0.0f;

	if (!TestTrue(TEXT("직선 다중 발사 계산 성공"), Mods.TryBuildFireDirections(BaseDirection, Directions)))
	{
		return false;
	}

	bPassed &= TestEqual(TEXT("직선 다중 발사 탄환 수"), Directions.Num(), 4);

	for (const FVector& Direction : Directions)
	{
		bPassed &= TestTrue(TEXT("직선 다중 발사 방향 일치"), Direction.Equals(FVector::ForwardVector, 0.0001));
	}

	// 기존 조준 방향에 높이 성분이 포함되어 있어도
	// 수평 방향으로 강제 변환하지 않아야 한다.
	const FVector ElevatedDirection(3.0, 0.0, 4.0);

	if (!TestTrue(TEXT("높이 성분 포함 발사 계산 성공"), Mods.TryBuildFireDirections(ElevatedDirection, Directions)))
	{
		return false;
	}

	bPassed &= TestEqual(TEXT("높이 성분 포함 탄환 수"), Directions.Num(), 4);

	for (const FVector& Direction : Directions)
	{
		bPassed &= TestTrue(TEXT("조준 방향 높이 성분 유지"), Direction.Equals(FVector(0.6, 0.0, 0.8), 0.0001));
	}

	AddInfo(FString::Printf(TEXT("[FireDirectionDefault] Cases=4 | Passed=%s"), bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModFireDirectionSpreadTest, "ProjectYakuza.Growth.WeaponMod.FireDirectionSpread",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModFireDirectionSpreadTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;
	int32 CaseCount = 0;

	// 실제 발사 방향을 각도로 변환하여
	// 사전에 정의한 기대 각도와 비교한다.
	const auto VerifySpread = [this, &bPassed, &CaseCount](const TCHAR* CaseName, const FVector& BaseDirection,
		int32 ExtraProjectiles, float SpreadAngle, const TArray<double>& ExpectedAngles)
	{
		++CaseCount;

		const FString Label(CaseName);

		FWeaponMods Mods;
		Mods.ExtraProjectiles = ExtraProjectiles;
		Mods.SpreadAngle = SpreadAngle;

		TArray<FVector> Directions;

		if (!TestTrue(Label + TEXT(" - 방향 계산 성공"),
			Mods.TryBuildFireDirections(BaseDirection, Directions)))
		{
			bPassed = false;
			return;
		}

		// 배열 범위를 벗어난 접근을 방지하기 위해
		// 탄환 개수를 먼저 검증한다.
		if (!TestEqual(Label + TEXT(" - 탄환 수"),
			Directions.Num(), ExpectedAngles.Num()))
		{
			bPassed = false;
			return;
		}

		for (int32 Index = 0; Index < Directions.Num(); ++Index)
		{
			const FVector& Direction = Directions[Index];

			// 월드 XY 평면에서 실제 발사 방향의 각도를 구한다.
			const double ActualAngle = FMath::RadiansToDegrees(
				FMath::Atan2(Direction.Y, Direction.X));

			const FString ItemLabel = FString::Printf(
				TEXT("%s - 탄환 %d"), *Label, Index);

			bPassed &= TestTrue(ItemLabel + TEXT(" 각도 일치"),
				FMath::IsNearlyEqual(
					ActualAngle, ExpectedAngles[Index], 0.001));

			bPassed &= TestTrue(ItemLabel + TEXT(" 방향 정규화"),
				FMath::IsNearlyEqual(Direction.Size(), 1.0, 0.0001));
		}
	};

	// 홀수 탄환은 중앙 탄환이 기본 조준 방향과 일치한다.
	VerifySpread(
		TEXT("3발 60도"),
		FVector::ForwardVector,
		2,
		60.0f,
		{-30.0, 0.0, 30.0});

	// 짝수 탄환은 중앙을 기준으로 좌우에 대칭 배치한다.
	VerifySpread(
		TEXT("4발 90도"),
		FVector::ForwardVector,
		3,
		90.0f,
		{-45.0, -15.0, 15.0, 45.0});

	// 산탄 형태의 균등한 방향 분배를 확인한다.
	VerifySpread(
		TEXT("5발 90도"),
		FVector::ForwardVector,
		4,
		90.0f,
		{-45.0, -22.5, 0.0, 22.5, 45.0});

	// 월드 X축에 고정된 계산이 아닌
	// 실제 조준 방향 기준의 회전인지 확인한다.
	VerifySpread(
		TEXT("우측 조준 3발"),
		FVector::RightVector,
		2,
		60.0f,
		{60.0, 90.0, 120.0});

	AddInfo(FString::Printf(TEXT("[FireDirectionSpread] Cases=%d | Passed=%s"),
		CaseCount, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModFireDirectionCircleTest, "ProjectYakuza.Growth.WeaponMod.FireDirectionCircle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModFireDirectionCircleTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	// 일반적인 전방위 발사와 최소·최대 경계값을 검증한다.
	const TArray<int32> ProjectileCounts = {2, 4, 8, 64};

	for (const int32 ProjectileCount : ProjectileCounts)
	{
		FWeaponMods Mods;
		Mods.ExtraProjectiles = ProjectileCount - 1;
		Mods.SpreadAngle = 360.0f;

		TArray<FVector> Directions;

		const FString Label = FString::Printf(TEXT("전방위 %d발"), ProjectileCount);

		if (!TestTrue(Label + TEXT(" - 방향 계산 성공"),
			Mods.TryBuildFireDirections(FVector::ForwardVector, Directions)))
		{
			bPassed = false;
			continue;
		}

		if (!TestEqual(Label + TEXT(" - 탄환 수"), Directions.Num(), ProjectileCount))
		{
			bPassed = false;
			continue;
		}

		// 첫 번째 탄환은 기본 조준 방향에서 시작한다.
		bPassed &= TestTrue(Label + TEXT(" - 시작 방향 유지"),
			Directions[0].Equals(FVector::ForwardVector, 0.0001));

		const double ExpectedStep = 360.0 / ProjectileCount;

		for (int32 Index = 0; Index < Directions.Num(); ++Index)
		{
			const FVector& Current = Directions[Index];

			// 마지막 탄환은 첫 번째 탄환과 비교하여
			// 원형 배치의 마지막 구간까지 검증한다.
			const int32 NextIndex = (Index + 1) % Directions.Num();
			const FVector& Next = Directions[NextIndex];

			bPassed &= TestTrue(Label + TEXT(" - 방향 정규화"),
				FMath::IsNearlyEqual(Current.Size(), 1.0, 0.0001));

			// 두 방향의 내적을 이용해 실제 각도 간격을 계산한다.
			const double Dot = FMath::Clamp(FVector::DotProduct(Current, Next), -1.0, 1.0);

			const double ActualStep = FMath::RadiansToDegrees(FMath::Acos(Dot));

			bPassed &= TestTrue(Label + TEXT(" - 균등 각도 분배"),
				FMath::IsNearlyEqual(ActualStep, ExpectedStep, 0.001));

			// 서로 다른 탄환이 같은 방향을 가지는지 확인한다.
			for (int32 OtherIndex = Index + 1; OtherIndex < Directions.Num(); ++OtherIndex)
			{
				bPassed &= TestFalse(Label + TEXT(" - 중복 발사 방향 차단"),
					Current.Equals(Directions[OtherIndex], 0.0001));
			}
		}
	}

	AddInfo(FString::Printf(TEXT("[FireDirectionCircle] Cases=%d | MaxProjectiles=64 | Passed=%s"),
		ProjectileCounts.Num(), bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModFireDirectionInvalidTest, "ProjectYakuza.Growth.WeaponMod.FireDirectionInvalid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModFireDirectionInvalidTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;
	int32 CaseCount = 0;

	// 잘못된 입력에 대한 계산 차단을 공통으로 검증한다.
	const auto VerifyFailure = [this, &bPassed, &CaseCount](const TCHAR* CaseName, int32 ExtraProjectiles,
		float SpreadAngle, const FVector& BaseDirection)
	{
		++CaseCount;

		FWeaponMods Mods;
		Mods.ExtraProjectiles = ExtraProjectiles;
		Mods.SpreadAngle = SpreadAngle;

		TArray<FVector> Directions;

		bPassed &= TestFalse(CaseName, Mods.TryBuildFireDirections(BaseDirection, Directions));

		bPassed &= TestEqual(FString(CaseName) + TEXT(" - 결과 생성 차단"), Directions.Num(), 0);
	};

	// 추가 탄환 수 및 정수 오버플로 경계값 검증.
	VerifyFailure(TEXT("음수 추가 탄환 차단"), -1, 30.0f, FVector::ForwardVector);

	VerifyFailure(TEXT("최대 발사 수 초과 차단"), 64, 30.0f, FVector::ForwardVector);

	VerifyFailure(TEXT("탄환 수 정수 오버플로 차단"), MAX_int32, 30.0f, FVector::ForwardVector);

	// 확산각 범위 및 비정상 실수 검증.
	VerifyFailure(TEXT("음수 확산각 차단"), 2, -1.0f, FVector::ForwardVector);

	VerifyFailure(TEXT("360도 초과 확산각 차단"), 2, 361.0f, FVector::ForwardVector);

	VerifyFailure(TEXT("NaN 확산각 차단"), 2, std::numeric_limits<float>::quiet_NaN(), FVector::ForwardVector);

	VerifyFailure(TEXT("무한대 확산각 차단"), 2, std::numeric_limits<float>::infinity(), FVector::ForwardVector);

	// 유효한 조준 방향을 만들 수 없는 입력 검증.
	VerifyFailure(TEXT("영벡터 방향 차단"), 2, 30.0f, FVector::ZeroVector);

	// FVector 생성 시 엔진의 NaN 진단이 먼저 개입하지 않도록
	// 정상 벡터를 생성한 이후 개별 성분을 변경한다.
	FVector NaNDirection = FVector::ForwardVector;
	NaNDirection.X = std::numeric_limits<double>::quiet_NaN();

	VerifyFailure(TEXT("NaN 방향 차단"), 2, 30.0f, NaNDirection);

	FVector InfiniteDirection = FVector::ForwardVector;
	InfiniteDirection.Y = std::numeric_limits<double>::infinity();

	VerifyFailure(TEXT("무한대 방향 차단"), 2, 30.0f, InfiniteDirection);

	// 최대 허용값 자체는 정상적으로 계산되어야 한다.
	FWeaponMods MaxMods;
	MaxMods.ExtraProjectiles = 63;
	MaxMods.SpreadAngle = 90.0f;

	TArray<FVector> MaxDirections;

	bPassed &= TestTrue(TEXT("최대 허용 탄환 수 계산 성공"),
		MaxMods.TryBuildFireDirections(FVector::ForwardVector, MaxDirections));

	bPassed &= TestEqual(TEXT("최대 허용 탄환 수 64발"), MaxDirections.Num(), 64);

	AddInfo(FString::Printf(
		TEXT("[FireDirectionInvalid] InvalidCases=%d | MaxCount=%d | Passed=%s"),
		CaseCount, MaxDirections.Num(),
		bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModFireDirectionPreservationTest, "ProjectYakuza.Growth.WeaponMod.FireDirectionPreservation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModFireDirectionPreservationTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	constexpr int32 RepeatCount = 100;

	FWeaponMods Mods;
	Mods.ExtraProjectiles = 4;
	Mods.SpreadAngle = 90.0f;

	// 기본 축에 고정되지 않은 임의의 조준 방향을 사용한다.
	const FVector BaseDirection(3.0, 4.0, 0.0);

	TArray<FVector> Directions;

	if (!TestTrue(TEXT("최초 발사 방향 계산 성공"),
		Mods.TryBuildFireDirections(BaseDirection, Directions)))
	{
		return false;
	}

	if (!TestEqual(TEXT("최초 발사 탄환 수"), Directions.Num(), 5))
	{
		return false;
	}

	// 최초 정상 계산 결과를 비교 기준으로 저장한다.
	const TArray<FVector> OriginalDirections = Directions;

	// 동일한 무기 개조 상태와 조준 방향에서는
	// 반복 계산하더라도 항상 동일한 결과가 나와야 한다.
	for (int32 Index = 0; Index < RepeatCount; ++Index)
	{
		if (!TestTrue(TEXT("반복 발사 방향 계산 성공"),
			Mods.TryBuildFireDirections(BaseDirection, Directions)))
		{
			return false;
		}

		if (!TestTrue(TEXT("반복 계산 결과 및 순서 유지"),
			Directions == OriginalDirections))
		{
			return false;
		}
	}

	// 잘못된 추가 탄환 수로 계산이 실패하더라도
	// 직전 정상 결과는 변경되지 않아야 한다.
	FWeaponMods InvalidMods = Mods;
	InvalidMods.ExtraProjectiles = -1;

	bPassed &= TestFalse(TEXT("잘못된 추가 탄환 수 차단"), InvalidMods.TryBuildFireDirections(BaseDirection, Directions));

	bPassed &= TestTrue(TEXT("탄환 수 오류 이후 기존 결과 보존"), Directions == OriginalDirections);

	// 잘못된 확산각에서도 기존 결과 보존 여부를 확인한다.
	InvalidMods = Mods;
	InvalidMods.SpreadAngle = 361.0f;

	bPassed &= TestFalse(TEXT("잘못된 확산각 차단"), InvalidMods.TryBuildFireDirections(BaseDirection, Directions));

	bPassed &= TestTrue(TEXT("확산각 오류 이후 기존 결과 보존"), Directions == OriginalDirections);

	// 조준 방향이 잘못된 경우에도 기존 출력값을 유지한다.
	bPassed &= TestFalse(TEXT("잘못된 조준 방향 차단"),
		Mods.TryBuildFireDirections(FVector::ZeroVector, Directions));

	bPassed &= TestTrue(TEXT("방향 오류 이후 기존 결과 보존"), Directions == OriginalDirections);

	// 다중 발사 이후 단일 발사로 변경했을 때
	// 이전 배열 요소가 남아 있지 않아야 한다.
	const FWeaponMods DefaultMods;

	if (!TestTrue(TEXT("기본 발사 상태 복귀 성공"), DefaultMods.TryBuildFireDirections(BaseDirection, Directions)))
	{
		return false;
	}

	if (!TestEqual(TEXT("기존 다중 발사 결과 제거"),
		Directions.Num(), 1))
	{
		return false;
	}

	bPassed &= TestTrue(TEXT("기본 조준 방향 복구"), Directions[0].Equals(BaseDirection.GetSafeNormal(), 0.0001));

	AddInfo(FString::Printf(TEXT("[FireDirectionPreservation] Repeats=%d | FinalCount=%d | Passed=%s"),
		RepeatCount, Directions.Num(), bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModExtraDamageValidationTest,"ProjectYakuza.Growth.WeaponMod.ExtraDamageValidation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModExtraDamageValidationTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;
	int32 CaseCount = 0;

	// 추가 탄환 피해 배율만 변경하여
	// 다른 필드의 유효성 검사 영향을 배제한다.
	const auto Verify = [&](const TCHAR* CaseName,float Multiplier,EDataValidationResult ExpectedResult,uint32 ExpectedErrors)
	{
		FWeaponModRow Row;

		Row.ExtraDamageMultiplier.Value = Multiplier;

		// 기존 데이터 검증 헬퍼를 재사용한다.
		bPassed &= WeaponModTest::VerifyValidation(*this,CaseName,Row,ExpectedResult,ExpectedErrors);

		++CaseCount;
	};

	// 1. 정상적인 추가 탄환 피해 배율
	Verify(TEXT("기본 추가 탄환 피해 배율"),
		1.0f,EDataValidationResult::Valid,0);

	Verify(TEXT("병렬 총열 추가 탄환 피해 감소"),
		0.25f,EDataValidationResult::Valid,0);

	Verify(TEXT("추가 탄환 피해 증가"),
		1.5f,EDataValidationResult::Valid,0);

	// 2. 비정상적인 추가 탄환 피해 배율
	Verify(TEXT("추가 탄환 피해 배율 0"),
		0.0f,EDataValidationResult::Invalid,1);

	Verify(TEXT("추가 탄환 피해 배율 음수"),
		-1.0f,EDataValidationResult::Invalid,1);

	Verify(TEXT("추가 탄환 피해 배율 NaN"),
		std::numeric_limits<float>::quiet_NaN(),EDataValidationResult::Invalid,1);

	Verify(TEXT("추가 탄환 피해 배율 Infinity"),
		std::numeric_limits<float>::infinity(),EDataValidationResult::Invalid,1);

	AddInfo(FString::Printf(TEXT("[ExtraDamageValidation] Cases=%d | Passed=%s"),
		CaseCount,bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModExtraDamageEvaluationTest,"ProjectYakuza.Growth.WeaponMod.ExtraDamageEvaluation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModExtraDamageEvaluationTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	// 1. 신규 필드를 설정하지 않은 기존 데이터의 기본값을 확인한다.
	{
		FWeaponModRow DefaultRow;
		FWeaponMods Result;

		if (!TestTrue(TEXT("기본 무기 개조 수치 계산"),DefaultRow.Evaluate(1, Result)))
		{
			return false;
		}

		// 추가 탄환 피해 배율 기본값은 기존 동작을 유지해야 한다.
		bPassed &= TestEqual(TEXT("추가 탄환 피해 배율 기본값"),Result.ExtraDamageMultiplier,1.0f);

		bPassed &= TestEqual(TEXT("전체 피해 배율 기본값"),Result.DamageMultiplier,1.0f);
	}

	// 2. 실제 프로젝트 에셋에 의존하지 않는 임시 커브를 생성한다.
	TStrongObjectPtr<UCurveTable> CurveTable(NewObject<UCurveTable>());

	if (!TestNotNull(TEXT("추가 탄환 피해 테스트 CurveTable 생성"),CurveTable.Get()))
	{
		return false;
	}

	const FName CurveName(TEXT("Test_ExtraDamageMultiplier"));

	FRichCurve& Curve = CurveTable->AddRichCurve(CurveName);

	// 강화 단계에 따라 서로 다른 배율을 반환하도록 설정한다.
	Curve.AddKey(1.0f, 0.25f);
	Curve.AddKey(2.0f, 0.50f);
	Curve.AddKey(3.0f, 0.75f);

	FWeaponModRow Row;

	// 전체 피해 배율과 추가 탄환 피해 배율을 독립적으로 설정한다.
	Row.DamageMultiplier.Value = 1.8f;

	Row.ExtraDamageMultiplier.Value = 1.0f;
	Row.ExtraDamageMultiplier.Curve.CurveTable = CurveTable.Get();
	Row.ExtraDamageMultiplier.Curve.RowName = CurveName;

	const float ExpectedValues[] = {0.25f,0.50f,0.75f};

	// 3. 강화 단계별 배율 계산 결과를 확인한다.
	for (int32 Rank = 1; Rank <= 3; ++Rank)
	{
		FWeaponMods Result;

		const FString Label = FString::Printf(TEXT("추가 탄환 %d단계"), Rank);

		if (!TestTrue(Label + TEXT(" 수치 계산"),Row.Evaluate(Rank, Result)))
		{
			return false;
		}

		bPassed &= TestTrue(Label + TEXT(" 추가 탄환 피해 배율"),
			FMath::IsNearlyEqual(Result.ExtraDamageMultiplier,ExpectedValues[Rank - 1]));

		// 추가 탄환 배율이 전체 피해 배율을 변경하면 안 된다.
		bPassed &= TestTrue(Label + TEXT(" 전체 피해 배율 유지"),
			FMath::IsNearlyEqual(Result.DamageMultiplier,1.8f));

		AddInfo(FString::Printf(TEXT("[ExtraDamageEvaluation] Rank=%d | Damage=%.2f | ExtraDamage=%.2f"),
			Rank,Result.DamageMultiplier,Result.ExtraDamageMultiplier));
	}

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModExtraDamageCombineTest,"ProjectYakuza.Growth.WeaponMod.ExtraDamageCombine",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModExtraDamageCombineTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	// 병렬 총열 III의 무기 개조 수치를 구성한다.
	FWeaponMods ParallelBarrels;

	ParallelBarrels.ExtraProjectiles = 6;
	ParallelBarrels.SpreadAngle = 54.0f;
	ParallelBarrels.ExtraDamageMultiplier = 0.25f;

	// 과충전 탄약 III의 무기 개조 수치를 구성한다.
	FWeaponMods Overcharge;

	Overcharge.DamageMultiplier = 1.8f;
	Overcharge.SpeedMultiplier = 0.65f;

	// 이후 추가 탄환 강화 증강이 존재하는 상황을 가정한다.
	FWeaponMods ExtraDamageBoost;

	ExtraDamageBoost.ExtraDamageMultiplier = 1.2f;

	// 1. 병렬 총열과 전체 피해 증가 효과를 결합한다.
	FWeaponMods Forward = ParallelBarrels;

	if (!TestTrue(TEXT("병렬 총열과 과충전 탄약 결합"),Forward.TryCombine(Overcharge)))
	{
		return false;
	}

	// 전체 피해 배율과 추가 탄환 피해 배율은 독립적으로 유지된다.
	FWeaponMods Expected;

	Expected.ExtraProjectiles = 6;
	Expected.SpreadAngle = 54.0f;
	Expected.DamageMultiplier = 1.8f;
	Expected.SpeedMultiplier = 0.65f;
	Expected.ExtraDamageMultiplier = 0.25f;

	bPassed &= WeaponModTest::VerifyMods(*this,TEXT("전체 피해 및 추가 탄환 배율 독립 결합"),Forward,Expected);

	// 2. 추가 탄환 강화 효과를 결합한다.
	if (!TestTrue(TEXT("추가 탄환 강화 효과 결합"),Forward.TryCombine(ExtraDamageBoost)))
	{
		return false;
	}

	// 0.25 × 1.2 = 0.30
	Expected.ExtraDamageMultiplier = 0.30f;

	bPassed &= WeaponModTest::VerifyMods(*this,TEXT("추가 탄환 피해 배율 곱연산"),Forward,Expected);

	// 3. 반대 순서로 결합하여 결과가 동일한지 확인한다.
	FWeaponMods Reverse = ExtraDamageBoost;

	if (!TestTrue(TEXT("역순 과충전 탄약 결합"),Reverse.TryCombine(Overcharge)))
	{
		return false;
	}

	if (!TestTrue(TEXT("역순 병렬 총열 결합"),Reverse.TryCombine(ParallelBarrels)))
	{
		return false;
	}

	bPassed &= WeaponModTest::VerifyMods(*this,TEXT("추가 탄환 피해 결합 순서 독립성"),Reverse,Forward);

	AddInfo(FString::Printf(TEXT("[ExtraDamageCombine] Damage=%.2f | ExtraDamage=%.2f | Passed=%s"),
		Forward.DamageMultiplier,Forward.ExtraDamageMultiplier,bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModExtraDamageFailureTest,"ProjectYakuza.Growth.WeaponMod.ExtraDamageFailure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModExtraDamageFailureTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	// 실패 전 정상적으로 보유하고 있던 무기 개조 상태를 구성한다.
	FWeaponMods Original;

	Original.ExtraProjectiles = 6;
	Original.SpreadAngle = 54.0f;
	Original.DamageMultiplier = 1.8f;
	Original.ExtraDamageMultiplier = 0.25f;
	Original.SpeedMultiplier = 0.65f;

	// 1. 추가 탄환 피해 배율의 비정상 입력을 검사한다.
	const float InvalidValues[] ={0.0f,-1.0f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()};

	int32 CaseCount = 0;

	for (const float InvalidValue : InvalidValues)
	{
		const FString Label = FString::Printf(TEXT("추가 탄환 비정상 배율 %d"),CaseCount + 1);

		FWeaponMods Incoming;

		// 결합 도중 일부 필드만 변경되는 문제도 함께 검증한다.
		Incoming.ExtraProjectiles = 2;
		Incoming.DamageMultiplier = 1.5f;
		Incoming.ExtraDamageMultiplier = InvalidValue;

		// 기존 결합 실패 및 원본 보존 검사 헬퍼를 재사용한다.
		bPassed &= WeaponModTest::VerifyCombineFailure(*this,*Label,Original,Incoming);

		// 강화 단계별 수치 계산에서도 비정상 값을 거부해야 한다.
		FWeaponModRow Row;

		Row.ExtraDamageMultiplier.Value = InvalidValue;

		FWeaponMods Result = Original;

		bPassed &= TestFalse(Label + TEXT(" Evaluate 실패"),Row.Evaluate(1, Result));

		// Evaluate 실패 시 기존 출력값이 보존되어야 한다.
		bPassed &= WeaponModTest::VerifyMods(*this,*Label,Result,Original,0.0f);

		++CaseCount;
	}

	// 2. 각각의 값은 유효하지만 결합 결과가
	// float 표현 범위를 초과하는 경우를 검사한다.
	FWeaponMods LargeValue = Original;

	LargeValue.ExtraDamageMultiplier = std::numeric_limits<float>::max();

	FWeaponMods OverflowValue;

	OverflowValue.ExtraDamageMultiplier = 2.0f;

	bPassed &= WeaponModTest::VerifyCombineFailure(*this,TEXT("추가 탄환 피해 배율 오버플로 차단"),
		LargeValue,OverflowValue);

	++CaseCount;

	AddInfo(FString::Printf(TEXT("[ExtraDamageFailure] Cases=%d | Passed=%s"),
		CaseCount,bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModProjectileDamageDefaultTest,"ProjectYakuza.Growth.WeaponMod.ProjectileDamageDefault",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModProjectileDamageDefaultTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	// 1. 기본 공격은 기존 피해량을 유지해야 한다.
	{
		FWeaponMods Mods;

		bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("기본 단일 발사"),Mods,{20.0f});
	}

	// 2. 추가 탄환 피해 배율이 존재하더라도
	// 단일 발사에는 영향을 주지 않아야 한다.
	{
		FWeaponMods Mods;

		Mods.ExtraDamageMultiplier = 0.25f;

		bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("추가 배율이 설정된 단일 발사"),Mods,{20.0f});
	}

	// 3. 직선 다중 발사는 첫 번째 탄환만 기본 피해를 유지한다.
	{
		FWeaponMods Mods;

		Mods.ExtraProjectiles = 2;
		Mods.SpreadAngle = 0.0f;
		Mods.ExtraDamageMultiplier = 0.25f;

		bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("직선 다중 발사"),Mods,{20.0f, 5.0f, 5.0f});
	}

	// 4. 전체 피해 증가와 추가 탄환 배율을 함께 적용한다.
	// 전체 피해 배율이 중복 적용되는 문제를 검증한다.
	{
		FWeaponMods Mods;

		Mods.ExtraProjectiles = 2;
		Mods.SpreadAngle = 0.0f;
		Mods.DamageMultiplier = 1.8f;
		Mods.ExtraDamageMultiplier = 0.25f;

		bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("직선 다중 발사 및 공통 피해 증가"),Mods,{36.0f, 9.0f, 9.0f});
	}

	// 5. 추가 탄환 배율 기본값에서는
	// 모든 투사체가 동일한 피해량을 가져야 한다.
	{
		FWeaponMods Mods;

		Mods.ExtraProjectiles = 2;
		Mods.SpreadAngle = 24.0f;

		bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("기존 다중 발사 동작 호환"),Mods,{20.0f, 20.0f, 20.0f});
	}

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FWeaponModProjectileDamageSpreadTest,
	"ProjectYakuza.Growth.WeaponMod.ProjectileDamageSpread",
	EAutomationTestFlags::EditorContext |
	EAutomationTestFlags::ProductFilter)

bool FWeaponModProjectileDamageSpreadTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	// 병렬 총열의 추가 탄환 피해 배율을 공통으로 사용한다.
	FWeaponMods Mods;

	Mods.ExtraDamageMultiplier = 0.25f;

	// 1. 병렬 총열 I
	// 중앙 탄환 1발과 추가 탄환 2발
	Mods.ExtraProjectiles = 2;
	Mods.SpreadAngle = 24.0f;

	bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("병렬 총열 I"),Mods,{5.0f, 20.0f, 5.0f});

	// 2. 병렬 총열 II
	// 중앙 탄환 1발과 추가 탄환 4발
	Mods.ExtraProjectiles = 4;
	Mods.SpreadAngle = 40.0f;

	bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("병렬 총열 II"),Mods,{5.0f, 5.0f, 20.0f, 5.0f, 5.0f});

	// 3. 병렬 총열 III
	// 중앙 탄환 1발과 추가 탄환 6발
	Mods.ExtraProjectiles = 6;
	Mods.SpreadAngle = 54.0f;

	bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("병렬 총열 III"),Mods,{5.0f, 5.0f, 5.0f, 20.0f, 5.0f, 5.0f, 5.0f});

	// 4. 2발 발사 시 기본 탄환과 추가 탄환의 피해를 균등 배분한다.
	Mods.ExtraProjectiles = 1;
	Mods.SpreadAngle = 20.0f;

	bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("짝수 2발 균등 배분"),Mods,{12.5f, 12.5f});

	// 5. 4발 발사 시 중앙 두 탄환만 기본 피해를 나눠 가진다.
	Mods.ExtraProjectiles = 3;
	Mods.SpreadAngle = 30.0f;

	bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("짝수 4발 좌우 대칭"),Mods,{5.0f, 12.5f, 12.5f, 5.0f});

	// 6. 발사 수가 증가하더라도 중앙 인덱스 판정이 유지되어야 한다.
	Mods.ExtraProjectiles = 5;
	Mods.SpreadAngle = 50.0f;

	bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("짝수 6발 좌우 대칭"),Mods,{5.0f, 5.0f, 12.5f, 12.5f, 5.0f, 5.0f});

	// 7. 추가 탄환 피해 증가 효과도 동일한 배분 규칙을 따른다.
	Mods.ExtraProjectiles = 3;
	Mods.SpreadAngle = 30.0f;
	Mods.ExtraDamageMultiplier = 1.5f;

	bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("짝수 발사 추가 탄환 피해 증가"),Mods,{30.0f, 25.0f, 25.0f, 30.0f});

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModProjectileDamageCircleTest,"ProjectYakuza.Growth.WeaponMod.ProjectileDamageCircle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModProjectileDamageCircleTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	FWeaponMods Mods;

	Mods.SpreadAngle = 360.0f;
	Mods.ExtraDamageMultiplier = 0.25f;

	// 1. 전방위 홀수 발사에서도 첫 번째 탄환이
	// 기본 조준 방향의 피해량을 유지한다.
	Mods.ExtraProjectiles = 2;

	bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("360도 홀수 3발"),Mods,{20.0f, 5.0f, 5.0f});

	// 2. 전방위 짝수 발사는 일반 부채꼴의
	// 중앙 두 탄환 균등 배분 규칙을 적용하지 않는다.
	Mods.ExtraProjectiles = 3;

	bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("360도 짝수 4발"),Mods,{20.0f, 5.0f, 5.0f, 5.0f});

	// 3. 전방위 8발 발사 검증
	Mods.ExtraProjectiles = 7;

	bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("360도 전방위 8발"),Mods,{20.0f, 5.0f, 5.0f, 5.0f,5.0f, 5.0f, 5.0f, 5.0f});

	// 4. 현재 허용된 최대 발사 수인 64발을 검증한다.
	Mods.ExtraProjectiles = 63;

	TArray<float> ExpectedDamages;

	// 모든 탄환을 추가 탄환 피해량으로 초기화한 뒤
	// 첫 번째 탄환만 기본 피해량으로 설정한다.
	ExpectedDamages.Init(5.0f, 64);
	ExpectedDamages[0] = 20.0f;

	bPassed &= WeaponModTest::VerifyProjectileDamage(*this,TEXT("360도 최대 64발"),Mods,ExpectedDamages);

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FWeaponModProjectileDamageInvalidTest,
	"ProjectYakuza.Growth.WeaponMod.ProjectileDamageInvalid",
	EAutomationTestFlags::EditorContext |
	EAutomationTestFlags::ProductFilter)

bool FWeaponModProjectileDamageInvalidTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;
	int32 CaseCount = 0;

	// 계산 실패 시 기존 출력값이 변경되지 않아야 한다.
	const auto VerifyFailure = [&](const TCHAR* CaseName,const FWeaponMods& Mods,int32 ProjectileIndex,float CommonDamage)
	{
		constexpr float OriginalDamage = 123.0f;

		float Result = OriginalDamage;

		const FString Label(CaseName);

		// 잘못된 입력에 대해 계산이 실패해야 한다.
		bPassed &= TestFalse(Label + TEXT(" - 계산 차단"),Mods.TryGetProjectileDamage
			(ProjectileIndex,CommonDamage,Result));

		// 실패한 계산 결과가 기존 데이터를 덮어쓰면 안 된다.
		bPassed &= TestEqual(Label + TEXT(" - 기존 출력값 보존"),Result,OriginalDamage);

		++CaseCount;
	};

	// 정상적인 병렬 총열 I 설정을 기준으로 사용한다.
	FWeaponMods BaseMods;

	BaseMods.ExtraProjectiles = 2;
	BaseMods.SpreadAngle = 24.0f;
	BaseMods.ExtraDamageMultiplier = 0.25f;

	// 1. 발사 인덱스 범위 검사
	VerifyFailure(TEXT("음수 탄환 인덱스"),BaseMods,-1,20.0f);

	VerifyFailure(TEXT("탄환 인덱스 범위 초과"),BaseMods,3,20.0f);

	// 2. 발사 수 범위 검사
	{
		FWeaponMods Mods = BaseMods;

		Mods.ExtraProjectiles = -1;

		VerifyFailure(TEXT("음수 추가 탄환 수"),Mods,0,20.0f);

		Mods.ExtraProjectiles = 64;

		VerifyFailure(TEXT("최대 발사 수 초과"),Mods,0,20.0f);

		Mods.ExtraProjectiles = MAX_int32;

		VerifyFailure(TEXT("발사 수 정수 오버플로 방지"),Mods,0,20.0f);
	}

	// 3. 비정상 확산각 검사
	{
		FWeaponMods Mods = BaseMods;

		Mods.SpreadAngle = -1.0f;

		VerifyFailure(TEXT("음수 확산각"),Mods,0,20.0f);

		Mods.SpreadAngle = 361.0f;

		VerifyFailure(TEXT("확산각 최대 범위 초과"),Mods,0,20.0f);

		Mods.SpreadAngle = std::numeric_limits<float>::quiet_NaN();

		VerifyFailure(TEXT("확산각 NaN"),Mods,0,20.0f);
	}

	// 4. 공통 피해량과 추가 탄환 배율의 비정상 입력 검사
	const float InvalidValues[] = {0.0f,-1.0f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity()};

	for (const float InvalidValue : InvalidValues)
	{
		VerifyFailure(TEXT("비정상 공통 피해량"),BaseMods,0,InvalidValue);

		FWeaponMods Mods = BaseMods;

		Mods.ExtraDamageMultiplier = InvalidValue;

		VerifyFailure(TEXT("비정상 추가 탄환 피해 배율"),Mods,0,20.0f);
	}

	// 5. 개별 입력값은 유효하지만 최종 곱연산에서
	// float 표현 범위를 초과하는 경우를 차단한다.
	{
		FWeaponMods Mods = BaseMods;

		Mods.ExtraDamageMultiplier = 2.0f;

		VerifyFailure(TEXT("최종 피해량 오버플로"),Mods,0,std::numeric_limits<float>::max());
	}

	// 6. 지나치게 작은 수치의 곱연산으로
	// 최종 피해량이 0이 되는 경우를 차단한다.
	{
		FWeaponMods Mods = BaseMods;

		Mods.ExtraDamageMultiplier = std::numeric_limits<float>::min();

		VerifyFailure(TEXT("최종 피해량 언더플로"),Mods,0,std::numeric_limits<float>::min());
	}

	AddInfo(FString::Printf(TEXT("[ProjectileDamageInvalid] Cases=%d | Passed=%s"),CaseCount,bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 기본 투사체의 관통 횟수와 무기 개조 관통 횟수가
 * 정상적으로 합산되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModProjectilePierceTest,"ProjectYakuza.Growth.WeaponMod.ProjectilePierce",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWeaponModProjectilePierceTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	// 관통 횟수 계산에 필요한 입력값과 기대 결과를 정의한다.
	struct FPierceCase
	{
		const TCHAR* Name;
		int32 BasePierce;
		int32 ModPierce;
		int32 ExpectedPierce;
	};

	// 기본 상태, 무기 자체 관통, 증강 관통,
	// 복합 합산 및 int32 최대 경계값을 검증한다.
	const FPierceCase Cases[] =
	{
		{ TEXT("Default"), 0, 0, 0 },
		{ TEXT("BaseOnly"), 2, 0, 2 },
		{ TEXT("ModOnly"), 0, 3, 3 },
		{ TEXT("Combined"), 2, 3, 5 },
		{ TEXT("MaxBoundary"), MAX_int32 - 1, 1, MAX_int32 }
	};

	for (const FPierceCase& Case : Cases)
	{
		// 기존 테스트용 투사체 생성 헬퍼를 재사용한다.
		FProjectileSpawnParams Base = WeaponModTest::MakeProjectileParams();

		Base.PierceCount = Case.BasePierce;

		// 관통 이외의 개조 수치는 기본값을 유지한다.
		FWeaponMods Mods;
		Mods.PierceCount = Case.ModPierce;

		// 기존 발사 데이터에서 관통 횟수만 변경되어야 한다.
		FProjectileSpawnParams Expected = Base;
		Expected.PierceCount = Case.ExpectedPierce;

		FProjectileSpawnParams Result;

		// 정상적인 입력값은 계산에 성공해야 한다.
		if (!TestTrue(FString::Printf(TEXT("%s - 관통 계산 성공"), Case.Name),
			Mods.TryApplyToProjectile(Base, Result)))
		{
			bPassed = false;
			continue;
		}

		// 관통 횟수와 기존 투사체 수치를 함께 검증한다.
		bPassed &= WeaponModTest::VerifyProjectileParams(*this, Case.Name, Result, Expected);

		// 계산 과정에서 원본 관통 횟수가 변경되면 안 된다.
		bPassed &= TestEqual(FString::Printf(TEXT("%s - 원본 관통 유지"), Case.Name),
			Base.PierceCount,Case.BasePierce);
	}

	AddInfo(FString::Printf(TEXT("[ProjectilePierce] Cases=%d | Passed=%s"),
		static_cast<int32>(UE_ARRAY_COUNT(Cases)),bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 잘못된 관통 횟수와 정수 오버플로를 차단하고
 * 계산 실패 시 기존 출력 데이터가 보존되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModProjectilePierceInvalidTest,"ProjectYakuza.Growth.WeaponMod.ProjectilePierceInvalid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWeaponModProjectilePierceInvalidTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	// 실패해야 하는 기본 관통 횟수와 개조 관통 횟수이다.
	struct FInvalidPierceCase
	{
		const TCHAR* Name;
		int32 BasePierce;
		int32 ModPierce;
	};

	const FInvalidPierceCase Cases[] =
	{
		// 기본 투사체의 관통 횟수가 음수인 경우.
		{ TEXT("NegativeBase"), -1, 0 },

		// 무기 개조 관통 횟수가 음수인 경우.
		{ TEXT("NegativeMod"), 0, -1 },

		// 합산 결과가 양수여도 음수 입력 자체를 차단해야 한다.
		{ TEXT("NegativeOffset"), -1, 5 },

		// 합산 결과가 int32 최대 범위를 초과하는 경우.
		{ TEXT("Overflow"), MAX_int32, 1 },

		// 양쪽 입력값이 모두 최대값인 경우.
		{ TEXT("DoubleMax"), MAX_int32, MAX_int32 }
	};

	for (const FInvalidPierceCase& Case : Cases)
	{
		FProjectileSpawnParams Base = WeaponModTest::MakeProjectileParams();

		Base.PierceCount = Case.BasePierce;

		FWeaponMods Mods;
		Mods.PierceCount = Case.ModPierce;

		// 기존 실패 검증 헬퍼를 재사용하여 계산 거부와
		// 기존 출력 데이터 보존을 동시에 확인한다.
		bPassed &= WeaponModTest::VerifyProjectileFailure(*this, Case.Name, Mods, Base);
	}

	AddInfo(FString::Printf(TEXT("[ProjectilePierceInvalid] Cases=%d | Passed=%s"),
		static_cast<int32>(UE_ARRAY_COUNT(Cases)),bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR