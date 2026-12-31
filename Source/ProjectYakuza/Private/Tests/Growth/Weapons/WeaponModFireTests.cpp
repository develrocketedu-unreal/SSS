#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "WeaponModTestHelpers.h"
#include "Misc/AutomationTest.h"
#include "Growth/WeaponModTypes.h"
#include "Combat/Projectile/ProjectileTypes.h"
#include "GameplayEffect.h"
#include "GameFramework/Actor.h"
#include <limits>

namespace WeaponModTest
{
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

		// 개조 적용 전 투사체의 기본 최대 이동 거리를 계산한다.
		const float BaseRange = Base.Speed * Base.LifeTime;

		// 공통 사거리 계산 함수가 정상적으로 동작하는지 확인한다.
		float CalculatedRange = 0.0f;

		if (!TestTrue(Label + TEXT(" - 공통 사거리 계산 성공"),
			Mods.TryCalculateRange(BaseRange, CalculatedRange)))
		{
			bPassed = false;
			return;
		}

		// 탄속 배율과 관계없이 예상 사거리가 계산되어야 한다.
		bPassed &= TestTrue(Label + TEXT(" - 공통 사거리 일치"),
			FMath::IsNearlyEqual(CalculatedRange, ExpectedRange, 0.001f));

		if (!TestTrue(Label + TEXT(" - 계산 성공"), Mods.TryApplyToProjectile(Base, Result)))
		{
			bPassed = false;

			return;
		}

		// 최종 탄속 및 수명을 각각 검증한다.
		bPassed &= TestEqual(Label + TEXT(" - 탄속"), Result.Speed, ExpectedSpeed);

		bPassed &= TestEqual(Label + TEXT(" - 수명"), Result.LifeTime, ExpectedLifeTime);

		// 공통 사거리 계산 결과와 실제 투사체 최대 이동 거리가
		// 서로 일치하는지 확인한다.
		bPassed &= TestTrue(Label + TEXT(" - 공통 사거리와 투사체 거리 일치"),
			FMath::IsNearlyEqual(CalculatedRange, Result.Speed * Result.LifeTime, 0.001f));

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
 * 공통 사거리 계산의 비정상 입력 차단과
 * 계산 실패 시 기존 출력값 보존을 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWeaponModCalculateRangeInvalidTest, "ProjectYakuza.Growth.WeaponMod.CalculateRangeInvalid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FWeaponModCalculateRangeInvalidTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;
	int32 CaseCount = 0;

	// 계산 실패 시 변경되지 않아야 하는 기존 출력값이다.
	constexpr float OriginalRange = 1234.0f;

	// 비정상적인 부동소수점 입력을 준비한다.
	const float NaN = std::numeric_limits<float>::quiet_NaN();
	const float Infinity = std::numeric_limits<float>::infinity();
	const float MaxValue = std::numeric_limits<float>::max();

	// 각 실패 조건에 필요한 입력값을 하나의 구조체로 관리한다.
	struct FInvalidRangeCase
	{
		const TCHAR* Name;
		float BaseRange;
		float RangeMultiplier;
	};

	const FInvalidRangeCase Cases[] =
	{
		// 기본 사거리 유효성 검사
		{ TEXT("기본 사거리 0"), 0.0f, 1.0f },
		{ TEXT("기본 사거리 음수"), -100.0f, 1.0f },
		{ TEXT("기본 사거리 NaN"), NaN, 1.0f },
		{ TEXT("기본 사거리 무한대"), Infinity, 1.0f },

		// 사거리 배율 유효성 검사
		{ TEXT("사거리 배율 0"), 1000.0f, 0.0f },
		{ TEXT("사거리 배율 음수"), 1000.0f, -1.0f },
		{ TEXT("사거리 배율 NaN"), 1000.0f, NaN },
		{ TEXT("사거리 배율 무한대"), 1000.0f, Infinity },

		// 입력값은 정상이지만 곱셈 결과가 유효하지 않은 경우
		{ TEXT("사거리 계산 오버플로"), MaxValue, 2.0f }
	};

	for (const FInvalidRangeCase& Case : Cases)
	{
		++CaseCount;

		FWeaponMods Mods;
		Mods.RangeMultiplier = Case.RangeMultiplier;

		float Result = OriginalRange;

		const FString Label(Case.Name);

		// 비정상적인 사거리 계산은 반드시 실패해야 한다.
		bPassed &= TestFalse(Label + TEXT(" - 계산 실패"), Mods.TryCalculateRange(Case.BaseRange, Result));

		// 계산 실패로 기존 사거리 정보가 손상되면 안 된다.
		bPassed &= TestEqual(Label + TEXT(" - 기존 출력값 보존"), Result, OriginalRange);
	}

	AddInfo(FString::Printf(TEXT("[CalculateRangeInvalid] Cases=%d | Passed=%s"),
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
