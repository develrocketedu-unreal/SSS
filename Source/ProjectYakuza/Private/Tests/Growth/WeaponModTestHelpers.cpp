#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "WeaponModTestHelpers.h"
#include "GameplayEffect.h"
#include "GameFramework/Actor.h"

namespace WeaponModTest
{
	/**
	 * 무기 개조 데이터의 유효성 검사 결과와 오류 개수를 검증한다.
	 *
	 * 각 검사마다 새로운 Context를 생성하여
	 * 이전 검사에서 발생한 오류가 누적되지 않도록 한다.
	 */
	bool VerifyValidation(FAutomationTestBase& Test, const TCHAR* CaseName, const FWeaponModRow& Row, EDataValidationResult ExpectedResult, uint32 ExpectedErrors)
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
	bool VerifyMods(FAutomationTestBase& Test, const TCHAR* CaseName, const FWeaponMods& Actual, const FWeaponMods& Expected, float Tolerance)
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
	bool VerifyCombineFailure(FAutomationTestBase& Test, const TCHAR* CaseName, const FWeaponMods& Original, const FWeaponMods& Incoming)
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
	FProjectileSpawnParams MakeProjectileParams()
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
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
