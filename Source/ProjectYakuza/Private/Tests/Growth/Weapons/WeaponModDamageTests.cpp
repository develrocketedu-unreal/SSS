#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "WeaponModTestHelpers.h"
#include "Misc/AutomationTest.h"
#include "Growth/WeaponModTypes.h"
#include "Combat/Projectile/ProjectileTypes.h"
#include "Engine/CurveTable.h"
#include "Curves/RichCurve.h"
#include "UObject/StrongObjectPtr.h"
#include <limits>

namespace WeaponModTest
{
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

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
