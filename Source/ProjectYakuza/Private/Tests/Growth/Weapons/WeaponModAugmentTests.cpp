#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "WeaponModTestContext.h"
#include "Misc/AutomationTest.h"
#include "Growth/GrowthComponent.h"
#include "Engine/DataTable.h"
#include "Engine/CurveTable.h"
#include "UObject/StrongObjectPtr.h"
#include "AbilitySystem/AugmentTags.h"
#include "GameplayEffect.h"
#include "Curves/RichCurve.h"
#include "Misc/DataValidation.h"
#include "Growth/WeaponModTypes.h"
#include "Abilities/GameplayAbility.h"
#include "AbilitySystem/Abilities/GA_BasicFire.h"
#include "AbilitySystemComponent.h"
#include "GameplayAbilitySpec.h"
#include "GameFramework/Actor.h"
#include "Misc/ScopeExit.h"

/**
 * 무기 개조 데이터와 GameplayAbility 및 GameplayEffect의
 * 정상적인 복합 지정과 금지된 조합을 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentWeaponModValidationTest,"ProjectYakuza.Growth.Augment.WeaponModValidation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentWeaponModValidationTest::RunTest(const FString& Parameters)
{
    bool bPassed = true;

    // 테스트 중 임시 데이터테이블이 GC로 제거되지 않도록 유지한다.
    TStrongObjectPtr<UDataTable> WeaponTable(AugmentTest::MakeWeaponModTable());

    if (!TestNotNull(TEXT("무기 개조 테이블 생성"),WeaponTable.Get()))
    {
        return false;
    }

    // 기존 프로젝트의 정상적인 지속형 GE를 사용한다.
    UClass* EffectClass = LoadClass<UGameplayEffect>(nullptr,TEXT("/Game/Game/Gameplay/Growth/Effects/GE_AttackSpeed_Boost.GE_AttackSpeed_Boost_C"));

    // 실제 패시브 GA 제작 전까지 기존 구체 Ability를 재사용한다.
    UClass* AbilityClass = LoadClass<UGameplayAbility>(nullptr,TEXT("/Game/Game/AbilitySystem/Abilities/GA_BasicFire_Player.GA_BasicFire_Player_C"));

    if (!TestNotNull(TEXT("지속형 GE 로드"), EffectClass) || !TestNotNull(TEXT("구체 GA 로드"), AbilityClass))
    {
        return false;
    }

    // 모든 테스트에서 공통으로 사용할 정상 무기 개조 데이터를 구성한다.
    FAugmentRow BaseRow = AugmentTest::MakeValidationRow();

    BaseRow.WeaponMod.DataTable = WeaponTable.Get();
    BaseRow.WeaponMod.RowName = FName(TEXT("ParallelBarrels"));

    // 1. GA나 GE가 없는 순수 무기 개조를 허용한다.
    {
        FAugmentRow Row = BaseRow;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("순수 무기 개조 허용"),Row,EDataValidationResult::Valid,0);
    }

    // 2. 지속형 GE와 무기 개조를 함께 지정할 수 있다.
    {
        FAugmentRow Row = BaseRow;

        Row.EffectClass = EffectClass;
        Row.MagnitudeTag = AugmentTags::AttackSpeedMultiplier;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("GE 및 무기 개조 복합 지정 허용"),Row,EDataValidationResult::Valid,0);
    }

    // 3. 조건부 GA와 무기 개조를 함께 지정할 수 있다.
    {
        FAugmentRow Row = BaseRow;

        Row.AbilityClass = AbilityClass;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("GA 및 무기 개조 복합 지정 허용"),Row,EDataValidationResult::Valid,0);
    }

    // 4. 무기 개조가 존재하더라도 GA와 GE를
    // 동시에 지정하는 기존 금지 규칙은 유지한다.
    {
        FAugmentRow Row = BaseRow;

        Row.AbilityClass = AbilityClass;
        Row.EffectClass = EffectClass;
        Row.MagnitudeTag = AugmentTags::AttackSpeedMultiplier;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("GA와 GE 및 무기 개조 동시 지정 차단"),Row,EDataValidationResult::Invalid,1,TEXT("Passive:"));
    }

    // 5. 순수 무기 개조에는 GE 전용 SetByCaller 태그를
    // 지정할 수 없다.
    {
        FAugmentRow Row = BaseRow;

        Row.MagnitudeTag = AugmentTags::AttackSpeedMultiplier;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("순수 무기 개조의 MagnitudeTag 지정 차단"),Row,EDataValidationResult::Invalid,1,TEXT("MagnitudeTag:"));
    }

    // 6. 액티브 증강에 무기 개조 데이터를 직접 지정할 수 없다.
    {
        FAugmentRow Row = BaseRow;

        Row.Kind = EAugmentKind::Active;
        Row.AbilityClass = AbilityClass;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("액티브 증강의 무기 개조 지정 차단"),Row,EDataValidationResult::Invalid,1,TEXT("WeaponMod:"));
    }

    // 7. 대체 보상에 영구적인 무기 개조를 지정할 수 없다.
    {
        FAugmentRow Row = BaseRow;

        Row.Kind = EAugmentKind::Reward;
        Row.Source = EAugmentSource::Fallback;
        Row.RewardType = ERewardType::Currency;
        Row.MaxRank = 1;
        Row.Magnitude.Value = 100.0f;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("대체 보상의 무기 개조 지정 차단"),Row,EDataValidationResult::Invalid,1,TEXT("WeaponMod:"));
    }

    // 8. 히든 진화로 획득하는 패시브도 무기 개조를 사용할 수 있다.
    {
        FAugmentRow Row = BaseRow;

        Row.Source = EAugmentSource::Evolution;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("진화 전용 패시브의 무기 개조 허용"),Row,EDataValidationResult::Valid,0);
    }

    AddInfo(FString::Printf(TEXT("[WeaponModValidation] Cases=8 | Passed=%s"),bPassed ? TEXT("True") : TEXT("False")));

    return bPassed;
}



/**
 * 증강 데이터에서 참조하는 무기 개조 데이터테이블의
 * 타입, 행 이름, 행 존재 여부 및 내부 수치를 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentWeaponModReferenceTest,"ProjectYakuza.Growth.Augment.WeaponModReference",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentWeaponModReferenceTest::RunTest(const FString& Parameters)
{
    bool bPassed = true;

    // 정상 및 비정상 행이 등록된 무기 개조 테이블을 생성한다.
    TStrongObjectPtr<UDataTable> WeaponTable(AugmentTest::MakeWeaponModTable());

    if (!TestNotNull(TEXT("무기 개조 테이블 생성"),WeaponTable.Get()))
    {
        return false;
    }

    // 잘못된 RowStruct 참조를 검증하기 위한 별도 테이블.
    TStrongObjectPtr<UDataTable> WrongTable(NewObject<UDataTable>());

    if (!TestNotNull(TEXT("잘못된 타입의 테스트 테이블 생성"),WrongTable.Get()))
    {
        return false;
    }

    // FWeaponModRow 대신 FAugmentRow를 지정하여
    // 잘못된 데이터테이블 참조를 재현한다.
    WrongTable->RowStruct = FAugmentRow::StaticStruct();

    const FName ValidName(TEXT("ParallelBarrels"));

    FAugmentRow BaseRow = AugmentTest::MakeValidationRow();

    BaseRow.WeaponMod.DataTable = WeaponTable.Get();
    BaseRow.WeaponMod.RowName = ValidName;

    // 1. 실제 존재하는 무기 개조 행을 정상적으로 참조한다.
    {
        FAugmentRow Row = BaseRow;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("정상 무기 개조 행 참조"),
            Row,EDataValidationResult::Valid,0);
    }

    // 2. 행 이름만 존재하고 데이터테이블이 없는 경우를 차단한다.
    {
        FAugmentRow Row = BaseRow;

        Row.WeaponMod.DataTable = nullptr;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("무기 개조 테이블 누락 차단"),
            Row,EDataValidationResult::Invalid,1,TEXT("데이터테이블이 지정되지 않았습니다"));
    }

    // 3. 테이블은 존재하지만 행 이름이 없는 경우를 차단한다.
    {
        FAugmentRow Row = BaseRow;

        Row.WeaponMod.RowName = NAME_None;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("무기 개조 행 이름 누락 차단"),
            Row,EDataValidationResult::Invalid,1,TEXT("행 이름이 지정되지 않았습니다"));
    }

    // 4. 무기 개조용 구조체가 아닌 테이블 참조를 차단한다.
    {
        FAugmentRow Row = BaseRow;

        Row.WeaponMod.DataTable = WrongTable.Get();

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("잘못된 RowStruct 차단"),
            Row,EDataValidationResult::Invalid,1,TEXT("FWeaponModRow"));
    }

    // 5. 테이블에 존재하지 않는 행을 참조하는 경우를 차단한다.
    {
        FAugmentRow Row = BaseRow;

        Row.WeaponMod.RowName = FName(TEXT("MissingWeaponMod"));

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("존재하지 않는 무기 개조 행 차단"),
            Row,EDataValidationResult::Invalid,1,TEXT("MissingWeaponMod"));
    }

    // 6. 정상적으로 참조했더라도 하위 데이터의
    // 추가 탄환 수가 잘못된 경우 오류를 전달해야 한다.
    {
        FAugmentRow Row = BaseRow;

        Row.WeaponMod.RowName = FName(TEXT("InvalidProjectiles"));

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("하위 무기 데이터의 잘못된 탄환 수 검출"),
            Row,EDataValidationResult::Invalid,1,TEXT("ExtraProjectiles:"));
    }

    // 7. 하위 무기 데이터의 확산각 오류도 전달해야 한다.
    {
        FAugmentRow Row = BaseRow;

        Row.WeaponMod.RowName = FName(TEXT("InvalidSpread"));

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("하위 무기 데이터의 잘못된 확산각 검출"),
            Row,EDataValidationResult::Invalid,1,TEXT("SpreadAngle:"));
    }

    // 8. 무기 개조 연결이 없는 순수 패시브에
    // GA와 GE도 없다면 적용 방식 누락으로 처리한다.
    {
        FAugmentRow Row = BaseRow;

        Row.WeaponMod = FDataTableRowHandle();

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("전체 패시브 적용 방식 누락 차단"),
            Row,EDataValidationResult::Invalid,1,TEXT("Passive:"));
    }

    AddInfo(FString::Printf(TEXT("[WeaponModReference] Cases=8 | Passed=%s"),bPassed ? TEXT("True") : TEXT("False")));

    return bPassed;
}

/**
 * 현재 보유한 여러 증강을 기준으로
 * 최종 무기 개조 수치가 정상적으로 계산되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentWeaponModBuildTest, "ProjectYakuza.Growth.Augment.WeaponModBuild",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentWeaponModBuildTest::RunTest(const FString& Parameters)
{
	FWeaponModTestContext Context;

	// 테스트 도중 실패하더라도 임시 World를 정리한다.
	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("테스트 환경 생성"), Context.InitializeWeaponTest()))
	{
		return false;
	}

	TMap<FName, int32> Ranks;
	FWeaponMods Result;

	// 기본값 반환 여부를 확인하기 위해 임의의 기존 수치를 지정한다.
	Result.ExtraProjectiles = 99;
	Result.DamageMultiplier = 3.0f;

	// 1. 보유 증강이 없으면 기본 무기 상태로 계산되어야 한다.
	TestTrue(TEXT("빈 보유 목록 계산 성공"), Context.Build(Ranks, Result));

	TestEqual(TEXT("기본 추가 탄환 수 복원"), Result.ExtraProjectiles, 0);

	TestEqual(TEXT("기본 피해량 배율 복원"), Result.DamageMultiplier, 1.0f);

	// 2. 서로 다른 무기 개조 증강을 보유한다.
	Ranks.Add(Context.MultiId, 1);
	Ranks.Add(Context.PierceId, 1);

	// 무기 개조가 없는 증강은 계산 결과에 영향을 주지 않아야 한다.
	Ranks.Add(Context.NormalId, 1);

	if (!TestTrue(TEXT("복수 증강 재계산 성공"), Context.Build(Ranks, Result)))
	{
		return false;
	}

	TestEqual(TEXT("추가 탄환 합산"), Result.ExtraProjectiles, 2);
	TestEqual(TEXT("관통 횟수 합산"), Result.PierceCount, 2);
	TestEqual(TEXT("피해량 배율 적용"), Result.DamageMultiplier, 1.5f);

	TestEqual(TEXT("기본 탄속 유지"), Result.SpeedMultiplier, 1.0f);
	TestEqual(TEXT("기본 사거리 유지"), Result.RangeMultiplier, 1.0f);
	TestEqual(TEXT("기본 충돌 반경 유지"), Result.RadiusMultiplier, 1.0f);
	TestEqual(TEXT("기본 확산각 유지"), Result.SpreadAngle, 0.0f);

	// 3. 동일한 보유 상태를 반복 계산해도 중복 누적되지 않아야 한다.
	TestTrue(TEXT("동일 증강 재계산 성공"), Context.Build(Ranks, Result));

	TestEqual(TEXT("추가 탄환 중복 누적 방지"), Result.ExtraProjectiles, 2);

	TestEqual(TEXT("피해량 중복 누적 방지"), Result.DamageMultiplier, 1.5f);

	// 사전 계산만으로 실제 캐시가 변경되면 안 된다.
	TestEqual(TEXT("사전 계산 시 실제 캐시 유지"), Context.Growth->GetWeaponMods().ExtraProjectiles, 0);

	AddInfo(FString::Printf(TEXT("[WeaponModBuild] Extra=%d | Pierce=%d | Damage=%.2f"),
		Result.ExtraProjectiles, Result.PierceCount, Result.DamageMultiplier));

	return !HasAnyErrors();
}

/**
 * 동일한 무기 개조 증강을 반복 선택했을 때
 * 이전 강화 단계의 수치가 중복 누적되지 않는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentWeaponModRankUpdateTest, "ProjectYakuza.Growth.Augment.WeaponModRankUpdate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentWeaponModRankUpdateTest::RunTest(const FString& Parameters)
{
	FWeaponModTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("테스트 환경 생성"), Context.InitializeWeaponTest()))
	{
		return false;
	}

	// 강화 단계별 추가 탄환 수를 정의할 임시 커브를 생성한다.
	TStrongObjectPtr<UCurveTable> CurveTable(NewObject<UCurveTable>());

	if (!TestNotNull(TEXT("강화 단계 커브 생성"), CurveTable.Get()))
	{
		return false;
	}

	const FName CurveName(TEXT("TestRankProjectiles"));

	FRichCurve& Curve = CurveTable->AddRichCurve(CurveName);

	Curve.AddKey(1.0f, 2.0f);
	Curve.AddKey(2.0f, 4.0f);
	Curve.AddKey(3.0f, 6.0f);

	// 강화 단계별 계산이 가능한 무기 개조 행을 생성한다.
	FWeaponModRow WeaponRow;

	WeaponRow.ExtraProjectiles.Value = 1.0f;
	WeaponRow.ExtraProjectiles.Curve.CurveTable = CurveTable.Get();
	WeaponRow.ExtraProjectiles.Curve.RowName = CurveName;

	const FName WeaponName(TEXT("RankProjectiles"));
	const FName AugmentId(TEXT("TestRankMultiShot"));

	Context.WeaponTable->AddRow(WeaponName, WeaponRow);
	Context.AddWeaponAugment(AugmentId, WeaponName);

	UGrowthComponent* Growth = Context.Growth;

	// 실제 증강 선택을 통해 1단계부터 3단계까지 강화한다.
	for (int32 Rank = 1; Rank <= 3; ++Rank)
	{
		Context.PrepareSelection(AugmentId);

		if (!TestTrue(FString::Printf(TEXT("%d단계 증강 선택 성공"), Rank), Growth->TrySelectAugment(AugmentId)))
		{
			return false;
		}

		const FWeaponMods Result = Growth->GetWeaponMods();

		// 현재 강화 단계의 최종 수치만 적용되어야 한다.
		TestEqual(FString::Printf(TEXT("%d단계 보유 상태"), Rank), Growth->GetAugmentRank(AugmentId), Rank);

		TestEqual(FString::Printf(TEXT("%d단계 추가 탄환 수"), Rank), Result.ExtraProjectiles, Rank * 2);

		TestEqual(TEXT("선택권 정상 차감"), Growth->GetPendingChoices(), 0);

		AddInfo(FString::Printf(TEXT("[WeaponModRankUpdate] Rank=%d | Extra=%d"), Rank, Result.ExtraProjectiles));
	}

	return !HasAnyErrors();
}

/**
 * GA 및 GE가 없는 순수 무기 개조 증강을 선택했을 때
 * 보유 상태와 최종 무기 개조 캐시가 정상적으로 갱신되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FAugmentWeaponModSelectionTest,
	"ProjectYakuza.Growth.Augment.WeaponModSelection",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentWeaponModSelectionTest::RunTest(const FString& Parameters)
{
	FWeaponModTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("테스트 환경 생성"), Context.InitializeWeaponTest()))
	{
		return false;
	}

	UGrowthComponent* Growth = Context.Growth;

	// 최초 획득 전에는 기본 무기 상태여야 한다.
	TestEqual(TEXT("초기 추가 탄환 수"), Growth->GetWeaponMods().ExtraProjectiles, 0);

	// 1. 순수 다중 발사 증강을 선택한다.
	Context.PrepareSelection(Context.MultiId);

	if (!TestTrue(TEXT("순수 무기 개조 선택 성공"), Growth->TrySelectAugment(Context.MultiId)))
	{
		return false;
	}

	TestEqual(TEXT("최초 강화 단계"), Growth->GetAugmentRank(Context.MultiId), 1);

	TestEqual(TEXT("추가 탄환 캐시 갱신"), Growth->GetWeaponMods().ExtraProjectiles, 2);

	TestEqual(TEXT("선택권 차감"), Growth->GetPendingChoices(), 0);

	TestEqual(TEXT("선택 후보 초기화"), Context.GetOffers().Num(), 0);

	// 2. 추가로 관통 증강을 선택한다.
	Context.PrepareSelection(Context.PierceId);

	if (!TestTrue(TEXT("두 번째 무기 개조 선택 성공"), Growth->TrySelectAugment(Context.PierceId)))
	{
		return false;
	}

	const FWeaponMods Result = Growth->GetWeaponMods();

	// 기존 증강을 유지하면서 신규 증강을 함께 적용해야 한다.
	TestEqual(TEXT("기존 추가 탄환 유지"), Result.ExtraProjectiles, 2);
	TestEqual(TEXT("신규 관통 횟수 적용"), Result.PierceCount, 2);
	TestEqual(TEXT("신규 피해량 배율 적용"), Result.DamageMultiplier, 1.5f);

	// 순수 무기 개조는 불필요한 GameplayAbility를 지급하지 않는다.
	TestEqual(TEXT("불필요한 GA 지급 방지"), Context.ASC->GetActivatableAbilities().Num(), 0);

	// 임시 데이터테이블을 변경해도 조회 함수는 기존 캐시를 반환해야 한다.
	FWeaponModRow* WeaponRow = Context.WeaponTable->FindRow<FWeaponModRow>(
		FName(TEXT("ParallelBarrels")), TEXT("WeaponModSelection"), false);

	if (!TestNotNull(TEXT("캐시 검증용 무기 개조 행"), WeaponRow))
	{
		return false;
	}

	WeaponRow->ExtraProjectiles.Value = 99.0f;

	TestEqual(TEXT("데이터 변경 후 기존 캐시 유지"), Growth->GetWeaponMods().ExtraProjectiles, 2);

	AddInfo(FString::Printf(TEXT("[WeaponModSelection] Extra=%d | Pierce=%d | Damage=%.2f"),
		Result.ExtraProjectiles, Result.PierceCount, Result.DamageMultiplier));

	return !HasAnyErrors();
}

/**
 * 무기 개조 사전 계산 실패 시 선택권, 후보 목록,
 * 기존 증강 보유 상태 및 무기 개조 캐시가 보존되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentWeaponModSelectionFailureTest, "ProjectYakuza.Growth.Augment.WeaponModSelectionFailure",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentWeaponModSelectionFailureTest::RunTest(const FString& Parameters)
{
	FWeaponModTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("테스트 환경 생성"), Context.InitializeWeaponTest()))
	{
		return false;
	}

	UGrowthComponent* Growth = Context.Growth;

	// 먼저 정상 무기 개조 증강을 획득하여 실제 캐시를 구성한다.
	Context.PrepareSelection(Context.MultiId);

	if (!TestTrue(TEXT("기존 증강 획득 성공"), Growth->TrySelectAugment(Context.MultiId)))
	{
		return false;
	}

	const FWeaponMods Before = Growth->GetWeaponMods();

	TestEqual(TEXT("기존 캐시 생성 확인"),
		Before.ExtraProjectiles, 2);

	// 잘못된 추가 탄환 수가 설정된 증강을 후보로 준비한다.
	Context.PrepareSelection(Context.InvalidId);

	const TArray<FName> OffersBefore = Context.GetOffers();
	const int32 PendingBefore = Growth->GetPendingChoices();

	// 의도적으로 잘못된 데이터를 전달하므로
	// 해당 경고가 정확히 한 번 발생해야 한다.
	AddExpectedMessagePlain(TEXT("[Growth] Failed to build weapon mods: TestInvalidWeapon"),
		ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

	TestFalse(TEXT("잘못된 무기 개조 선택 차단"), Growth->TrySelectAugment(Context.InvalidId));

	// 실패한 증강은 보유 목록에 추가되지 않아야 한다.
	TestEqual(TEXT("잘못된 증강 획득 방지"), Growth->GetAugmentRank(Context.InvalidId), 0);

	TestEqual(TEXT("기존 강화 단계 유지"), Growth->GetAugmentRank(Context.MultiId), 1);

	// 선택권과 기존 후보를 보존해야 한다.
	TestEqual(TEXT("선택권 유지"), Growth->GetPendingChoices(), PendingBefore);

	TestTrue(TEXT("기존 후보 및 순서 유지"), Context.GetOffers() == OffersBefore);

	// 계산 실패 시 기존 무기 개조 수치가 변경되지 않아야 한다.
	const FWeaponMods After = Growth->GetWeaponMods();

	TestEqual(TEXT("추가 탄환 유지"), After.ExtraProjectiles, Before.ExtraProjectiles);

	TestEqual(TEXT("관통 횟수 유지"), After.PierceCount, Before.PierceCount);

	TestEqual(TEXT("확산각 유지"), After.SpreadAngle, Before.SpreadAngle);

	TestEqual(TEXT("피해량 배율 유지"), After.DamageMultiplier, Before.DamageMultiplier);

	TestEqual(TEXT("탄속 배율 유지"), After.SpeedMultiplier, Before.SpeedMultiplier);

	TestEqual(TEXT("사거리 배율 유지"), After.RangeMultiplier, Before.RangeMultiplier);

	TestEqual(TEXT("충돌 반경 배율 유지"), After.RadiusMultiplier, Before.RadiusMultiplier);

	AddInfo(FString::Printf(TEXT("[WeaponModSelectionFailure] Pending=%d | Offers=%d | Extra=%d"),
		Growth->GetPendingChoices(), Context.GetOffers().Num(), After.ExtraProjectiles));

	return !HasAnyErrors();
}

/**
 * GameplayAbility와 무기 개조가 함께 지정된 패시브 증강의
 * 최초 획득 및 중복 강화 처리를 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentWeaponModCompositeTest, "ProjectYakuza.Growth.Augment.WeaponModComposite",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentWeaponModCompositeTest::RunTest(const FString& Parameters)
{
	FWeaponModTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("테스트 환경 생성"), Context.InitializeWeaponTest()))
	{
		return false;
	}

	UGrowthComponent* Growth = Context.Growth;
	UAbilitySystemComponent* ASC = Context.ASC;

	// 기존 조건부 패시브 자동화 테스트의 GA 에셋을 재사용한다.
	UClass* AbilityClass = LoadClass<UGameplayAbility>(
		nullptr, TEXT("/Game/Game/AbilitySystem/Abilities/GA_BasicFire_Player.GA_BasicFire_Player_C"));

	if (!TestNotNull(TEXT("테스트용 GameplayAbility 로드"), AbilityClass))
	{
		return false;
	}

	// 순수 무기 개조 증강에 GameplayAbility를 추가하여
	// 테스트 전용 복합 패시브를 구성한다.
	FAugmentRow* Row = Context.FindAugment(Context.MultiId);

	if (!TestNotNull(TEXT("복합 패시브 증강 조회"), Row))
	{
		return false;
	}

	Row->AbilityClass = AbilityClass;

	// 최초 획득 전에는 해당 Ability가 없어야 한다.
	TestNull(TEXT("최초 획득 전 GA 미보유"), ASC->FindAbilitySpecFromClass(AbilityClass));

	// 1. 최초 증강 획득
	Context.PrepareSelection(Context.MultiId);

	if (!TestTrue(TEXT("복합 패시브 최초 선택 성공"), Growth->TrySelectAugment(Context.MultiId)))
	{
		return false;
	}

	const FGameplayAbilitySpec* FirstSpec = ASC->FindAbilitySpecFromClass(AbilityClass);

	if (!TestNotNull(TEXT("GameplayAbility 최초 지급"), FirstSpec))
	{
		return false;
	}

	// 이후 강화에서 기존 핸들이 유지되는지 확인한다.
	const FGameplayAbilitySpecHandle FirstHandle = FirstSpec->Handle;

	TestEqual(TEXT("최초 Ability Level"), FirstSpec->Level, 1);

	TestTrue(TEXT("Ability 지급 출처 확인"), FirstSpec->SourceObject.Get() == Growth);

	TestEqual(TEXT("최초 무기 개조 적용"), Growth->GetWeaponMods().ExtraProjectiles, 2);

	// 2. 동일 증강 재획득
	Context.PrepareSelection(Context.MultiId);

	if (!TestTrue(TEXT("복합 패시브 강화 성공"), Growth->TrySelectAugment(Context.MultiId)))
	{
		return false;
	}

	const FGameplayAbilitySpec* UpdatedSpec = ASC->FindAbilitySpecFromClass(AbilityClass);

	if (!TestNotNull(TEXT("강화된 GameplayAbility 조회"), UpdatedSpec))
	{
		return false;
	}

	// 기존 Ability의 강화 단계만 갱신되어야 한다.
	TestTrue(TEXT("기존 Ability 핸들 유지"), UpdatedSpec->Handle == FirstHandle);

	TestEqual(TEXT("강화된 Ability Level"), UpdatedSpec->Level, 2);

	TestEqual(TEXT("GameplayAbility 중복 지급 방지"), ASC->GetActivatableAbilities().Num(), 1);

	TestEqual(TEXT("복합 증강 강화 단계"), Growth->GetAugmentRank(Context.MultiId), 2);

	// 고정값 무기 개조는 강화하더라도 중복 합산되지 않는다.
	TestEqual(TEXT("고정 추가 탄환 중복 적용 방지"), Growth->GetWeaponMods().ExtraProjectiles, 2);

	TestEqual(TEXT("선택권 정상 차감"), Growth->GetPendingChoices(), 0);

	TestEqual(TEXT("선택 후보 초기화"), Context.GetOffers().Num(), 0);

	AddInfo(FString::Printf(TEXT("[WeaponModComposite] Rank=%d | AbilityLevel=%d | Extra=%d | Abilities=%d"),
		Growth->GetAugmentRank(Context.MultiId), UpdatedSpec->Level, Growth->GetWeaponMods().ExtraProjectiles,
		ASC->GetActivatableAbilities().Num()));

	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
