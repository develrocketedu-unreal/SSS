#if WITH_DEV_AUTOMATION_TESTS

#include "Tests/Growth/Shared/AugmentTestHelpers.h"
#include "Misc/AutomationTest.h"
#include "Growth/GrowthComponent.h"
#include "Engine/DataTable.h"
#include "Engine/CurveTable.h"
#include "UObject/StrongObjectPtr.h"
#include "AbilitySystem/AugmentTags.h"
#include "GameplayEffect.h"
#include "Curves/RichCurve.h"
#if WITH_EDITOR
#include "Misc/DataValidation.h"
#include "Growth/WeaponModTypes.h"
#include "Abilities/GameplayAbility.h"
#include "AbilitySystem/Abilities/GA_BasicFire.h"
#include "AbilitySystemComponent.h"
#include "GameplayAbilitySpec.h"
#include "GameFramework/Actor.h"
#include "Misc/ScopeExit.h"
#endif

/**
 * 액티브 슬롯 초기화 및 조회 기능을 검증한다.
 *
 * 실제 GA 지급 없이 슬롯 데이터만 구성하여
 * 성장 컴포넌트의 슬롯 관리 규칙을 독립적으로 확인한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentActiveSlotStateTest,"ProjectYakuza.Growth.Augment.ActiveSlotState",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentActiveSlotStateTest::RunTest(const FString& Parameters)
{
    // 실제 플레이어와 독립적인 테스트용 성장 컴포넌트 생성
    TStrongObjectPtr<UGrowthComponent> Growth(NewObject<UGrowthComponent>());

    if (!TestNotNull(TEXT("GrowthComponent 생성"), Growth.Get()))
    {
        return false;
    }

    // 1. QWER 슬롯이 정확히 4개 생성되어야 한다.
    // 이후 직접 인덱스에 접근하므로 실패하면 즉시 중단한다.
    if (!TestEqual(TEXT("액티브 슬롯 개수"), Growth->ActiveSlots.Num(), 4))
    {
        return false;
    }

    // 2. 초기 상태에서는 모든 슬롯이 비어 있어야 한다.
    for (int32 Index = 0; Index < Growth->ActiveSlots.Num(); ++Index)
    {
        TestTrue(FString::Printf(TEXT("초기 빈 슬롯 [%d]"), Index),
            Growth->GetActiveSlot(Index).IsNone());
    }

    TestTrue(TEXT("초기 빈 슬롯 존재"), Growth->HasEmptyActiveSlot());

    // 3. 잘못된 슬롯 인덱스 접근을 차단한다.
    TestTrue(TEXT("음수 인덱스 접근 차단"), Growth->GetActiveSlot(-1).IsNone());

    TestTrue(TEXT("배열 범위 초과 접근 차단"), Growth->GetActiveSlot(4).IsNone());

    // 4. NAME_None을 실제로 장착된 스킬로 검색하지 않는다.
    TestEqual(TEXT("빈 증강 ID 검색 차단"), Growth->FindActiveSlot(NAME_None), INDEX_NONE);

    // 실제 스킬 에셋에 의존하지 않는 테스트용 ID
    const FName SkillA(TEXT("TestActiveA"));
    const FName SkillB(TEXT("TestActiveB"));
    const FName SkillC(TEXT("TestActiveC"));
    const FName SkillD(TEXT("TestActiveD"));

    // 5. Q와 E 슬롯에 스킬이 장착된 상태를 구성한다.
    Growth->ActiveSlots[0] = SkillA;
    Growth->ActiveSlots[2] = SkillB;

    TestEqual(TEXT("Q 슬롯 조회"), Growth->GetActiveSlot(0), SkillA);

    TestEqual(TEXT("E 슬롯 조회"), Growth->GetActiveSlot(2), SkillB);

    TestEqual(TEXT("장착된 스킬 위치 검색"), Growth->FindActiveSlot(SkillB), 2);

    TestEqual(TEXT("미장착 스킬 검색"), Growth->FindActiveSlot(SkillC), INDEX_NONE);

    TestTrue(TEXT("일부 슬롯 사용 중 빈 슬롯 존재"), Growth->HasEmptyActiveSlot());

    // 6. 모든 슬롯이 장착된 상태를 구성한다.
    Growth->ActiveSlots[1] = SkillC;
    Growth->ActiveSlots[3] = SkillD;

    TestFalse(TEXT("슬롯 포화 상태 확인"), Growth->HasEmptyActiveSlot());

    // 7. 진화 및 교체를 가정하여 기존 슬롯 하나만 비운다.
    // 다른 스킬의 슬롯 위치가 변경되어서는 안 된다.
    Growth->ActiveSlots[1] = NAME_None;

    TestTrue(TEXT("슬롯 해제 후 빈 슬롯 존재"), Growth->HasEmptyActiveSlot());

    TestEqual(TEXT("기존 E 슬롯 위치 유지"), Growth->FindActiveSlot(SkillB), 2);

    TestEqual(TEXT("기존 R 슬롯 위치 유지"), Growth->FindActiveSlot(SkillD), 3);

    TestEqual(TEXT("슬롯 해제 후 배열 크기 유지"), Growth->ActiveSlots.Num(), 4);

    AddInfo(FString::Printf(TEXT("[ActiveSlotState] Slots=%d | Passed=%s"),
        Growth->ActiveSlots.Num(), HasAnyErrors() ? TEXT("False") : TEXT("True")));

    return !HasAnyErrors();
}

/**
 * 빈 액티브 슬롯의 무작위 선택 규칙을 검증한다.
 *
 * 장착된 슬롯 제외, 동일 시드 재현성,
 * 난수 스트림 독립성 및 슬롯 상태 보존을 확인한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentActiveSlotRandomTest,"ProjectYakuza.Growth.Augment.ActiveSlotRandom",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentActiveSlotRandomTest::RunTest(const FString& Parameters)
{
    TStrongObjectPtr<UGrowthComponent> Growth(NewObject<UGrowthComponent>());

    if (!TestNotNull(TEXT("GrowthComponent 생성"), Growth.Get()))
    {
        return false;
    }

    // 이후 슬롯에 직접 접근하므로 배열 크기를 먼저 확인한다.
    if (!TestEqual(TEXT("액티브 슬롯 개수"), Growth->ActiveSlots.Num(), 4))
    {
        return false;
    }

    constexpr int32 Seed = 67890;
    constexpr int32 Rolls = 10000;

    // 실제 증강 후보 추첨용 난수 상태를 기록한다.
    const int32 AugmentSeedBefore = Growth->AugmentRandom.GetCurrentSeed();

    // 슬롯 배정 확정 전에는 원본 난수 상태를 유지해야 한다.
    const int32 SlotSeedBefore = Growth->SlotRandom.GetCurrentSeed();

    // 동일한 초기 시드를 사용해 결과 재현성을 검증한다.
    FRandomStream RandomA(Seed);
    FRandomStream RandomB(Seed);

    // 1. 모든 슬롯이 비어 있는 상태에서 추첨한다.
    int32 Counts[4] = {};
    int32 InvalidCount = 0;
    int32 MismatchCount = 0;

    for (int32 Roll = 0; Roll < Rolls; ++Roll)
    {
        const int32 SlotA = Growth->PickEmptyActiveSlot(RandomA);

        const int32 SlotB = Growth->PickEmptyActiveSlot(RandomB);

        // 동일한 시드와 동일한 상태에서는 같은 슬롯이 선택되어야 한다.
        if (SlotA != SlotB)
        {
            ++MismatchCount;
        }

        // 잘못된 인덱스는 집계 배열 접근 전에 차단한다.
        if (!Growth->ActiveSlots.IsValidIndex(SlotA))
        {
            ++InvalidCount;
            continue;
        }

        ++Counts[SlotA];
    }

    TestEqual(TEXT("잘못된 슬롯 인덱스 발생 횟수"), InvalidCount, 0);

    TestEqual(TEXT("동일 시드 결과 불일치 횟수"), MismatchCount, 0);

    // 슬롯별 기대 확률은 25%.
    // 10,000회 기준 ±2%p 범위에서 심각한 편향 여부를 검사한다.
    for (int32 Index = 0; Index < 4; ++Index)
    {
        TestTrue(FString::Printf(TEXT("슬롯 [%d] 추첨 분포 검증"), Index),
            Counts[Index] >= 2300 && Counts[Index] <= 2700);
    }

    AddInfo(FString::Printf(TEXT("[ActiveSlotRandom] Rolls=%d | Q=%d | W=%d | E=%d | R=%d"),
        Rolls, Counts[0], Counts[1], Counts[2], Counts[3]));

    // 2. Q와 E 슬롯이 이미 장착된 상황을 구성한다.
    Growth->ActiveSlots[0] = FName(TEXT("TestActiveA"));
    Growth->ActiveSlots[2] = FName(TEXT("TestActiveB"));

    // 슬롯 탐색 함수가 실제 장착 상태를 변경하지 않는지 확인한다.
    const TArray<FName> SlotsBefore = Growth->ActiveSlots;

    int32 WCount = 0;
    int32 RCount = 0;
    int32 OccupiedCount = 0;

    for (int32 Roll = 0; Roll < Rolls; ++Roll)
    {
        const int32 Selected =
            Growth->PickEmptyActiveSlot(RandomA);

        if (Selected == 1)
        {
            ++WCount;
        }
        else if (Selected == 3)
        {
            ++RCount;
        }
        else
        {
            ++OccupiedCount;
        }
    }

    // 장착된 Q와 E 또는 잘못된 인덱스는 선택되면 안 된다.
    TestEqual(TEXT("장착 슬롯 및 잘못된 슬롯 선택 횟수"), OccupiedCount, 0);

    TestTrue(TEXT("W 슬롯 50% 분포 검증"), WCount >= 4800 && WCount <= 5200);

    TestTrue(TEXT("R 슬롯 50% 분포 검증"), RCount >= 4800 && RCount <= 5200);

    TestTrue(TEXT("슬롯 탐색 후 장착 상태 보존"), Growth->ActiveSlots == SlotsBefore);

    AddInfo(FString::Printf(TEXT("[ActiveSlotRandom] W=%d | R=%d | Invalid=%d"), WCount, RCount, OccupiedCount));

    // 3. R 슬롯만 남은 상태에서는 난수 소비 없이 R을 반환한다.
    Growth->ActiveSlots[1] = FName(TEXT("TestActiveC"));

    const int32 SingleSlotSeed = RandomA.GetCurrentSeed();

    TestEqual(TEXT("유일한 빈 슬롯 선택"), Growth->PickEmptyActiveSlot(RandomA), 3);

    TestEqual(TEXT("빈 슬롯 1개일 때 난수 상태 유지"), RandomA.GetCurrentSeed(), SingleSlotSeed);

    // 4. 모든 슬롯 사용 중에는 INDEX_NONE을 반환한다.
    Growth->ActiveSlots[3] = FName(TEXT("TestActiveD"));

    const int32 FullSlotSeed = RandomA.GetCurrentSeed();

    TestEqual(TEXT("슬롯 포화 시 선택 실패"), Growth->PickEmptyActiveSlot(RandomA), INDEX_NONE);

    TestEqual(TEXT("슬롯 포화 시 난수 상태 유지"), RandomA.GetCurrentSeed(), FullSlotSeed);

    // 5. 임시 스트림을 사용한 슬롯 탐색으로
    // 증강 추첨 및 원본 슬롯 난수 상태가 변경되어서는 안 된다.
    TestEqual(TEXT("증강 추첨 난수 독립성"), Growth->AugmentRandom.GetCurrentSeed(), AugmentSeedBefore);

    TestEqual(TEXT("원본 슬롯 난수 상태 보존"), Growth->SlotRandom.GetCurrentSeed(), SlotSeedBefore);

    AddInfo(FString::Printf(TEXT("[ActiveSlotRandom] Invalid=%d | Mismatch=%d | Passed=%s"),
        InvalidCount, MismatchCount, HasAnyErrors() ? TEXT("False") : TEXT("True")));

    return !HasAnyErrors();
}

#if WITH_EDITOR

// 실제 액티브 스킬 제작 전까지 기존 구체 GameplayAbility를
// 액티브 증강 데이터 구조 검증용으로 재사용한다.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentActiveAbilityValidationTest, "ProjectYakuza.Growth.Augment.ActiveAbilityValidation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentActiveAbilityValidationTest::RunTest(const FString& Parameters)
{
    UClass* ValidAbility = LoadClass<UGameplayAbility>(nullptr,
        TEXT("/Game/Game/AbilitySystem/Abilities/GA_BasicFire_Player.GA_BasicFire_Player_C"));

    if (!TestNotNull(TEXT("구체 GameplayAbility 로드"), ValidAbility))
    {
        return false;
    }

    // 테스트 대상이 실제 구체 클래스인지 확인한다.
    if (!TestFalse(TEXT("구체 GA의 추상 클래스 여부"),
        ValidAbility->HasAnyClassFlags(CLASS_Abstract)))
    {
        return false;
    }

    // 프로젝트의 기존 추상 GameplayAbility 클래스를 이용한다.
    UClass* AbstractAbility = UGA_BasicFire::StaticClass();

    if (!TestTrue(TEXT("추상 GA 검증 대상 확인"),
        AbstractAbility->HasAnyClassFlags(CLASS_Abstract)))
    {
        return false;
    }

    // GA와 GE의 동시 지정 오류 검증에 사용한다.
    UClass* PassiveEffect = LoadClass<UGameplayEffect>(nullptr,
        TEXT("/Game/Game/Gameplay/Growth/Effects/GE_AttackSpeed_Boost.GE_AttackSpeed_Boost_C"));

    if (!TestNotNull(TEXT("패시브 GE 로드"), PassiveEffect))
    {
        return false;
    }

    // 액티브 증강 검증에 사용할 정상 데이터를 구성한다.
    FAugmentRow ValidRow = AugmentTest::MakeValidationRow();

    ValidRow.Kind = EAugmentKind::Active;
    ValidRow.AbilityClass = ValidAbility;

    bool bPassed = true;

    // 1. 구체 GameplayAbility가 지정된 액티브는 허용한다.
    bPassed &= AugmentTest::VerifyValidation(*this, TEXT("정상 액티브 증강"), ValidRow, EDataValidationResult::Valid, 0);

    // 2. 지급할 GameplayAbility가 없는 액티브는 차단한다.
    {
        FAugmentRow Row = ValidRow;
        Row.AbilityClass = nullptr;

        bPassed &= AugmentTest::VerifyValidation(*this, TEXT("액티브 GA 누락 차단"),
            Row, EDataValidationResult::Invalid, 1, TEXT("AbilityClass:"));
    }

    // 3. 추상 GameplayAbility의 직접 지급을 차단한다.
    {
        FAugmentRow Row = ValidRow;
        Row.AbilityClass = AbstractAbility;

        bPassed &= AugmentTest::VerifyValidation(*this, TEXT("액티브 추상 GA 차단"),
            Row, EDataValidationResult::Invalid, 1, TEXT("AbilityClass:"));
    }

    // 4. 액티브 증강 행에 별도의 GE를 지정할 수 없다.
    {
        FAugmentRow Row = ValidRow;
        Row.EffectClass = PassiveEffect;

        bPassed &= AugmentTest::VerifyValidation(*this, TEXT("액티브 GE 직접 지정 차단"),
            Row, EDataValidationResult::Invalid, 1, TEXT("Active:"));
    }

    // 5. GE 없이 SetByCaller 수치 태그를 지정할 수 없다.
    {
        FAugmentRow Row = ValidRow;
        Row.MagnitudeTag = AugmentTags::AttackSpeedMultiplier;

        bPassed &= AugmentTest::VerifyValidation(*this, TEXT("액티브 MagnitudeTag 지정 차단"),
            Row, EDataValidationResult::Invalid, 1, TEXT("MagnitudeTag:"));
    }

    // 6. 일반 추첨에 등장하지 않는 히든 진화 스킬은 허용한다.
    {
        FAugmentRow Row = ValidRow;
        Row.Source = EAugmentSource::Evolution;
        Row.Weight = 0.0f;

        bPassed &= AugmentTest::VerifyValidation(*this, TEXT("진화 전용 액티브 허용"),
            Row, EDataValidationResult::Valid, 0);
    }

    // 7. GA 누락과 GE 오등록을 동시에 검출한다.
    {
        FAugmentRow Row = ValidRow;
        Row.AbilityClass = nullptr;
        Row.EffectClass = PassiveEffect;

        bPassed &= AugmentTest::VerifyValidation(*this, TEXT("액티브 복합 오류 검출"),
            Row, EDataValidationResult::Invalid, 2);
    }

    AddInfo(FString::Printf(TEXT("[ActiveAbilityValidation] Cases=7 | Passed=%s"),
        bPassed ? TEXT("True") : TEXT("False")));

    return bPassed;
}

/**
 * 액티브 증강 획득 및 강화 통합 검증.
 *
 * 기존 GAS 테스트 환경을 재사용하여
 * 슬롯, Ability 지급, 강화 단계, 선택권 및
 * 난수 상태가 일관되게 유지되는지 검증한다.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FAugmentActiveAbilityTest,"ProjectYakuza.Growth.Augment.ActiveAbility",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FAugmentActiveAbilityTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
    // 각 검증 조건을 독립적인 자동화 테스트로 등록한다.
    const TCHAR* Cases[] =
    {
        TEXT("Grant"),
        TEXT("Upgrade"),
        TEXT("FullSlots"),
        TEXT("FullSlotUpgrade"),
        TEXT("GrantFailure"),
        TEXT("SlotMismatch"),
        TEXT("OfferFiltering")
    };

    for (const TCHAR* CaseName : Cases)
    {
        OutBeautifiedNames.Add(CaseName);
        OutTestCommands.Add(CaseName);
    }
}

bool FAugmentActiveAbilityTest::RunTest(const FString& Parameters)
{
    // 기존 GAS 테스트 월드와 ASC 구성 코드를 재사용한다.
    AugmentTest::FPassiveTestContext Context;

    // 테스트 도중 실패하더라도 생성한 월드를 정리한다.
    ON_SCOPE_EXIT
    {
        Context.Cleanup();
    };

    if (!TestTrue(TEXT("GAS 테스트 환경 생성"), Context.Initialize()))
    {
        return false;
    }

    UGrowthComponent* Growth = Context.Growth;
    UAbilitySystemComponent* ASC = Context.ASC;

    // 이후 테스트에서 슬롯에 직접 접근하므로 크기를 먼저 확인한다.
    if (!TestEqual(TEXT("액티브 슬롯 초기화"), Growth->ActiveSlots.Num(), 4))
    {
        return false;
    }

    // 실제 액티브 스킬 제작 전까지 기존 구체 GA를 재사용한다.
    // Ability 발동 없이 지급 및 강화 상태만 검증한다.
    UClass* AbilityClass = LoadClass<UGameplayAbility>(
        nullptr,
        TEXT("/Game/Game/AbilitySystem/Abilities/GA_BasicFire_Player.GA_BasicFire_Player_C"));

    if (!TestNotNull(TEXT("테스트용 GA 로드"), AbilityClass))
    {
        return false;
    }

    // 실제 게임의 DT_Augment를 변경하지 않도록 임시 테이블을 생성한다.
    Growth->AugmentTable = NewObject<UDataTable>(Growth);
    Growth->AugmentTable->RowStruct = FAugmentRow::StaticStruct();

    const FName Id(TEXT("TestActiveAbility"));
    const FName IdB(TEXT("TestActiveB"));
    const FName IdC(TEXT("TestActiveC"));

    // 기존 유효성 검사 데이터 생성 함수를 재사용한다.
    FAugmentRow Row = AugmentTest::MakeValidationRow();

    Row.Kind = EAugmentKind::Active;
    Row.AbilityClass = AbilityClass;
    Row.MaxRank = 3;

    Growth->AugmentTable->AddRow(Id, Row);

    // 레벨업으로 선택권과 후보 3개를 받은 상황을 재현한다.
    const auto PrepareSelection = [&]()
    {
        Growth->PendingChoices = 1;
        Growth->CurrentOffers = { Id, IdB, IdC };
    };

    PrepareSelection();

    // 기존 스킬 위치는 유지하면서 남은 슬롯을 모두 채운다.
    // 슬롯 포화 조건만 재현하므로 테스트용 ID를 사용한다.
    const auto FillEmptySlots = [&]()
    {
        for (int32 Index = 0; Index < Growth->ActiveSlots.Num(); ++Index)
        {
            if (!Growth->ActiveSlots[Index].IsNone())
            {
                continue;
            }

            const FName FillerId(*FString::Printf(TEXT("TestFiller_%d"), Index));

            Growth->ActiveSlots[Index] = FillerId;

            // 보유 정보와 슬롯 상태의 정합성을 유지한다.
            Growth->AugmentRanks.Add(FillerId, 1);
        }
    };

    // 1. 신규 액티브 획득 및 무작위 슬롯 배정 검증
    if (Parameters == TEXT("Grant"))
    {
        // 실제 선택 전에 동일한 난수 상태로 예상 슬롯을 계산한다.
        FRandomStream ExpectedRandom = Growth->SlotRandom;

        const int32 ExpectedSlot =
            Growth->PickEmptyActiveSlot(ExpectedRandom);

        const int32 AugmentSeedBefore =
            Growth->AugmentRandom.GetCurrentSeed();

        if (!TestTrue(
            TEXT("신규 액티브 선택 성공"),
            Growth->TrySelectAugment(Id)))
        {
            return false;
        }

        const int32 ActualSlot = Growth->FindActiveSlot(Id);

        TestEqual(
            TEXT("예상 슬롯과 실제 슬롯 일치"),
            ActualSlot, ExpectedSlot);

        TestTrue(
            TEXT("유효한 슬롯 배정"),
            Growth->ActiveSlots.IsValidIndex(ActualSlot));

        TestEqual(
            TEXT("최초 강화 단계"),
            Growth->GetAugmentRank(Id), 1);

        TestEqual(
            TEXT("지급 핸들 개수"),
            Growth->GrantedAbilities.Num(), 1);

        const FGameplayAbilitySpecHandle Handle =
            Growth->GrantedAbilities.FindRef(Id);

        if (!TestTrue(TEXT("유효한 GA 핸들"), Handle.IsValid()))
        {
            return false;
        }

        const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handle);

        if (!TestNotNull(TEXT("ASC Ability 등록"), Spec))
        {
            return false;
        }

        TestTrue(TEXT("지급된 Ability 클래스 일치"), IsValid(Spec->Ability) && Spec->Ability->GetClass() == AbilityClass);

        TestEqual(TEXT("GA 초기 Level"), Spec->Level, 1);

        TestTrue(TEXT("GA 지급 출처 확인"), Spec->SourceObject.Get() == Growth);

        TestEqual(TEXT("슬롯 난수 상태 확정"), Growth->SlotRandom.GetCurrentSeed(), ExpectedRandom.GetCurrentSeed());

        TestEqual(TEXT("증강 추첨 난수 유지"), Growth->AugmentRandom.GetCurrentSeed(), AugmentSeedBefore);

        TestEqual(TEXT("선택권 차감"), Growth->GetPendingChoices(), 0);

        TestEqual(TEXT("기존 후보 초기화"), Growth->CurrentOffers.Num(), 0);

        AddInfo(FString::Printf(TEXT("[ActiveGrant] Slot=%d | Rank=%d | AbilityLevel=%d"),
            ActualSlot, Growth->GetAugmentRank(Id), Spec->Level));

        return !HasAnyErrors();
    }
    // 2. 일반 중복 강화
    // 4. 모든 슬롯이 포화된 상태에서 기존 액티브 강화
    if (Parameters == TEXT("Upgrade") || Parameters == TEXT("FullSlotUpgrade"))
    {
        // 최초 획득은 실제 증강 선택 경로를 사용한다.
        if (!TestTrue(TEXT("최초 액티브 획득"), Growth->TrySelectAugment(Id)))
        {
            return false;
        }

        // 포화 상태 검증에서는 나머지 슬롯을 모두 채운다.
        if (Parameters == TEXT("FullSlotUpgrade"))
        {
            FillEmptySlots();

            TestFalse(TEXT("전체 슬롯 포화 확인"), Growth->HasEmptyActiveSlot());
        }

        const int32 OriginalSlot = Growth->FindActiveSlot(Id);

        const FGameplayAbilitySpecHandle OriginalHandle = Growth->GrantedAbilities.FindRef(Id);

        const TArray<FName> OriginalSlots = Growth->ActiveSlots;

        const int32 OriginalSeed = Growth->SlotRandom.GetCurrentSeed();

        // 2단계와 3단계 강화를 연속 검증한다.
        for (int32 Rank = 2; Rank <= 3; ++Rank)
        {
            PrepareSelection();

            if (!TestTrue(TEXT("기존 액티브 강화 성공"), Growth->TrySelectAugment(Id)))
            {
                return false;
            }

            TestEqual(TEXT("기존 슬롯 위치 유지"), Growth->FindActiveSlot(Id), OriginalSlot);

            TestTrue(TEXT("전체 슬롯 배치 유지"), Growth->ActiveSlots == OriginalSlots);

            TestTrue(TEXT("기존 GA 핸들 유지"), Growth->GrantedAbilities.FindRef(Id) == OriginalHandle);

            TestEqual(TEXT("GA 중복 지급 방지"), ASC->GetActivatableAbilities().Num(), 1);

            TestEqual(TEXT("보유 강화 단계 갱신"), Growth->GetAugmentRank(Id), Rank);

            const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(OriginalHandle);

            if (!TestNotNull(TEXT("기존 GA 유지"), Spec))
            {
                return false;
            }

            TestEqual(TEXT("GA Level 갱신"), Spec->Level, Rank);

            TestEqual(TEXT("중복 강화 시 슬롯 난수 유지"), Growth->SlotRandom.GetCurrentSeed(), OriginalSeed);

            TestEqual(TEXT("강화 선택권 차감"), Growth->GetPendingChoices(), 0);
        }

        // 최대 강화 이후에는 재선택할 수 없어야 한다.
        PrepareSelection();

        TestFalse(TEXT("최대 강화 이후 선택 차단"), Growth->TrySelectAugment(Id));

        TestEqual(TEXT("최대 강화 단계 유지"), Growth->GetAugmentRank(Id), 3);

        TestEqual(TEXT("강화 실패 시 선택권 유지"), Growth->GetPendingChoices(), 1);

        AddInfo(FString::Printf(TEXT("[ActiveUpgrade] Case=%s | Slot=%d | Rank=%d | Abilities=%d"),
            *Parameters, OriginalSlot,Growth->GetAugmentRank(Id),ASC->GetActivatableAbilities().Num()));

        return !HasAnyErrors();
    }

    // 3. 모든 슬롯이 사용 중이면 신규 액티브 획득을 차단한다.
    if (Parameters == TEXT("FullSlots"))
    {
        FillEmptySlots();

        const TArray<FName> OriginalSlots = Growth->ActiveSlots;
        const TArray<FName> OriginalOffers = Growth->CurrentOffers;

        const int32 OriginalSeed = Growth->SlotRandom.GetCurrentSeed();

        TestFalse(TEXT("빈 슬롯 없음"), Growth->HasEmptyActiveSlot());

        TestFalse(TEXT("신규 액티브 후보 제외"), Growth->CanOfferAugment(Id, Row));

        TestFalse(TEXT("포화 상태 선택 유효성 검사"), Growth->CanSelectAugment(Id));

        TestFalse(TEXT("포화 상태 신규 획득 차단"), Growth->TrySelectAugment(Id));

        TestTrue(TEXT("기존 슬롯 유지"), Growth->ActiveSlots == OriginalSlots);

        TestTrue(TEXT("기존 후보 유지"), Growth->CurrentOffers == OriginalOffers);

        TestEqual(TEXT("슬롯 난수 상태 유지"), Growth->SlotRandom.GetCurrentSeed(), OriginalSeed);

        TestEqual(TEXT("선택권 유지"), Growth->GetPendingChoices(), 1);

        TestEqual(TEXT("신규 증강 미등록"), Growth->GetAugmentRank(Id), 0);

        TestEqual(TEXT("불필요한 GA 지급 방지"), ASC->GetActivatableAbilities().Num(), 0);

        return !HasAnyErrors();
    }

    // 5. 임시 슬롯 선택 이후 GA 지급이 실패하면
    // 성장 시스템의 기존 상태를 보존해야 한다.
    if (Parameters == TEXT("GrantFailure"))
    {
        // 외부 시스템에서 동일한 GA를 이미 지급한 상황을 구성한다.
        const FGameplayAbilitySpec ExternalSpec(
            AbilityClass, 3, INDEX_NONE, Context.Owner);

        const FGameplayAbilitySpecHandle ExternalHandle =
            ASC->GiveAbility(ExternalSpec);

        if (!TestTrue(
            TEXT("외부 Ability 지급 성공"),
            ExternalHandle.IsValid()))
        {
            return false;
        }

        const TArray<FName> OriginalSlots = Growth->ActiveSlots;
        const TArray<FName> OriginalOffers = Growth->CurrentOffers;

        const int32 SlotSeedBefore =
            Growth->SlotRandom.GetCurrentSeed();

        const int32 AugmentSeedBefore =
            Growth->AugmentRandom.GetCurrentSeed();

        // 슬롯 및 후보 조건은 정상이어야 한다.
        // 그래야 실제 GA 지급 경로에서 실패하는지를 검증할 수 있다.
        if (!TestTrue(
            TEXT("GA 지급 전 선택 조건 충족"),
            Growth->CanSelectAugment(Id)))
        {
            return false;
        }

        // 기존 외부 Ability 중복 지급 차단 경고를 정확히 1회 예상한다.
        AddExpectedMessagePlain(TEXT("[Growth] Augment ability already granted: TestActiveAbility"),
            ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

        TestFalse(TEXT("외부 Ability 중복 지급 차단"), Growth->TrySelectAugment(Id));

        TestTrue(TEXT("지급 실패 시 슬롯 유지"), Growth->ActiveSlots == OriginalSlots);

        TestTrue(TEXT("지급 실패 시 후보 및 순서 유지"), Growth->CurrentOffers == OriginalOffers);

        TestEqual(TEXT("슬롯 난수 상태 유지"), Growth->SlotRandom.GetCurrentSeed(), SlotSeedBefore);

        TestEqual(TEXT("증강 추첨 난수 상태 유지"), Growth->AugmentRandom.GetCurrentSeed(), AugmentSeedBefore);

        TestEqual(TEXT("선택권 유지"), Growth->GetPendingChoices(), 1);

        TestEqual(TEXT("강화 단계 미등록"), Growth->GetAugmentRank(Id), 0);

        TestEqual(TEXT("외부 핸들 등록 방지"), Growth->GrantedAbilities.Num(), 0);

        const FGameplayAbilitySpec* ExistingSpec = ASC->FindAbilitySpecFromHandle(ExternalHandle);

        if (!TestNotNull(TEXT("외부 Ability 유지"), ExistingSpec))
        {
            return false;
        }

        TestEqual(TEXT("외부 Ability Level 유지"), ExistingSpec->Level, 3);

        TestTrue(TEXT("외부 Ability 지급 출처 유지"), ExistingSpec->SourceObject.Get() == Context.Owner);

        // 실패 원인을 제거한 후 동일 후보로 재시도한다.
        ASC->ClearAbility(ExternalHandle);

        FRandomStream ExpectedRandom = Growth->SlotRandom;

        const int32 ExpectedSlot = Growth->PickEmptyActiveSlot(ExpectedRandom);

        if (!TestTrue(TEXT("실패 원인 제거 후 재선택 성공"), Growth->TrySelectAugment(Id)))
        {
            return false;
        }

        TestEqual(TEXT("재시도 시 예상 슬롯 배정"), Growth->FindActiveSlot(Id), ExpectedSlot);

        TestEqual(TEXT("재시도 성공 시 난수 상태 확정"),
            Growth->SlotRandom.GetCurrentSeed(), ExpectedRandom.GetCurrentSeed());

        AddInfo(FString::Printf(TEXT("[ActiveGrantFailure] SeedBefore=%d | RetrySlot=%d | Passed=%s"),
            SlotSeedBefore, ExpectedSlot, HasAnyErrors() ? TEXT("False") : TEXT("True")));

        return !HasAnyErrors();
    }

    // 6. 보유 단계와 실제 장착 상태가 일치하지 않는 경우를 차단한다.
    if (Parameters == TEXT("SlotMismatch"))
    {
        const int32 OriginalSeed = Growth->SlotRandom.GetCurrentSeed();

        const TArray<FName> OriginalOffers = Growth->CurrentOffers;

        // Case A. 보유 단계는 존재하지만 장착 슬롯이 없는 상태
        Growth->AugmentRanks.Add(Id, 1);

        TestFalse(TEXT("보유 중 미장착 상태 후보 차단"), Growth->CanOfferAugment(Id, Row));

        TestFalse(TEXT("보유 중 미장착 상태 선택 차단"), Growth->TrySelectAugment(Id));

        TestEqual(TEXT("기존 보유 단계 유지"), Growth->GetAugmentRank(Id), 1);

        // ApplyActive 내부의 방어 검사도 직접 검증한다.
        AddExpectedMessagePlain(TEXT("[Growth] Active slot mismatch: TestActiveAbility"),
            ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 2);

        TestFalse(TEXT("미장착 상태 직접 적용 차단"), Growth->ApplyActive(Id, Row, 2));

        // Case B. 장착 슬롯은 존재하지만 보유 단계가 없는 상태
        Growth->AugmentRanks.Remove(Id);
        Growth->ActiveSlots[2] = Id;

        TestFalse(TEXT("미보유 장착 상태 후보 차단"), Growth->CanOfferAugment(Id, Row));

        TestFalse(TEXT("미보유 장착 상태 선택 차단"), Growth->TrySelectAugment(Id));

        TestFalse(TEXT("미보유 장착 상태 직접 적용 차단"), Growth->ApplyActive(Id, Row, 1));

        TestEqual(TEXT("기존 슬롯 임의 변경 방지"), Growth->FindActiveSlot(Id), 2);

        TestEqual(TEXT("불필요한 GA 지급 방지"), ASC->GetActivatableAbilities().Num(), 0);

        TestEqual(TEXT("슬롯 난수 상태 유지"), Growth->SlotRandom.GetCurrentSeed(), OriginalSeed);

        TestTrue(TEXT("후보 상태 유지"), Growth->CurrentOffers == OriginalOffers);

        TestEqual(TEXT("선택권 유지"), Growth->GetPendingChoices(), 1);

        return !HasAnyErrors();
    }

    // 7. 슬롯 포화 상태에서 실제 증강 후보 추첨 결과를 검증한다.
    if (Parameters == TEXT("OfferFiltering"))
    {
        // 후보 필터링만 검증하기 위해 브론즈 등급으로 고정한다.
        Growth->AugmentRateTable = NewObject<UCurveTable>(Growth);

        AugmentTest::AddGradeCurve(Growth->AugmentRateTable.Get(), TEXT("Bronze"), 100.0f);

        Growth->Level = 1;
        Growth->AugmentRandom.Initialize(12345);

        // 실제 선택을 통해 첫 번째 액티브를 획득한다.
        if (!TestTrue(TEXT("기존 액티브 획득 성공"), Growth->TrySelectAugment(Id)))
        {
            return false;
        }

        FillEmptySlots();

        const FName NewActiveId(TEXT("TestNewActive"));
        const FName PassiveA(TEXT("TestPassiveA"));
        const FName PassiveB(TEXT("TestPassiveB"));

        // 슬롯 포화로 제외되어야 하는 신규 액티브
        Growth->AugmentTable->AddRow(NewActiveId, Row);

        // 추첨 후보 수를 채울 일반 패시브 2개
        // 이 테스트에서는 효과 지급 없이 추첨 자격만 검증한다.
        Growth->AugmentTable->AddRow(PassiveA, AugmentTest::MakeNormal(EAugmentGrade::Bronze));

        Growth->AugmentTable->AddRow(PassiveB, AugmentTest::MakeNormal(EAugmentGrade::Bronze));

        TestFalse(TEXT("전체 슬롯 포화 확인"), Growth->HasEmptyActiveSlot());

        TestTrue(TEXT("기존 액티브 강화 후보 허용"), Growth->CanOfferAugment(Id, Row));

        TestFalse(TEXT("신규 액티브 후보 차단"), Growth->CanOfferAugment(NewActiveId, Row));

        const int32 SlotSeedBefore = Growth->SlotRandom.GetCurrentSeed();

        constexpr int32 Rolls = 100;

        int32 FailedRolls = 0;
        int32 InvalidOffers = 0;

        for (int32 Roll = 0; Roll < Rolls; ++Roll)
        {
            TArray<FName> Offers;

            if (!Growth->TryRollAugments(Offers))
            {
                ++FailedRolls;
                continue;
            }

            // 유효한 후보가 정확히 3개이므로
            // 매번 기존 액티브와 패시브 2개가 등장해야 한다.
            if (Offers.Num() != 3 || !Offers.Contains(Id) || !Offers.Contains(PassiveA) || !Offers.Contains(PassiveB) ||
                Offers.Contains(NewActiveId))
            {
                ++InvalidOffers;
            }
        }

        TestEqual(TEXT("후보 추첨 실패 횟수"), FailedRolls, 0);

        TestEqual(TEXT("잘못된 후보 등장 횟수"), InvalidOffers, 0);

        TestEqual(TEXT("후보 추첨 시 슬롯 난수 유지"), Growth->SlotRandom.GetCurrentSeed(), SlotSeedBefore);

        AddInfo(FString::Printf(TEXT("[ActiveOfferFiltering] Rolls=%d | Failed=%d | Invalid=%d"),
            Rolls, FailedRolls, InvalidOffers));

        return !HasAnyErrors();
    }

    // 등록되지 않은 테스트 매개변수가 전달된 경우 실패 처리
    AddError(FString::Printf(
        TEXT("Unknown active ability test case: %s"),
        *Parameters));

    return false;
}

#endif // WITH_EDITOR

#endif // WITH_DEV_AUTOMATION_TESTS
