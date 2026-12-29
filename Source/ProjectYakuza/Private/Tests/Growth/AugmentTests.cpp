#if WITH_DEV_AUTOMATION_TESTS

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
#include "Combat/Projectile/ProjectileSubsystem.h"
#include "Combat/Projectile/ProjectileTypes.h"
#include "GameplayAbilitySpec.h"
#include "GameFramework/Actor.h"
#include "Misc/ScopeExit.h"
#include "GrowthTestHelpers.h"
#endif

// 증강 자동화 테스트에서만 사용하는 임시 데이터 생성 함수.
// 실제 게임의 데이터테이블 및 에셋은 변경하지 않는다.
namespace AugmentTest
{
    /**
     * 지정된 등급의 일반 증강 데이터를 생성한다.
     */
    static FAugmentRow MakeNormal(EAugmentGrade Grade)
    {
        FAugmentRow Row;

        Row.Kind = EAugmentKind::Passive;
        Row.Source = EAugmentSource::Normal;
        Row.Grade = Grade;
        Row.Weight = 100.0f;
        Row.MaxRank = 5;

        return Row;
    }

#if WITH_EDITOR

    /**
     * 패시브 데이터 유효성 검사에 사용할 기본 행을 생성한다.
     *
     * 기존 일반 증강 생성 함수를 재사용하고,
     * 표시 정보 누락으로 인한 불필요한 검증 실패를 방지한다.
     */
    static FAugmentRow MakeValidationRow()
    {
        FAugmentRow Row = MakeNormal(EAugmentGrade::Bronze);

        // 공통 표시 정보 검사를 통과할 수 있도록 설정한다.
        Row.DisplayName = FText::FromString(TEXT("테스트 증강"));
        Row.EffectLabel = FText::FromString(TEXT("공격속도 증가"));
        Row.Description = FText::FromString(TEXT("테스트용 패시브 증강입니다."));

        // CurveTable 없이 고정 수치로 검증한다.
        Row.Magnitude.Value = 1.2f;

        return Row;
    }

    /**
     * 복합 패시브 데이터 검증에 사용할 임시 무기 개조 테이블을 생성한다.
     *
     * 정상 데이터와 의도적으로 잘못된 데이터를 함께 구성하여
     * 실제 프로젝트 에셋을 변경하지 않고 참조 관계를 검증한다.
     */
    static UDataTable* MakeWeaponModTable()
    {
        UDataTable* Table = NewObject<UDataTable>();

        if (!IsValid(Table))
        {
            return nullptr;
        }

        // 실제 무기 개조 데이터테이블과 동일한 행 구조를 사용한다.
        Table->RowStruct = FWeaponModRow::StaticStruct();

        // 정상적인 병렬 총열 데이터.
        {
            FWeaponModRow Row;

            Row.ExtraProjectiles.Value = 2.0f;

            Table->AddRow(FName(TEXT("ParallelBarrels")),Row);
        }

        // 잘못된 추가 탄환 수를 가진 데이터.
        {
            FWeaponModRow Row;

            Row.ExtraProjectiles.Value = -1.0f;

            Table->AddRow(FName(TEXT("InvalidProjectiles")),Row);
        }

        // 허용 범위를 초과한 확산각을 가진 데이터.
        {
            FWeaponModRow Row;

            Row.SpreadAngle.Value = 361.0f;

            Table->AddRow(FName(TEXT("InvalidSpread")),Row);
        }

        return Table;
    }

    /**
 * 증강 데이터의 유효성 검사 결과와 오류 개수를 검증한다.
 *
 * 필요한 경우 오류 메시지에 예상한 필드명이 포함되었는지도
 * 확인하여 의도하지 않은 검증 실패를 구분한다.
 */
    static bool VerifyValidation(FAutomationTestBase& Test,const TCHAR* CaseName,const FAugmentRow& Row,EDataValidationResult ExpectedResult,
        uint32 ExpectedErrors,const TCHAR* ExpectedMessage = nullptr)
    {
        FDataValidationContext Context;

        // 각 검증은 독립적인 Context를 사용한다.
        const EDataValidationResult Result = Row.IsDataValid(Context);

        // 실제 검증 결과와 기대 결과를 비교한다.
        const bool bResultMatches = Test.TestTrue(FString::Printf(TEXT("%s - 유효성 검사 결과"),CaseName),
            Result == ExpectedResult);

        // 예상하지 못한 추가 오류 발생 여부를 확인한다.
        const bool bErrorCountMatches = Test.TestEqual(FString::Printf(TEXT("%s - 오류 개수"),CaseName),
            Context.GetNumErrors(),ExpectedErrors);

        bool bMessageMatches = true;

        // 오류 메시지 검증이 필요한 테스트에서만 실행한다.
        if (ExpectedMessage)
        {
            TArray<FText> Warnings;
            TArray<FText> Errors;

            // 에디터 검증 결과에서 경고와 오류를 분리한다.
            Context.SplitIssues(Warnings, Errors);

            // 특정 필드 또는 오류 원인이 실제 메시지에
            // 포함되어 있는지 확인한다.
            const bool bFound = Errors.ContainsByPredicate([ExpectedMessage](const FText& Error)
                {
                    return Error.ToString().Contains(ExpectedMessage);
                });

            bMessageMatches = Test.TestTrue(FString::Printf(TEXT("%s - 예상 오류 메시지 확인"),CaseName),bFound);
        }

        return bResultMatches && bErrorCountMatches && bMessageMatches;
    }

    /**
     * 조건부 패시브 증강 테스트에 필요한 환경을 구성한다.
     *
     * 실제 플레이어 BP의 기본 지급 Ability 영향을 받지 않도록
     * 독립적인 Actor와 ASC를 구성한다.
     */
    struct FPassiveTestContext
    {
        UWorld* World = nullptr;
        AActor* Owner = nullptr;
        UAbilitySystemComponent* ASC = nullptr;
        UGrowthComponent* Growth = nullptr;

        bool Initialize()
        {
            // 기존 성장 시스템 테스트 월드 생성 함수를 재사용한다.
            World = GrowthTest::CreateTestWorld();

            if (!IsValid(World))
            {
                return false;
            }

            // 실제 게임 캐릭터와 분리된 테스트 전용 Actor를 생성한다.
            Owner = World->SpawnActor<AActor>();

            if (!IsValid(Owner))
            {
                return false;
            }

            // 테스트 Actor에 GAS 컴포넌트를 등록한다.
            ASC = NewObject<UAbilitySystemComponent>(Owner);

            if (!IsValid(ASC))
            {
                return false;
            }

            ASC->RegisterComponent();

            // Ability 지급에 필요한 소유자 및 아바타 정보를 초기화한다.
            ASC->InitAbilityActorInfo(Owner, Owner);

            // 동일 Actor에 성장 컴포넌트를 등록한다.
            Growth = NewObject<UGrowthComponent>(Owner);

            if (!IsValid(Growth))
            {
                return false;
            }

            Growth->RegisterComponent();

            return true;
        }

        // 테스트가 도중에 실패하더라도 생성한 월드를 정리한다.
        void Cleanup()
        {
            if (World)
            {
                GrowthTest::DestroyTestWorld(World);
                World = nullptr;
            }
        }
    };

#endif // WITH_EDITOR

    /**
     * 후보 보충 검증용 대체 보상 데이터를 생성한다.
     *
     * 실제 효과 적용은 이번 테스트의 범위에 포함하지 않는다.
     * 기본 GameplayEffect의 Instant 정책을 활용한다.
     */
    static FAugmentRow MakeFallback()
    {
        FAugmentRow Row;

        Row.Kind = EAugmentKind::Reward;
        Row.Source = EAugmentSource::Fallback;
        Row.RewardType = ERewardType::Effect;
        Row.MaxRank = 1;

        // 기존 프로젝트의 네이티브 GameplayTag를 재사용한다.
        Row.EffectClass = UGameplayEffect::StaticClass();
        Row.MagnitudeTag = AugmentTags::AttackSpeedMultiplier;
        Row.Magnitude.Value = 1.3f;

        return Row;
    }

    /**
     * 테스트 전용 등급 가중치 커브를 생성한다.
     * 하나의 키를 사용하여 테스트 레벨에서 고정된 값을 제공한다.
     */
    static void AddGradeCurve(UCurveTable* Table,FName RowName,float Weight)
    {
        FRichCurve& Curve = Table->AddRichCurve(RowName);

        Curve.AddKey(1.0f, Weight);
    }
}

// 증강 후보 추첨 무결성 검증 테스트 등록.
// 에디터 환경에서 프로젝트 자동화 테스트로 실행한다.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentUniqueCandidatesTest,"ProjectYakuza.Growth.Augment.UniqueCandidates",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter
)

bool FAugmentUniqueCandidatesTest::RunTest(const FString& Parameters)
{
    // 실제 프로젝트에서 사용하는 증강 데이터테이블을 로드한다.
    UDataTable* AugmentTable = LoadObject<UDataTable>(nullptr,TEXT("/Game/Game/Gameplay/Growth/Data/DT_Augment.DT_Augment"));

    UCurveTable* RateTable = LoadObject<UCurveTable>(nullptr,TEXT("/Game/Game/Gameplay/Growth/Data/CT_AugmentRate.CT_AugmentRate"));

    // 필수 데이터가 없으면 테스트를 중단한다.
    if (!TestNotNull(TEXT("AugmentTable loaded"), AugmentTable))
    {
        return false;
    }

    if (!TestNotNull(TEXT("AugmentRateTable loaded"), RateTable))
    {
        return false;
    }

    // 독립적인 테스트용 성장 컴포넌트를 생성한다.
    // 실제 플레이어의 성장 상태에는 영향을 주지 않는다.
    TStrongObjectPtr<UGrowthComponent> Growth(NewObject<UGrowthComponent>());

    if (!TestNotNull(TEXT("GrowthComponent created"), Growth.Get()))
    {
        return false;
    }

    // 기존 PIE 테스트와 동일하게 24레벨 환경을 구성한다.
    Growth->AugmentTable = AugmentTable;
    Growth->AugmentRateTable = RateTable;
    Growth->Level = 24;

    // 동일한 조건에서 테스트 결과를 재현하기 위한 고정 시드.
    Growth->AugmentRandom.Initialize(12345);

    constexpr int32 RollCount = 10000;
    constexpr int32 ExpectedCount = 3;

    int32 SuccessCount = 0;
    int32 FailedCount = 0;
    int32 InvalidCount = 0;
    int32 DuplicateCount = 0;
    int32 InvalidIdCount = 0;

    TArray<FName> Offers;

    // 실제 게임에서 사용하는 증강 추첨 함수를 반복 호출한다.
    for (int32 Index = 0; Index < RollCount; ++Index)
    {
        // 1. 추첨 성공 여부 검증.
        if (!Growth->TryRollAugments(Offers))
        {
            ++FailedCount;
            continue;
        }

        // 2. 정확히 3개의 후보가 반환되는지 검증.
        if (Offers.Num() != ExpectedCount)
        {
            ++InvalidCount;
            continue;
        }

        // 3. 동일한 증강이 중복으로 반환되는지 검증.
        TSet<FName> UniqueIds;

        bool bInvalidId = false;

        for (const FName& Id : Offers)
        {
            UniqueIds.Add(Id);

            // 실제 데이터테이블에 존재하는 증강인지 검증한다.
            if (Id.IsNone() || !AugmentTable->GetRowMap().Contains(Id))
            {
                bInvalidId = true;
            }
        }

        if (bInvalidId)
        {
            ++InvalidIdCount;
            continue;
        }

        // TSet은 중복된 값을 저장하지 않으므로
        // 원본 배열과 개수가 다르면 중복이 존재한다.
        if (UniqueIds.Num() != Offers.Num())
        {
            ++DuplicateCount;
            continue;
        }

        ++SuccessCount;
    }

    // 자동화 테스트 결과 및 포트폴리오 검증용 로그.
    AddInfo(FString::Printf(TEXT("[Augment Test] Level=%d | Rolls=%d | Seed=%d"),Growth->GetLevel(),RollCount,12345));

    AddInfo(FString::Printf(TEXT("Success=%d | Failed=%d | InvalidCount=%d | Duplicate=%d | InvalidId=%d"),SuccessCount,FailedCount,
        InvalidCount,DuplicateCount,InvalidIdCount));

    // 기대 결과와 실제 결과를 비교하여 자동으로 성공/실패 판정.
    TestEqual(TEXT("Successful rolls"), SuccessCount, RollCount);
    TestEqual(TEXT("Failed rolls"), FailedCount, 0);
    TestEqual(TEXT("Invalid candidate count"), InvalidCount, 0);
    TestEqual(TEXT("Duplicate candidates"), DuplicateCount, 0);
    TestEqual(TEXT("Invalid augment IDs"), InvalidIdCount, 0);

    return !HasAnyErrors();
}

// 추첨 가능한 증강이 요구 개수보다 적을 때
// 안전하게 실패하고 출력 배열을 초기화하는지 검증한다.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentInsufficientPoolTest,"ProjectYakuza.Growth.Augment.InsufficientPool",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentInsufficientPoolTest::RunTest(const FString& Parameters)
{
    // 실제 플레이어와 독립적인 테스트용 성장 컴포넌트를 생성한다.
    TStrongObjectPtr<UGrowthComponent> Growth(NewObject<UGrowthComponent>());

    if (!TestNotNull(TEXT("GrowthComponent created"), Growth.Get()))
    {
        return false;
    }

    // 실제 게임 데이터를 변경하지 않도록
    // 메모리에서 테스트 전용 데이터테이블을 생성한다.
    TStrongObjectPtr<UDataTable> TestTable(NewObject<UDataTable>());

    if (!TestNotNull(TEXT("Test data table created"), TestTable.Get()))
    {
        return false;
    }

    // 기존 증강 데이터와 동일한 행 구조를 사용한다.
    TestTable->RowStruct = FAugmentRow::StaticStruct();

    // 정상적으로 추첨 조건을 만족하는 임시 증강을 구성한다.
    FAugmentRow TestRow;
    TestRow.Kind = EAugmentKind::Passive;
    TestRow.Grade = EAugmentGrade::Bronze;
    TestRow.Source = EAugmentSource::Normal;
    TestRow.Weight = 100.0f;
    TestRow.MaxRank = 5;

    // 후보 부족 상황을 만들기 위해 증강을 2개만 등록한다.
    TestTable->AddRow(TEXT("TestAugmentA"), TestRow);
    TestTable->AddRow(TEXT("TestAugmentB"), TestRow);

    Growth->AugmentTable = TestTable.Get();

    // 후보 부족 검사는 등급 추첨 이전에 수행되어야 한다.
    // 따라서 등급 확률 테이블 없이도 정상적인 실패 처리가 가능해야 한다.
    TArray<FName> Offers;

    // 후보가 2개, 1개, 0개인 상황을 순차적으로 검증한다.
    for (int32 CandidateCount = 2; CandidateCount >= 0; --CandidateCount)
    {
        // 이전 추첨 결과가 남아 있는 상황을 의도적으로 구성한다.
        Offers.Reset();
        Offers.Add(TEXT("PreviousOffer"));

        // 후보 부족 경고는 의도된 동작이므로
        // 자동화 테스트에서 예상되는 경고로 등록한다.
        AddExpectedMessagePlain(
            FString::Printf(TEXT("[Growth] Not enough candidates: %d / 3"),CandidateCount),
            ELogVerbosity::Warning,EAutomationExpectedMessageFlags::Contains,1);

        // 실제 증강 추첨 함수를 호출한다.
        const bool bSuccess = Growth->TryRollAugments(Offers);

        // 후보가 부족하면 반드시 false를 반환해야 한다.
        TestFalse(FString::Printf(TEXT("Roll must fail with %d candidates"),CandidateCount),bSuccess);

        // 실패 시 이전 추첨 결과가 남아 있으면 안 된다.
        TestEqual(FString::Printf(TEXT("Output must be empty with %d candidates"),
                CandidateCount),Offers.Num(),0);

        // 테스트 결과를 기록한다.
        AddInfo(FString::Printf(TEXT("[InsufficientPool] Candidates=%d | Success=%s | OutputCount=%d"),
            CandidateCount,bSuccess ? TEXT("True") : TEXT("False"),Offers.Num()));

        // 다음 테스트를 위해 임시 증강을 하나씩 제거한다.
        if (CandidateCount == 2)
        {
            TestTable->RemoveRow(TEXT("TestAugmentB"));
        }
        else if (CandidateCount == 1)
        {
            TestTable->RemoveRow(TEXT("TestAugmentA"));
        }
    }

    return !HasAnyErrors();
}

// 증강 후보 보관 및 재추첨 방지 자동화 테스트.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentOfferPersistenceTest,"ProjectYakuza.Growth.Augment.OfferPersistence",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter
)

bool FAugmentOfferPersistenceTest::RunTest(const FString& Parameters)
{
    // 실제 게임에서 사용하는 증강 데이터테이블을 로드한다.
    UDataTable* AugmentTable = LoadObject<UDataTable>(nullptr,TEXT("/Game/Game/Gameplay/Growth/Data/DT_Augment.DT_Augment"));

    UCurveTable* RateTable = LoadObject<UCurveTable>(nullptr,TEXT("/Game/Game/Gameplay/Growth/Data/CT_AugmentRate.CT_AugmentRate"));

    // 필수 데이터 로드 여부를 확인한다.
    if (!TestNotNull(TEXT("AugmentTable loaded"), AugmentTable))
    {
        return false;
    }

    if (!TestNotNull(TEXT("AugmentRateTable loaded"), RateTable))
    {
        return false;
    }

    // 테스트 전용 성장 컴포넌트를 생성한다.
    TStrongObjectPtr<UGrowthComponent> Growth(NewObject<UGrowthComponent>());

    if (!TestNotNull(TEXT("GrowthComponent created"), Growth.Get()))
    {
        return false;
    }

    // 기존 추첨 테스트와 동일한 환경을 구성한다.
    Growth->AugmentTable = AugmentTable;
    Growth->AugmentRateTable = RateTable;
    Growth->Level = 24;
    Growth->AugmentRandom.Initialize(12345);

    TArray<FName> Offers;

    // 1. 선택권이 없는 상태에서는 후보를 생성할 수 없어야 한다.
    Growth->PendingChoices = 0;

    // 이전 결과가 정상적으로 초기화되는지도 함께 검증한다.
    Offers.Add(TEXT("PreviousOffer"));

    TestFalse(TEXT("Cannot request offers without pending choices"),Growth->TryGetOffers(Offers));

    TestEqual(TEXT("Output must be empty without pending choices"),Offers.Num(),0);

    TestEqual(TEXT("No offers must be cached"),Growth->CurrentOffers.Num(),0);

    // 2. 레벨업으로 선택권을 획득한 상태를 구성한다.
    Growth->PendingChoices = 1;

    TArray<FName> FirstOffers;

    // 최초 요청 시 새로운 후보가 생성되어야 한다.
    if (!TestTrue(TEXT("First offer request must succeed"),Growth->TryGetOffers(FirstOffers)))
    {
        return false;
    }

    // 정상적인 후보 3개가 생성되었는지 확인한다.
    if (!TestEqual(TEXT("First offer count"),FirstOffers.Num(),3))
    {
        return false;
    }

    // 반환된 후보와 컴포넌트 내부에 보관된 후보가
    // 내용과 순서까지 동일한지 검증한다.
    TestTrue(TEXT("Cached offers must match returned offers"),Growth->CurrentOffers == FirstOffers);

    // 최초 추첨이 완료된 직후의 난수 상태를 저장한다.
    const int32 SeedAfterFirstRoll = Growth->AugmentRandom.GetCurrentSeed();

    // 3. 선택창을 반복해서 열고 닫는 상황을 가정한다.
    constexpr int32 RequestCount = 100;

    int32 FailedRequests = 0;
    int32 ChangedOffers = 0;
    int32 RandomChanges = 0;

    for (int32 Index = 0; Index < RequestCount; ++Index)
    {
        TArray<FName> RepeatedOffers;

        // 기존 후보가 정상적으로 반환되어야 한다.
        if (!Growth->TryGetOffers(RepeatedOffers))
        {
            ++FailedRequests;
            continue;
        }

        // 후보의 종류와 표시 순서가 모두 유지되어야 한다.
        if (RepeatedOffers != FirstOffers)
        {
            ++ChangedOffers;
        }

        // 기존 후보를 조회할 때는 난수를 소비하지 않아야 한다.
        if (Growth->AugmentRandom.GetCurrentSeed() != SeedAfterFirstRoll)
        {
            ++RandomChanges;
        }
    }

    // 반복 요청 결과를 기록한다.
    AddInfo(FString::Printf(TEXT("[OfferPersistence] Requests=%d | Failed=%d | Changed=%d | RandomChanges=%d"),
        RequestCount,FailedRequests,ChangedOffers,RandomChanges));

    TestEqual(TEXT("All repeated requests must succeed"),FailedRequests,0);

    TestEqual(TEXT("Offers must remain unchanged"),ChangedOffers,0);

    TestEqual(TEXT("Random state must remain unchanged"),RandomChanges,0);

    // 후보 조회만으로 선택권이 소모되면 안 된다.
    TestEqual(TEXT("Pending choices must remain unchanged"),Growth->GetPendingChoices(),1);

    return !HasAnyErrors();
}

// 증강 선택 유효성 검증 자동화 테스트.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAugmentSelectionValidationTest,
    "ProjectYakuza.Growth.Augment.SelectionValidation",
    EAutomationTestFlags::EditorContext |
    EAutomationTestFlags::ProductFilter
)

bool FAugmentSelectionValidationTest::RunTest(const FString& Parameters)
{
    // 실제 플레이어와 독립적인 성장 컴포넌트를 생성한다.
    TStrongObjectPtr<UGrowthComponent> Growth(NewObject<UGrowthComponent>());

    if (!TestNotNull(TEXT("GrowthComponent created"), Growth.Get()))
    {
        return false;
    }

    // 선택 후보와 미선택 후보를 구분하기 위한 임시 테이블.
    TStrongObjectPtr<UDataTable> TestTable(NewObject<UDataTable>());

    if (!TestNotNull(TEXT("Test table created"), TestTable.Get()))
    {
        return false;
    }

    TestTable->RowStruct = FAugmentRow::StaticStruct();

    // 일반 추첨 조건을 만족하는 증강 데이터를 구성한다.
    FAugmentRow TestRow;
    TestRow.Kind = EAugmentKind::Passive;
    TestRow.Grade = EAugmentGrade::Bronze;
    TestRow.Source = EAugmentSource::Normal;
    TestRow.Weight = 100.0f;
    TestRow.MaxRank = 5;

    const FName IdA(TEXT("TestAugmentA"));
    const FName IdB(TEXT("TestAugmentB"));
    const FName IdC(TEXT("TestAugmentC"));
    const FName IdD(TEXT("TestAugmentD"));

    TestTable->AddRow(IdA, TestRow);
    TestTable->AddRow(IdB, TestRow);
    TestTable->AddRow(IdC, TestRow);
    TestTable->AddRow(IdD, TestRow);

    Growth->AugmentTable = TestTable.Get();

    // 1. 선택권은 있지만 후보가 생성되지 않은 상태.
    Growth->PendingChoices = 1;

    TestFalse(TEXT("Cannot select before offers are generated"),Growth->CanSelectAugment(IdA));

    // 2. 후보는 생성되었지만 선택권이 없는 상태.
    Growth->CurrentOffers = {IdA, IdB, IdC};
    Growth->PendingChoices = 0;

    TestFalse(TEXT("Cannot select without pending choices"),Growth->CanSelectAugment(IdA));

    // 3. 정상적인 선택 환경 구성.
    Growth->PendingChoices = 1;

    TestTrue(TEXT("Offered augment A must be selectable"),Growth->CanSelectAugment(IdA));

    TestTrue(TEXT("Offered augment B must be selectable"),Growth->CanSelectAugment(IdB));

    TestTrue(TEXT("Offered augment C must be selectable"),Growth->CanSelectAugment(IdC));

    // 4. 유효하지 않은 ID 선택 차단.
    TestFalse(TEXT("Cannot select an empty ID"),Growth->CanSelectAugment(NAME_None));

    // 5. 데이터테이블에는 존재하지만
    // 현재 선택창에 등장하지 않은 증강 선택 차단.
    TestFalse(TEXT("Cannot select an unoffered augment"),Growth->CanSelectAugment(IdD));

    // 6. 후보 생성 이후 원본 데이터가 삭제된 상황을 가정한다.
    TestTable->RemoveRow(IdC);

    TestFalse(TEXT("Cannot select a missing data table row"),Growth->CanSelectAugment(IdC));

    // 이후 검증을 위해 삭제한 데이터를 복원한다.
    TestTable->AddRow(IdC, TestRow);

    // 7. 최대 강화 직전에는 추가 획득이 가능해야 한다.
    Growth->AugmentRanks.Add(IdA, 4);

    TestTrue(
        TEXT("Rank 4 augment must be selectable"),
        Growth->CanSelectAugment(IdA));

    // 8. 최대 강화 단계에 도달하면 추가 획득을 차단한다.
    Growth->AugmentRanks.Add(IdA, 5);

    TestFalse(TEXT("Max rank augment must not be selectable"),Growth->CanSelectAugment(IdA));

    // 9. 선택 가능 여부를 검사하는 과정에서
    // 선택권 및 강화 단계가 변경되지 않아야 한다.
    TestEqual(TEXT("Validation must not consume pending choices"),Growth->GetPendingChoices(),1);

    TestEqual(TEXT("Validation must not change augment rank"),Growth->GetAugmentRank(IdA),5);

    // 후보 목록이 그대로 유지되는지 확인한다.
    const TArray<FName> ExpectedOffers = {IdA, IdB, IdC};

    TestTrue(TEXT("Validation must not change current offers"),Growth->CurrentOffers == ExpectedOffers);

    AddInfo(FString::Printf(TEXT("[SelectionValidation] PendingChoices=%d | CurrentOffers=%d | RankA=%d"),
        Growth->GetPendingChoices(),Growth->CurrentOffers.Num(),Growth->GetAugmentRank(IdA)));

    return !HasAnyErrors();
}

// 일반 증강 후보 수에 따른 대체 보상 보충 검증.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FAugmentFallbackOffersTest,
    "ProjectYakuza.Growth.Augment.FallbackOffers",
    EAutomationTestFlags::EditorContext |
    EAutomationTestFlags::ProductFilter
)

bool FAugmentFallbackOffersTest::RunTest(
    const FString& Parameters)
{
    // 실제 플레이어와 독립적인 테스트 환경을 생성한다.
    TStrongObjectPtr<UGrowthComponent> Growth(
        NewObject<UGrowthComponent>());

    TStrongObjectPtr<UDataTable> Table(
        NewObject<UDataTable>());

    TStrongObjectPtr<UCurveTable> Rates(
        NewObject<UCurveTable>());

    if (!TestNotNull(TEXT("Growth created"), Growth.Get())
        || !TestNotNull(TEXT("Table created"), Table.Get())
        || !TestNotNull(TEXT("Rates created"), Rates.Get()))
    {
        return false;
    }

    // 실제 증강 데이터와 동일한 행 구조를 사용한다.
    Table->RowStruct = FAugmentRow::StaticStruct();

    // 브론즈 등급만 사용하는 독립적인 추첨 환경을 구성한다.
    AugmentTest::AddGradeCurve(
        Rates.Get(), TEXT("Bronze"), 100.0f);

    Growth->AugmentTable = Table.Get();
    Growth->AugmentRateTable = Rates.Get();
    Growth->Level = 1;

    // 테스트 결과를 재현할 수 있도록 난수 시드를 고정한다.
    Growth->AugmentRandom.Initialize(12345);

    // 일반 후보 수를 4개부터 0개까지 줄여가며 검증한다.
    for (int32 NormalCount = 4; NormalCount >= 0; --NormalCount)
    {
        // 이전 테스트의 데이터가 다음 테스트에 영향을 주지 않도록 초기화한다.
        Table->EmptyTable();

        TSet<FName> NormalIds;
        TSet<FName> FallbackIds;

        // 일반 증강 생성.
        for (int32 Index = 0; Index < NormalCount; ++Index)
        {
            const FName Id(*FString::Printf(TEXT("Normal_%d"), Index));

            Table->AddRow(Id,AugmentTest::MakeNormal(EAugmentGrade::Bronze));

            NormalIds.Add(Id);
        }

        // 대체 보상 3개 생성.
        for (int32 Index = 0; Index < 3; ++Index)
        {
            const FName Id(*FString::Printf(TEXT("Fallback_%d"), Index));

            Table->AddRow(Id,AugmentTest::MakeFallback());

            FallbackIds.Add(Id);
        }

        // 일반 증강을 우선 사용하고 부족한 수만큼 보충해야 한다.
        const int32 ExpectedNormal = FMath::Min(NormalCount, 3);

        const int32 ExpectedFallback = 3 - ExpectedNormal;

        int32 Failed = 0;

        // 난수에 따라 결과가 달라져도 구성 규칙이 유지되는지 검사한다.
        for (int32 Roll = 0; Roll < 1000; ++Roll)
        {
            TArray<FName> Offers;

            if (!Growth->TryRollAugments(Offers) || Offers.Num() != 3)
            {
                ++Failed;
                continue;
            }

            TSet<FName> UniqueIds;

            int32 ActualNormal = 0;
            int32 ActualFallback = 0;

            // 후보 ID의 중복 여부 및 종류별 개수를 검사한다.
            for (const FName& Id : Offers)
            {
                UniqueIds.Add(Id);

                if (NormalIds.Contains(Id))
                {
                    ++ActualNormal;
                }
                else if (FallbackIds.Contains(Id))
                {
                    ++ActualFallback;
                }
            }

            // 미등록 ID가 포함된 경우에도 개수 검증에서 실패한다.
            if (UniqueIds.Num() != 3 || ActualNormal != ExpectedNormal || ActualFallback != ExpectedFallback)
            {
                ++Failed;
            }
        }

        TestEqual(FString::Printf(TEXT("Fallback composition with %d normal candidates"),
                NormalCount),Failed,0);

        AddInfo(FString::Printf(TEXT("[FallbackOffers] Normal=%d | ExpectedNormal=%d | ExpectedFallback=%d | Rolls=1000 | Failed=%d"),
            NormalCount,ExpectedNormal,ExpectedFallback,Failed));
    }

    // 일반 후보와 대체 보상을 합쳐도 3개 미만이면 실패해야 한다.
    Table->EmptyTable();

    Table->AddRow(TEXT("Normal_A"),AugmentTest::MakeNormal(EAugmentGrade::Bronze));

    Table->AddRow(TEXT("Fallback_A"),AugmentTest::MakeFallback());

    TArray<FName> Offers;

    // 이전 결과가 남아 있어도 실패 시 초기화되어야 한다.
    Offers.Add(TEXT("PreviousOffer"));

    AddExpectedMessagePlain(TEXT("[Growth] Not enough candidates: 2 / 3"),ELogVerbosity::Warning,
        EAutomationExpectedMessageFlags::Contains,1);

    TestFalse(TEXT("Insufficient mixed pool must fail"),Growth->TryRollAugments(Offers));

    TestEqual(TEXT("Failed roll must clear previous offers"),Offers.Num(),0);

    return !HasAnyErrors();
}

// 등급별 등장 가중치가 0인 경우의 대체 보상 처리 검증.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentZeroWeightFallbackTest,"ProjectYakuza.Growth.Augment.ZeroWeightFallback",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter
)

bool FAugmentZeroWeightFallbackTest::RunTest(const FString& Parameters)
{
    TStrongObjectPtr<UGrowthComponent> Growth(NewObject<UGrowthComponent>());

    TStrongObjectPtr<UDataTable> Table(NewObject<UDataTable>());

    TStrongObjectPtr<UCurveTable> Rates(NewObject<UCurveTable>());

    if (!TestNotNull(TEXT("Growth created"), Growth.Get())
        || !TestNotNull(TEXT("Table created"), Table.Get())
        || !TestNotNull(TEXT("Rates created"), Rates.Get()))
    {
        return false;
    }

    Table->RowStruct = FAugmentRow::StaticStruct();

    // 현재 레벨에서 브론즈만 등장할 수 있도록 구성한다.
    AugmentTest::AddGradeCurve(Rates.Get(), TEXT("Bronze"), 100.0f);

    AugmentTest::AddGradeCurve(Rates.Get(), TEXT("Gold"), 0.0f);

    Growth->AugmentTable = Table.Get();
    Growth->AugmentRateTable = Rates.Get();
    Growth->Level = 1;
    Growth->AugmentRandom.Initialize(12345);

    // 일반 증강 3개 구성.
    Table->AddRow(TEXT("Bronze_A"),AugmentTest::MakeNormal(EAugmentGrade::Bronze));

    Table->AddRow(TEXT("Gold_A"),AugmentTest::MakeNormal(EAugmentGrade::Gold));

    Table->AddRow(TEXT("Gold_B"),AugmentTest::MakeNormal(EAugmentGrade::Gold));

    // 대체 보상 3개 구성.
    Table->AddRow(TEXT("Fallback_A"),AugmentTest::MakeFallback());

    Table->AddRow(TEXT("Fallback_B"),AugmentTest::MakeFallback());

    Table->AddRow(TEXT("Fallback_C"),AugmentTest::MakeFallback());

    TArray<FName> Offers;

    // Case 1. 일반 후보 중 브론즈만 등장 가능하다.
    // 브론즈 1개와 대체 보상 2개가 선정되어야 한다.
    TestTrue(TEXT("Mixed weight roll succeeds"),Growth->TryRollAugments(Offers));

    TestEqual(TEXT("Three offers"), Offers.Num(), 3);

    TestTrue(TEXT("Bronze must be selected"),Offers.Contains(FName(TEXT("Bronze_A"))));

    TestFalse(TEXT("Gold A must not appear"),Offers.Contains(FName(TEXT("Gold_A"))));

    TestFalse(TEXT("Gold B must not appear"),Offers.Contains(FName(TEXT("Gold_B"))));

    AddInfo(FString::Printf(TEXT("[ZeroWeightFallback] Mixed | Offers=%d"),Offers.Num()));

    // Case 2. 모든 일반 후보의 등장 확률이 0이다.
    // 대체 보상만으로 선택지 3개를 구성해야 한다.
    Table->RemoveRow(TEXT("Bronze_A"));

    Table->AddRow(TEXT("Gold_C"),AugmentTest::MakeNormal(EAugmentGrade::Gold));

    TestTrue(TEXT("Fallback only roll succeeds"),Growth->TryRollAugments(Offers));

    TestEqual(TEXT("Three fallback offers"),Offers.Num(),3);

    TestTrue(TEXT("Fallback A selected"),Offers.Contains(FName(TEXT("Fallback_A"))));

    TestTrue(TEXT("Fallback B selected"),Offers.Contains(FName(TEXT("Fallback_B"))));

    TestTrue(TEXT("Fallback C selected"),Offers.Contains(FName(TEXT("Fallback_C"))));

    AddInfo(FString::Printf(TEXT("[ZeroWeightFallback] AllZero | Offers=%d"),Offers.Num()));

    // Case 3. 정상적으로 추첨 가능한 후보가 부족하다.
    // 일반 후보가 존재하더라도 0 가중치 후보는 선택할 수 없다.
    Table->RemoveRow(TEXT("Fallback_B"));
    Table->RemoveRow(TEXT("Fallback_C"));
    Table->RemoveRow(TEXT("Gold_C"));

    Table->AddRow(TEXT("Bronze_A"),AugmentTest::MakeNormal(EAugmentGrade::Bronze));

    AddExpectedMessagePlain(TEXT("[Growth] Failed to fill fallback offers."),ELogVerbosity::Warning,
        EAutomationExpectedMessageFlags::Contains,1);

    TestFalse(TEXT("Insufficient eligible candidates must fail"),Growth->TryRollAugments(Offers));

    TestEqual(TEXT("Failed roll clears output"),Offers.Num(),0);

    // Case 4. 필수 커브가 누락된 데이터 오류 검증.
    // 대체 보상이 충분해도 잘못된 커브를 무시하면 안 된다.
    Table->AddRow(TEXT("Fallback_B"),AugmentTest::MakeFallback());

    Table->AddRow(TEXT("Fallback_C"),AugmentTest::MakeFallback());

    // Gold 커브가 존재하지 않는 별도의 테스트 테이블을 생성한다.
    TStrongObjectPtr<UCurveTable> InvalidRates(NewObject<UCurveTable>());

    AugmentTest::AddGradeCurve(InvalidRates.Get(), TEXT("Bronze"), 100.0f);

    Growth->AugmentRateTable = InvalidRates.Get();

    AddExpectedMessagePlain(TEXT("[Growth] Missing grade curve"),ELogVerbosity::Error,EAutomationExpectedMessageFlags::Contains,1);

    TestFalse(TEXT("Missing grade curve must fail"),Growth->TryRollAugments(Offers));

    TestEqual(TEXT("Invalid curve clears output"),Offers.Num(),0);

    return !HasAnyErrors();
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentCurrencyRewardTest,"ProjectYakuza.Growth.Augment.CurrencyReward",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter
)

bool FAugmentCurrencyRewardTest::RunTest(const FString& Parameters)
{
    // 실제 캐릭터 및 외부 데이터 에셋에 의존하지 않는
    // 테스트 전용 성장 컴포넌트를 생성한다.
    TStrongObjectPtr<UGrowthComponent> Growth(NewObject<UGrowthComponent>());

    if (!TestNotNull(TEXT("Growth created"), Growth.Get()))
    {
        return false;
    }

    // 테스트 전용 재화 보상 데이터를 구성한다.
    const FName Id(TEXT("Salvage"));

    FAugmentRow Row;

    Row.Kind = EAugmentKind::Reward;
    Row.Source = EAugmentSource::Fallback;
    Row.RewardType = ERewardType::Currency;
    Row.MaxRank = 1;
    Row.Magnitude.Value = 100.0f;

    // Case 1. 초기 재화가 0인지 검사한다.
    TestEqual(TEXT("Initial currency must be zero"),Growth->GetRewardCurrency(), int64(0));

    // Case 2. 동일한 재화 보상을 반복 획득해도
    // 정상적으로 지급되고 누적되는지 검사한다.
    for (int32 Index = 1; Index <= 6; ++Index)
    {
        TestTrue(TEXT("Currency reward must succeed"),Growth->ApplyReward(Id, Row));

        TestEqual(TEXT("Currency must accumulate"),Growth->GetRewardCurrency(), int64(Index) * 100);
    }

    AddInfo(FString::Printf(TEXT("[CurrencyReward] Repeated=6 | Total=%lld"),static_cast<long long>(Growth->GetRewardCurrency())));

    // Case 3. 0, 음수, 소수점 지급량을 거부하고
    // 기존 누적 재화가 유지되는지 검사한다.
    for (float InvalidAmount : {0.0f, -1.0f, 1.5f})
    {
        Row.Magnitude.Value = InvalidAmount;

        TestFalse(TEXT("Invalid currency offer must be rejected"),Growth->CanOfferFallback(Id, Row));

        TestFalse(TEXT("Invalid currency payment must fail"),Growth->ApplyReward(Id, Row));

        TestEqual(TEXT("Invalid payment must preserve currency"),Growth->GetRewardCurrency(), int64(600));
    }

    AddInfo(TEXT("[CurrencyReward] Invalid amounts rejected"));

    // Case 4. int64의 최댓값에 정확히 도달하는 지급은 허용한다.
    Row.Magnitude.Value = 100.0f;

    Growth->RewardCurrency = MAX_int64 - 100;

    TestTrue(TEXT("Exact maximum currency must be allowed"),Growth->ApplyReward(Id, Row));

    TestEqual(TEXT("Currency must reach int64 maximum"),Growth->GetRewardCurrency(), int64(MAX_int64));

    // Case 5. 최댓값을 초과하는 추가 지급을 거부한다.
    TestFalse(TEXT("Overflow offer must be rejected"),Growth->CanOfferFallback(Id, Row));

    TestFalse(TEXT("Currency overflow must be prevented"),Growth->ApplyReward(Id, Row));

    TestEqual(TEXT("Overflow must preserve existing currency"),Growth->GetRewardCurrency(), int64(MAX_int64));

    AddInfo(TEXT("[CurrencyReward] Overflow prevention verified"));

    return !HasAnyErrors();
}

// 증강 카드의 표시 정보와 조회 과정의 상태 보존을 검증한다.
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentCardDataTest,"ProjectYakuza.Growth.Augment.CardData",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter
)

bool FAugmentCardDataTest::RunTest(const FString& Parameters)
{
    // 테스트 전용 성장 컴포넌트를 생성한다.
    TStrongObjectPtr<UGrowthComponent> Growth(NewObject<UGrowthComponent>());

    // 실제 프로젝트 에셋에 의존하지 않는 임시 테이블을 생성한다.
    TStrongObjectPtr<UDataTable> Table(NewObject<UDataTable>());

    TStrongObjectPtr<UCurveTable> Values(NewObject<UCurveTable>());

    if (!TestNotNull(TEXT("Growth created"), Growth.Get()) ||
        !TestNotNull(TEXT("Table created"), Table.Get()) ||
        !TestNotNull(TEXT("Values created"), Values.Get()))
    {
        return false;
    }

    // 실제 증강 데이터테이블과 동일한 행 구조체를 사용한다.
    Table->RowStruct = FAugmentRow::StaticStruct();

    // 테스트에서 사용할 증강 ID를 정의한다.
    const FName AttackId(TEXT("AttackSpeed"));
    const FName HealId(TEXT("EmergencyRepair"));
    const FName CurrencyId(TEXT("Salvage"));

    // 실제 급속 재장전과 동일한 강화 단계별 배율을 구성한다.
    FRichCurve& AttackCurve = Values->AddRichCurve(AttackId);

    AttackCurve.AddKey(1.0f, 1.2f);
    AttackCurve.AddKey(2.0f, 1.4f);
    AttackCurve.AddKey(3.0f, 1.6f);
    AttackCurve.AddKey(4.0f, 1.8f);
    AttackCurve.AddKey(5.0f, 2.0f);

    // 기존 테스트 헬퍼를 재사용하여 일반 패시브를 생성한다.
    FAugmentRow AttackRow = AugmentTest::MakeNormal(EAugmentGrade::Bronze);

    AttackRow.DisplayName = FText::FromString(TEXT("급속 재장전"));
    AttackRow.EffectLabel = FText::FromString(TEXT("공격속도 증가"));
    AttackRow.MagnitudeTag = AugmentTags::AttackSpeedMultiplier;

    // 강화 단계에 따라 서로 다른 수치를 조회하도록 커브를 연결한다.
    AttackRow.Magnitude.SetScalingValue(1.0f, AttackId, Values.Get());

    Table->AddRow(AttackId, AttackRow);

    // 즉시 회복 보상의 표시 데이터를 구성한다.
    // 실제 GE 적용은 이번 테스트의 검증 범위에서 제외한다.
    FAugmentRow HealRow = AugmentTest::MakeFallback();

    HealRow.DisplayName = FText::FromString(TEXT("긴급 수복"));
    HealRow.MagnitudeTag = AugmentTags::HealAmount;
    HealRow.Magnitude.Value = 0.3f;

    Table->AddRow(HealId, HealRow);

    // 재화 보상은 GameplayEffect와 GameplayTag를 사용하지 않는다.
    FAugmentRow CurrencyRow;

    CurrencyRow.DisplayName = FText::FromString(TEXT("전리품 회수"));
    CurrencyRow.Kind = EAugmentKind::Reward;
    CurrencyRow.Source = EAugmentSource::Fallback;
    CurrencyRow.RewardType = ERewardType::Currency;
    CurrencyRow.MaxRank = 1;
    CurrencyRow.Magnitude.Value = 100.0f;

    Table->AddRow(CurrencyId, CurrencyRow);

    // 실제 카드 조회가 가능한 상태를 직접 구성한다.
    Growth->AugmentTable = Table.Get();
    Growth->PendingChoices = 1;
    Growth->CurrentOffers = { AttackId, HealId, CurrencyId };

    // 카드 조회 결과를 저장한다.
    FAugmentCardData Card;

    // Case 1. 신규 패시브 획득 시 현재 단계는 0, 다음 단계는 1이다.
    TestTrue(TEXT("New passive card must be available"),Growth->TryGetCardData(AttackId, Card));

    TestEqual(TEXT("Card ID"), Card.Id, AttackId);

    TestEqual(TEXT("Display name"),Card.DisplayName.ToString(), FString(TEXT("급속 재장전")));

    TestEqual(TEXT("Card kind"),Card.Kind, EAugmentKind::Passive);

    TestEqual(TEXT("Card grade"),Card.Grade, EAugmentGrade::Bronze);

    TestEqual(TEXT("New passive current rank"),Card.CurrentRank, 0);

    TestEqual(TEXT("New passive next rank"),Card.NextRank, 1);

    TestEqual(TEXT("Passive max rank"),Card.MaxRank, 5);

    TestEqual(TEXT("Attack speed display format"),Card.ValueFormat, EAugmentValueFormat::Multiplier);

    TestTrue(TEXT("New passive current value must be zero"),FMath::IsNearlyZero(Card.CurrentValue));

    TestTrue(TEXT("New passive next value must be 1.2"),FMath::IsNearlyEqual(Card.NextValue, 1.2f));

    // Case 2. 급속 재장전을 이미 2단계 보유한 상태를 구성한다.
    Growth->AugmentRanks.Add(AttackId, 2);

    TestTrue(TEXT("Owned passive card must be available"),Growth->TryGetCardData(AttackId, Card));

    TestEqual(TEXT("Owned passive current rank"),Card.CurrentRank, 2);

    TestEqual(TEXT("Owned passive next rank"),Card.NextRank, 3);

    // Case 3. 현재 단계와 다음 단계의 커브 수치를 각각 검증한다.
    TestTrue(TEXT("Current multiplier must be 1.4"),FMath::IsNearlyEqual(Card.CurrentValue, 1.4f));

    TestTrue(TEXT("Next multiplier must be 1.6"),FMath::IsNearlyEqual(Card.NextValue, 1.6f));

    AddInfo(FString::Printf(TEXT("[CardData] Passive | Rank=%d->%d | Value=%.2f->%.2f"),
        Card.CurrentRank,Card.NextRank,Card.CurrentValue,Card.NextValue));

    // Case 4. 즉시 회복 보상은 강화 단계와 이전 효과 수치를 표시하지 않는다.
    TestTrue(TEXT("Heal card must be available"),Growth->TryGetCardData(HealId, Card));

    TestEqual(TEXT("Heal card kind"),Card.Kind, EAugmentKind::Reward);

    TestEqual(TEXT("Heal reward type"),Card.RewardType, ERewardType::Effect);

    TestEqual(TEXT("Heal display format"),Card.ValueFormat, EAugmentValueFormat::Percent);

    TestEqual(TEXT("Reward current rank"),Card.CurrentRank, 0);

    TestEqual(TEXT("Reward next rank"),Card.NextRank, 0);

    TestEqual(TEXT("Reward max rank"),Card.MaxRank, 0);

    TestTrue(TEXT("Heal amount must be 30 percent"),FMath::IsNearlyEqual(Card.NextValue, 0.3f));

    TestTrue(TEXT("Instant reward duration must be zero"),FMath::IsNearlyZero(Card.Duration));

    AddInfo(FString::Printf(TEXT("[CardData] Heal | Value=%.2f"),Card.NextValue));

    // Case 5. 재화 보상의 지급 방식과 지급 예정 수치를 검증한다.
    TestTrue(TEXT("Currency card must be available"),Growth->TryGetCardData(CurrencyId, Card));

    TestEqual(TEXT("Currency reward type"),Card.RewardType, ERewardType::Currency);

    TestEqual(TEXT("Currency display format"),Card.ValueFormat, EAugmentValueFormat::Currency);

    TestTrue(TEXT("Currency value must be 100"),FMath::IsNearlyEqual(Card.NextValue, 100.0f));

    // 카드 조회만으로 실제 재화가 지급되어서는 안 된다.
    TestEqual(TEXT("Card lookup must not grant currency"),Growth->GetRewardCurrency(), int64(0));

    AddInfo(FString::Printf(TEXT("[CardData] Currency | Value=%.2f"),Card.NextValue));

    // Case 6. 현재 후보에 포함되지 않은 ID의 조회를 거부한다.
    const FName InvalidId(TEXT("InvalidAugment"));

    TestFalse(TEXT("Invalid card lookup must fail"),Growth->TryGetCardData(InvalidId, Card));

    // Case 7. 실패한 조회에 이전 카드 정보가 남아 있지 않아야 한다.
    TestTrue(TEXT("Failed lookup must clear ID"),Card.Id.IsNone());

    TestTrue(TEXT("Failed lookup must clear display name"),Card.DisplayName.IsEmpty());

    TestTrue(TEXT("Failed lookup must clear value"),FMath::IsNearlyZero(Card.NextValue));

    TestEqual(TEXT("Failed lookup must clear format"),Card.ValueFormat, EAugmentValueFormat::None);

    // Case 8. 동일한 카드를 반복 조회해도 게임 상태가 바뀌지 않아야 한다.
    const TArray<FName> OriginalOffers = Growth->CurrentOffers;
    const int32 OriginalChoices = Growth->GetPendingChoices();

    for (int32 Index = 0; Index < 100; ++Index)
    {
        TestTrue(TEXT("Repeated card lookup must succeed"),Growth->TryGetCardData(AttackId, Card));

        TestTrue(TEXT("Repeated lookup must preserve next value"),FMath::IsNearlyEqual(Card.NextValue, 1.6f));
    }

    TestTrue(TEXT("Card lookup must preserve offers"),Growth->CurrentOffers == OriginalOffers);

    TestEqual(TEXT("Card lookup must preserve pending choices"),Growth->GetPendingChoices(), OriginalChoices);

    TestEqual(TEXT("Card lookup must preserve augment rank"),Growth->GetAugmentRank(AttackId), 2);

    TestEqual(TEXT("Card lookup must preserve currency"),Growth->GetRewardCurrency(), int64(0));

    AddInfo(TEXT("[CardData] Repeated=100 | State preserved"));

    // Case 9. 최대 단계에 도달한 일반 증강의 조회를 거부한다.
    Growth->AugmentRanks.Add(AttackId, 5);

    TestFalse(TEXT("Max rank card lookup must fail"),Growth->TryGetCardData(AttackId, Card));

    TestTrue(TEXT("Max rank failure must clear card"),Card.Id.IsNone());

    // Case 10. 선택권이 없으면 대체 보상도 조회할 수 없다.
    Growth->PendingChoices = 0;

    TestFalse(TEXT("No pending choices must reject card lookup"),Growth->TryGetCardData(CurrencyId, Card));

    TestTrue(TEXT("No choices failure must clear card"),Card.Id.IsNone());

    AddInfo(TEXT("[CardData] Invalid ID, max rank and no choices verified"));

    return !HasAnyErrors();
}

#if WITH_EDITOR

/**
 * 지속형 패시브 증강의 GameplayEffect 설정을 검증한다.
 *
 * 실제 프로젝트의 GameplayEffect 에셋을 사용하여
 * 지속 방식 및 SetByCaller 설정 오류를 검출한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentPassiveEffectValidationTest,"ProjectYakuza.Growth.Augment.PassiveEffectValidation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentPassiveEffectValidationTest::RunTest(const FString& Parameters)
{
    // 기존 공격속도 증가 패시브 효과를 불러온다.
    UClass* PassiveEffect = LoadClass<UGameplayEffect>(nullptr,
        TEXT("/Game/Game/Gameplay/Growth/Effects/GE_AttackSpeed_Boost.GE_AttackSpeed_Boost_C"));

    // 즉시 회복 효과를 잘못된 지속 방식 검증에 활용한다.
    UClass* InstantEffect = LoadClass<UGameplayEffect>(nullptr,
        TEXT("/Game/Game/Gameplay/Growth/Effects/GE_EmergencyRepair.GE_EmergencyRepair_C"));

    // 기간제 공격속도 효과를 검증에 활용한다.
    UClass* DurationEffect = LoadClass<UGameplayEffect>(nullptr,
        TEXT("/Game/Game/Gameplay/Growth/Effects/GE_StimPack.GE_StimPack_C"));

    if (!TestNotNull(TEXT("지속형 GE 로드"), PassiveEffect))
    {
        return false;
    }

    if (!TestNotNull(TEXT("즉시 적용 GE 로드"), InstantEffect))
    {
        return false;
    }

    if (!TestNotNull(TEXT("기간제 GE 로드"), DurationEffect))
    {
        return false;
    }

    // 정상적인 지속형 패시브 데이터를 준비한다.
    FAugmentRow ValidRow = AugmentTest::MakeValidationRow();

    ValidRow.EffectClass = PassiveEffect;
    ValidRow.MagnitudeTag = AugmentTags::AttackSpeedMultiplier;

    bool bPassed = true;

    // 1. Infinite GE와 일치하는 태그는 정상 등록되어야 한다.
    bPassed &= AugmentTest::VerifyValidation(*this,TEXT("정상 지속형 패시브"),ValidRow,EDataValidationResult::Valid,0);

    // 2. Instant GE는 지속형 패시브로 등록할 수 없다.
    {
        FAugmentRow Row = ValidRow;

        Row.EffectClass = InstantEffect;

        // 지속 방식만 검증하도록 실제 GE에 맞는 태그를 지정한다.
        Row.MagnitudeTag = AugmentTags::HealAmount;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("Instant GE 등록 차단"),Row,EDataValidationResult::Invalid,1);
    }

    // 3. 기간제 GE는 지속형 패시브로 등록할 수 없다.
    {
        FAugmentRow Row = ValidRow;

        Row.EffectClass = DurationEffect;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("Duration GE 등록 차단"),Row,EDataValidationResult::Invalid,1);
    }

    // 4. SetByCaller 태그가 누락된 데이터를 차단한다.
    {
        FAugmentRow Row = ValidRow;

        Row.MagnitudeTag = FGameplayTag();

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("MagnitudeTag 누락 차단"),Row,EDataValidationResult::Invalid,1);
    }

    // 5. GE와 데이터테이블의 태그가 서로 다른 경우를 차단한다.
    {
        FAugmentRow Row = ValidRow;

        Row.MagnitudeTag = AugmentTags::MaxHealthBonus;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("SetByCaller 태그 불일치 차단"),Row,EDataValidationResult::Invalid,1);
    }

    AddInfo(FString::Printf(TEXT("[PassiveEffectValidation] Cases=5 | Passed=%s"),bPassed ? TEXT("True") : TEXT("False")));

    return bPassed;
}

/**
 * 조건부 패시브 증강의 GameplayAbility 설정을 검증한다.
 *
 * GA와 GE의 중복 등록 및 유효하지 않은 Ability 지급을
 * 데이터 검증 단계에서 차단하는지 확인한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentPassiveAbilityValidationTest,"ProjectYakuza.Growth.Augment.PassiveAbilityValidation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentPassiveAbilityValidationTest::RunTest(const FString& Parameters)
{
    // 아직 패시브 전용 GA가 없으므로 프로젝트에 존재하는
    // 구체 GameplayAbility 클래스를 구조 검증용으로 재사용한다.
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

    FAugmentRow ValidRow = AugmentTest::MakeValidationRow();

    ValidRow.AbilityClass = ValidAbility;

    bool bPassed = true;

    // 1. 구체 GameplayAbility만 지정된 패시브는 허용한다.
    bPassed &= AugmentTest::VerifyValidation(*this,TEXT("정상 조건부 패시브"),ValidRow,EDataValidationResult::Valid,0);

    // 2. GA와 GE가 모두 없는 패시브는 차단한다.
    {
        FAugmentRow Row = ValidRow;

        Row.AbilityClass = nullptr;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("GA 및 GE 미지정 차단"),Row,EDataValidationResult::Invalid,1);
    }

    // 3. GA와 GE를 동시에 지정할 수 없다.
    {
        FAugmentRow Row = ValidRow;

        Row.EffectClass = PassiveEffect;
        Row.MagnitudeTag = AugmentTags::AttackSpeedMultiplier;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("GA 및 GE 중복 지정 차단"),Row,EDataValidationResult::Invalid,1);
    }

    // 4. 추상 GameplayAbility는 직접 지급할 수 없다.
    {
        FAugmentRow Row = ValidRow;

        Row.AbilityClass = AbstractAbility;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("추상 GameplayAbility 등록 차단"),Row,EDataValidationResult::Invalid,1);
    }

    // 5. GA 전용 패시브 행에 GE용 태그를 지정할 수 없다.
    {
        FAugmentRow Row = ValidRow;

        Row.MagnitudeTag = AugmentTags::AttackSpeedMultiplier;

        bPassed &= AugmentTest::VerifyValidation(*this,TEXT("GA 전용 패시브의 MagnitudeTag 지정 차단"),Row,EDataValidationResult::Invalid,1);
    }

    AddInfo(FString::Printf(TEXT("[PassiveAbilityValidation] Cases=5 | Passed=%s"),bPassed ? TEXT("True") : TEXT("False")));

    return bPassed;
}

/**
 * 조건부 패시브 증강을 최초 획득했을 때
 * GameplayAbility가 정상적으로 지급되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentPassiveAbilityGrantTest,"ProjectYakuza.Growth.Augment.PassiveAbilityGrant",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentPassiveAbilityGrantTest::RunTest(const FString& Parameters)
{
    AugmentTest::FPassiveTestContext Context;

    // 테스트 성공 여부와 관계없이 월드를 정리한다.
    ON_SCOPE_EXIT
    {
        Context.Cleanup();
    };

    if (!TestTrue(TEXT("테스트 환경 생성"), Context.Initialize()))
    {
        return false;
    }

    UGrowthComponent* Growth = Context.Growth;
    UAbilitySystemComponent* ASC = Context.ASC;

    // 패시브 전용 GA 제작 전까지 기존 구체 Ability를 재사용한다.
    // 실제 공격 실행 없이 지급 여부만 검증한다.
    UClass* AbilityClass = LoadClass<UGameplayAbility>(nullptr,
        TEXT("/Game/Game/AbilitySystem/Abilities/GA_BasicFire_Player.GA_BasicFire_Player_C"));

    if (!TestNotNull(TEXT("테스트용 GA 로드"), AbilityClass))
    {
        return false;
    }

    // 실제 증강 데이터테이블을 변경하지 않는 임시 테이블을 생성한다.
    Growth->AugmentTable = NewObject<UDataTable>(Growth);
    Growth->AugmentTable->RowStruct = FAugmentRow::StaticStruct();

    const FName Id(TEXT("TestPassiveAbility"));
    const FName IdB(TEXT("TestPassiveB"));
    const FName IdC(TEXT("TestPassiveC"));

    // 조건부 패시브 증강 데이터를 구성한다.
    FAugmentRow Row = AugmentTest::MakeValidationRow();
    Row.AbilityClass = AbilityClass;

    Growth->AugmentTable->AddRow(Id, Row);

    // 레벨업으로 선택권 1개와 후보 3개를 받은 상태를 재현한다.
    Growth->PendingChoices = 1;
    Growth->CurrentOffers = { Id, IdB, IdC };

    // 지급 전에는 해당 Ability를 보유하지 않아야 한다.
    TestNull(TEXT("최초 획득 전 Ability 미보유"),ASC->FindAbilitySpecFromClass(AbilityClass));

    // 실제 증강 선택 함수를 통해 Ability를 지급한다.
    if (!TestTrue(TEXT("조건부 패시브 최초 선택 성공"),Growth->TrySelectAugment(Id)))
    {
        return false;
    }

    // 성장 시스템에 지급 핸들이 저장되었는지 확인한다.
    const FGameplayAbilitySpecHandle* Handle = Growth->PassiveAbilities.Find(Id);

    if (!TestNotNull(TEXT("Ability 핸들 저장"), Handle))
    {
        return false;
    }

    TestTrue(TEXT("유효한 지급 핸들"), Handle->IsValid());

    // ASC에 실제로 등록된 AbilitySpec을 조회한다.
    const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(*Handle);

    if (!TestNotNull(TEXT("ASC에 Ability 지급"), Spec))
    {
        return false;
    }

    // 지급 대상 및 초기 강화 단계를 검증한다.
    TestTrue(TEXT("지급된 Ability 클래스 일치"),IsValid(Spec->Ability) && Spec->Ability->GetClass() == AbilityClass);

    TestEqual(TEXT("최초 Ability Level"), Spec->Level, 1);

    TestTrue(TEXT("Ability 지급 출처 확인"),Spec->SourceObject.Get() == Growth);

    // 성장 시스템 상태가 정상적으로 변경되었는지 검증한다.
    TestEqual(TEXT("증강 강화 단계"), Growth->GetAugmentRank(Id), 1);

    TestEqual(TEXT("저장된 Ability 핸들 개수"),Growth->PassiveAbilities.Num(), 1);

    TestEqual(TEXT("ASC에 등록된 Ability 개수"),ASC->GetActivatableAbilities().Num(), 1);

    TestEqual(TEXT("선택권 1회 차감"),Growth->GetPendingChoices(), 0);

    TestEqual(TEXT("선택 완료 후 후보 초기화"),Growth->CurrentOffers.Num(), 0);

    TestEqual(TEXT("불필요한 GE 생성 방지"),Growth->ActiveEffects.Num(), 0);

    AddInfo(FString::Printf(TEXT("[PassiveAbilityGrant] Rank=%d | Abilities=%d | Pending=%d"),
        Growth->GetAugmentRank(Id),ASC->GetActivatableAbilities().Num(),Growth->GetPendingChoices()));

    return !HasAnyErrors();
}

/**
 * 동일 조건부 패시브 증강을 반복 획득할 때
 * Ability가 중복 지급되지 않고 기존 Level만 증가하는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentPassiveAbilityUpgradeTest,"ProjectYakuza.Growth.Augment.PassiveAbilityUpgrade",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentPassiveAbilityUpgradeTest::RunTest(const FString& Parameters)
{
    AugmentTest::FPassiveTestContext Context;

    ON_SCOPE_EXIT
    {
        Context.Cleanup();
    };

    if (!TestTrue(TEXT("테스트 환경 생성"), Context.Initialize()))
    {
        return false;
    }

    UGrowthComponent* Growth = Context.Growth;
    UAbilitySystemComponent* ASC = Context.ASC;

    UClass* AbilityClass = LoadClass<UGameplayAbility>(nullptr,
        TEXT("/Game/Game/AbilitySystem/Abilities/GA_BasicFire_Player.GA_BasicFire_Player_C"));

    if (!TestNotNull(TEXT("테스트용 GA 로드"), AbilityClass))
    {
        return false;
    }

    // 테스트용 임시 증강 테이블을 생성한다.
    Growth->AugmentTable = NewObject<UDataTable>(Growth);
    Growth->AugmentTable->RowStruct = FAugmentRow::StaticStruct();

    const FName Id(TEXT("TestPassiveAbility"));
    const FName IdB(TEXT("TestPassiveB"));
    const FName IdC(TEXT("TestPassiveC"));

    FAugmentRow Row = AugmentTest::MakeValidationRow();
    Row.AbilityClass = AbilityClass;
    Row.MaxRank = 5;

    Growth->AugmentTable->AddRow(Id, Row);

    // 최초 지급된 핸들이 강화 이후에도 유지되는지 확인한다.
    FGameplayAbilitySpecHandle FirstHandle;

    // 최초 획득부터 최대 강화 단계까지 반복한다.
    for (int32 Rank = 1; Rank <= Row.MaxRank; ++Rank)
    {
        // 새로운 레벨업 선택 상황을 재현한다.
        Growth->PendingChoices = 1;
        Growth->CurrentOffers = { Id, IdB, IdC };

        if (!TestTrue(FString::Printf(TEXT("%d단계 증강 선택 성공"), Rank),Growth->TrySelectAugment(Id)))
        {
            return false;
        }

        const FGameplayAbilitySpecHandle* Handle = Growth->PassiveAbilities.Find(Id);

        if (!TestNotNull(TEXT("지급 핸들 조회"), Handle))
        {
            return false;
        }

        if (Rank == 1)
        {
            // 최초 지급 핸들을 복사하여 보관한다.
            FirstHandle = *Handle;
        }

        // 기존 Ability를 제거하고 재지급하는 상황을 검출한다.
        TestTrue(TEXT("최초 Ability 핸들 유지"),*Handle == FirstHandle);

        // 기존 핸들로 실제 Ability 정보를 다시 조회한다.
        const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(FirstHandle);

        if (!TestNotNull(TEXT("기존 Ability 유지"), Spec))
        {
            return false;
        }

        // GAS의 Ability Level과 성장 시스템의 강화 단계가
        // 동일하게 증가하는지 확인한다.
        TestEqual(TEXT("Ability Level 갱신"),Spec->Level, Rank);

        TestEqual(TEXT("증강 강화 단계 갱신"),Growth->GetAugmentRank(Id), Rank);

        // 같은 Ability가 여러 개 지급되는 상황을 방지한다.
        TestEqual(TEXT("Ability 중복 지급 방지"),ASC->GetActivatableAbilities().Num(), 1);

        TestEqual(TEXT("저장된 핸들 개수 유지"),Growth->PassiveAbilities.Num(), 1);

        TestEqual(TEXT("선택권 정상 차감"),Growth->GetPendingChoices(), 0);

        TestEqual(TEXT("후보 정상 초기화"),Growth->CurrentOffers.Num(), 0);
    }

    // 최대 강화 단계에 도달한 증강의 추가 선택을 시도한다.
    Growth->PendingChoices = 1;
    Growth->CurrentOffers = { Id, IdB, IdC };

    TestFalse(TEXT("최대 강화 단계 초과 차단"),Growth->TrySelectAugment(Id));

    // 선택 실패 시 기존 상태가 그대로 유지되어야 한다.
    TestEqual(TEXT("최대 강화 단계 유지"),Growth->GetAugmentRank(Id), Row.MaxRank);

    TestEqual(TEXT("실패 시 선택권 보존"),Growth->GetPendingChoices(), 1);

    TestEqual(TEXT("실패 시 후보 보존"),Growth->CurrentOffers.Num(), 3);

    TestEqual(TEXT("실패 시 Ability 추가 지급 방지"),ASC->GetActivatableAbilities().Num(), 1);

    // 최대 단계 초과 시에도 기존 GA가 유지되는지 확인한다.
    const FGameplayAbilitySpec* FinalSpec = ASC->FindAbilitySpecFromHandle(FirstHandle);

    if (!TestNotNull(TEXT("최종 Ability 유지"), FinalSpec))
    {
        return false;
    }

    TestEqual(TEXT("최종 Ability Level 유지"),FinalSpec->Level, Row.MaxRank);

    AddInfo(FString::Printf(TEXT("[PassiveAbilityUpgrade] Rank=%d | Abilities=%d | Pending=%d"),
        Growth->GetAugmentRank(Id),ASC->GetActivatableAbilities().Num(),Growth->GetPendingChoices()));

    return !HasAnyErrors();
}

/**
 * 성장 시스템 외부에서 지급한 GameplayAbility와
 * 동일한 클래스를 사용하는 패시브 증강의 선택을 차단한다.
 *
 * 기존 Ability의 강화 단계 및 지급 출처가
 * 변경되지 않는지도 함께 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentExternalAbilityTest,"ProjectYakuza.Growth.Augment.ExternalAbility",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentExternalAbilityTest::RunTest(const FString& Parameters)
{
    AugmentTest::FPassiveTestContext Context;

    // 테스트 도중 실패하더라도 생성한 월드를 정리한다.
    ON_SCOPE_EXIT
    {
        Context.Cleanup();
    };

    if (!TestTrue(TEXT("테스트 환경 생성"), Context.Initialize()))
    {
        return false;
    }

    UGrowthComponent* Growth = Context.Growth;
    UAbilitySystemComponent* ASC = Context.ASC;

    // 기존 프로젝트의 구체 GameplayAbility를 재사용한다.
    UClass* AbilityClass = LoadClass<UGameplayAbility>(nullptr,
        TEXT("/Game/Game/AbilitySystem/Abilities/GA_BasicFire_Player.GA_BasicFire_Player_C"));

    if (!TestNotNull(TEXT("테스트용 GA 로드"), AbilityClass))
    {
        return false;
    }

    // 성장 시스템 외부에서 Ability를 지급한 상황을 재현한다.
    // 기존 BaseCharacter의 기본 Ability 지급 방식과 동일하게
    // Actor를 지급 출처로 지정한다.
    const int32 ExternalLevel = 3;

    const FGameplayAbilitySpec ExternalSpec(AbilityClass,ExternalLevel,INDEX_NONE,Context.Owner);

    const FGameplayAbilitySpecHandle ExternalHandle = ASC->GiveAbility(ExternalSpec);

    if (!TestTrue(TEXT("외부 Ability 지급 성공"),ExternalHandle.IsValid()))
    {
        return false;
    }

    // 임시 증강 테이블을 생성한다.
    Growth->AugmentTable = NewObject<UDataTable>(Growth);
    Growth->AugmentTable->RowStruct = FAugmentRow::StaticStruct();

    const FName Id(TEXT("TestExternalAbility"));
    const FName IdB(TEXT("TestPassiveB"));
    const FName IdC(TEXT("TestPassiveC"));

    // 외부에서 지급한 Ability와 동일한 클래스를 지정한다.
    FAugmentRow Row = AugmentTest::MakeValidationRow();
    Row.AbilityClass = AbilityClass;

    Growth->AugmentTable->AddRow(Id, Row);

    Growth->PendingChoices = 1;
    Growth->CurrentOffers = { Id, IdB, IdC };

    // 선택 실패 이후 후보의 내용과 순서까지 비교하기 위해 저장한다.
    const TArray<FName> OriginalOffers = Growth->CurrentOffers;

    // 중복 지급 방어 로직에서 발생하는 경고를 1회 예상한다.
    AddExpectedMessagePlain(TEXT("[Growth] Passive ability already granted: TestExternalAbility"),
        ELogVerbosity::Warning,EAutomationExpectedMessageFlags::Contains,1);

    // 이미 외부에서 지급된 Ability이므로 선택에 실패해야 한다.
    TestFalse(TEXT("외부 Ability 중복 지급 차단"),Growth->TrySelectAugment(Id));

    // 기존 외부 Ability가 제거되지 않았는지 확인한다.
    const FGameplayAbilitySpec* ExistingSpec = ASC->FindAbilitySpecFromHandle(ExternalHandle);

    if (!TestNotNull(TEXT("기존 외부 Ability 유지"),ExistingSpec))
    {
        return false;
    }

    // 성장 시스템이 외부 Ability를 임의로 강화하지 않아야 한다.
    TestEqual(TEXT("외부 Ability Level 유지"),ExistingSpec->Level,ExternalLevel);

    TestTrue(TEXT("외부 Ability 지급 출처 유지"),ExistingSpec->SourceObject.Get() == Context.Owner);

    TestEqual(TEXT("외부 Ability 중복 생성 방지"),ASC->GetActivatableAbilities().Num(),1);

    // 성장 시스템에는 획득 기록이 남지 않아야 한다.
    TestEqual(TEXT("증강 강화 단계 미등록"),Growth->GetAugmentRank(Id),0);

    TestEqual(TEXT("외부 Ability 핸들 등록 방지"),Growth->PassiveAbilities.Num(),0);

    // 지급 실패로 인한 선택권 손실을 방지한다.
    TestEqual(TEXT("선택권 보존"),Growth->GetPendingChoices(),1);

    TestTrue(TEXT("기존 후보 및 순서 보존"),Growth->CurrentOffers == OriginalOffers);

    AddInfo(FString::Printf(TEXT("[ExternalAbility] Level=%d | Abilities=%d | Pending=%d"),ExistingSpec->Level,
        ASC->GetActivatableAbilities().Num(),Growth->GetPendingChoices()));

    return !HasAnyErrors();
}

/**
 * 성장 시스템에서 지급한 GameplayAbility가 외부에서 제거된 경우
 * 오래된 핸들을 정리하고 새로운 Ability를 지급하는지 검증한다.
 *
 * 기존 증강 강화 단계가 유지되어야 한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAugmentStaleAbilityHandleTest,"ProjectYakuza.Growth.Augment.StaleAbilityHandle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAugmentStaleAbilityHandleTest::RunTest(
    const FString& Parameters)
{
    AugmentTest::FPassiveTestContext Context;

    ON_SCOPE_EXIT
    {
        Context.Cleanup();
    };

    if (!TestTrue(TEXT("테스트 환경 생성"), Context.Initialize()))
    {
        return false;
    }

    UGrowthComponent* Growth = Context.Growth;
    UAbilitySystemComponent* ASC = Context.ASC;

    UClass* AbilityClass = LoadClass<UGameplayAbility>(
        nullptr,
        TEXT("/Game/Game/AbilitySystem/Abilities/GA_BasicFire_Player.GA_BasicFire_Player_C"));

    if (!TestNotNull(TEXT("테스트용 GA 로드"), AbilityClass))
    {
        return false;
    }

    // 실제 에셋에 영향을 주지 않는 임시 증강 테이블을 생성한다.
    Growth->AugmentTable = NewObject<UDataTable>(Growth);
    Growth->AugmentTable->RowStruct = FAugmentRow::StaticStruct();

    const FName Id(TEXT("TestStaleAbility"));
    const FName IdB(TEXT("TestPassiveB"));
    const FName IdC(TEXT("TestPassiveC"));

    FAugmentRow Row = AugmentTest::MakeValidationRow();
    Row.AbilityClass = AbilityClass;
    Row.MaxRank = 5;

    Growth->AugmentTable->AddRow(Id, Row);

    // 1. 조건부 패시브 증강을 최초 획득한다.
    Growth->PendingChoices = 1;
    Growth->CurrentOffers = { Id, IdB, IdC };

    if (!TestTrue(TEXT("패시브 최초 획득"),Growth->TrySelectAugment(Id)))
    {
        return false;
    }

    const FGameplayAbilitySpecHandle* FoundHandle = Growth->PassiveAbilities.Find(Id);

    if (!TestNotNull(TEXT("최초 지급 핸들 조회"),FoundHandle))
    {
        return false;
    }

    // 이후 TMap의 항목이 제거될 수 있으므로
    // 포인터 대신 핸들 값을 복사하여 보관한다.
    const FGameplayAbilitySpecHandle OldHandle = *FoundHandle;

    if (!TestNotNull(TEXT("최초 Ability 지급 확인"),ASC->FindAbilitySpecFromHandle(OldHandle)))
    {
        return false;
    }

    TestEqual(TEXT("최초 증강 단계"),Growth->GetAugmentRank(Id),1);

    // 2. 외부 시스템에서 Ability를 제거한 상황을 재현한다.
    // 성장 컴포넌트의 기존 핸들은 의도적으로 유지한다.
    ASC->ClearAbility(OldHandle);

    if (!TestNull(TEXT("외부 Ability 제거 성공"),ASC->FindAbilitySpecFromHandle(OldHandle)))
    {
        return false;
    }

    TestEqual(TEXT("외부 제거 이후 ASC Ability 개수"),ASC->GetActivatableAbilities().Num(),0);

    // 오래된 핸들이 성장 컴포넌트에 남은 상태인지 확인한다.
    TestTrue(TEXT("오래된 핸들 보관 상태 재현"),Growth->PassiveAbilities.FindRef(Id) == OldHandle);

    TestEqual(TEXT("외부 제거 이후 증강 단계 유지"),Growth->GetAugmentRank(Id),1);

    // 3. 동일 증강을 다시 획득한다.
    Growth->PendingChoices = 1;
    Growth->CurrentOffers = { Id, IdB, IdC };

    if (!TestTrue(TEXT("오래된 핸들 복구 및 재획득"),Growth->TrySelectAugment(Id)))
    {
        return false;
    }

    // 4. 새롭게 발급된 Ability 핸들을 조회한다.
    const FGameplayAbilitySpecHandle* NewHandle = Growth->PassiveAbilities.Find(Id);

    if (!TestNotNull(TEXT("새로운 Ability 핸들 저장"),NewHandle))
    {
        return false;
    }

    TestTrue(TEXT("새로운 핸들 유효성"),NewHandle->IsValid());

    TestTrue(TEXT("기존 핸들과 새로운 핸들 구분"),*NewHandle != OldHandle);

    TestNull(TEXT("제거된 기존 Ability 미복구"),ASC->FindAbilitySpecFromHandle(OldHandle));

    // 5. 새 Ability가 이전 증강 단계를 이어받았는지 검증한다.
    const FGameplayAbilitySpec* NewSpec = ASC->FindAbilitySpecFromHandle(*NewHandle);

    if (!TestNotNull(TEXT("새로운 Ability 지급 확인"),NewSpec))
    {
        return false;
    }

    TestTrue(TEXT("복구된 Ability 클래스 일치"),IsValid(NewSpec->Ability) && NewSpec->Ability->GetClass() == AbilityClass);

    TestEqual(TEXT("복구된 Ability Level"),NewSpec->Level,2);

    TestTrue(TEXT("복구된 Ability 지급 출처"),NewSpec->SourceObject.Get() == Growth);

    TestEqual(TEXT("복구 이후 증강 강화 단계"),Growth->GetAugmentRank(Id),2);

    TestEqual(TEXT("복구 이후 Ability 중복 지급 방지"),ASC->GetActivatableAbilities().Num(),1);

    TestEqual(TEXT("오래된 핸들 정리"),Growth->PassiveAbilities.Num(),1);

    TestEqual(TEXT("복구 이후 선택권 차감"),Growth->GetPendingChoices(),0);

    TestEqual(TEXT("복구 이후 후보 초기화"),Growth->CurrentOffers.Num(),0);

    AddInfo(FString::Printf(TEXT("[StaleAbilityHandle] Rank=%d | Abilities=%d | Pending=%d"),
        Growth->GetAugmentRank(Id),ASC->GetActivatableAbilities().Num(),Growth->GetPendingChoices()));

    return !HasAnyErrors();
}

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
 * 무기 개조 증강의 재계산 및 캐싱 검증을 위한 공통 테스트 환경.
 *
 * 기존 패시브 테스트 환경의 World, Actor, ASC 및
 * GrowthComponent 생성 로직을 재사용한다.
 */
struct FWeaponModTestContext : public AugmentTest::FPassiveTestContext
{
	// 테스트 전용 무기 개조 테이블을 GC로부터 보호한다.
	TStrongObjectPtr<UDataTable> WeaponTable;

	// 각 테스트에서 공통으로 사용하는 증강 ID.
	const FName MultiId = FName(TEXT("TestMultiShot"));
	const FName PierceId = FName(TEXT("TestPiercing"));
	const FName NormalId = FName(TEXT("TestNormal"));
	const FName InvalidId = FName(TEXT("TestInvalidWeapon"));

	/**
	 * 기존 패시브 테스트 환경과 임시 데이터테이블을 생성한다.
	 */
	bool InitializeWeaponTest()
	{
		// 기존 테스트 World 및 GAS 구성 로직을 재사용한다.
		if (!AugmentTest::FPassiveTestContext::Initialize())
		{
			return false;
		}

		// 기존 무기 개조 유효성 검사에서 사용한 테이블을 재사용한다.
		WeaponTable.Reset(AugmentTest::MakeWeaponModTable());

		if (!WeaponTable.Get())
		{
			return false;
		}

		// 증강 정의를 저장할 테스트 전용 데이터테이블을 생성한다.
		Growth->AugmentTable = NewObject<UDataTable>(Growth);

		if (!IsValid(Growth->AugmentTable))
		{
			return false;
		}

		Growth->AugmentTable->RowStruct = FAugmentRow::StaticStruct();

		// 추가 탄환 2발을 제공하는 기존 무기 개조 행을 연결한다.
		AddWeaponAugment(MultiId, FName(TEXT("ParallelBarrels")));

		// 복수 증강 결합을 검증하기 위한 관통 증강을 추가한다.
		{
			FWeaponModRow Row;

			Row.PierceCount.Value = 2.0f;
			Row.DamageMultiplier.Value = 1.5f;

			WeaponTable->AddRow(FName(TEXT("Piercing")), Row);

			AddWeaponAugment(PierceId, FName(TEXT("Piercing")));
		}

		// 무기 개조가 없는 보유 증강을 구성한다.
		// 재계산 과정에서 제외되는지 확인하기 위한 데이터이다.
		{
			FAugmentRow Row = AugmentTest::MakeValidationRow();

			Growth->AugmentTable->AddRow(NormalId, Row);
		}

		// 기존 테스트 테이블에 정의된 음수 탄환 데이터를 연결한다.
		AddWeaponAugment(InvalidId, FName(TEXT("InvalidProjectiles")));

		return true;
	}

	/**
	 * 테스트용 패시브 증강과 무기 개조 행을 연결한다.
	 */
	void AddWeaponAugment(FName AugmentId, FName WeaponRowName)
	{
		FAugmentRow Row = AugmentTest::MakeValidationRow();

		Row.WeaponMod.DataTable = WeaponTable.Get();
		Row.WeaponMod.RowName = WeaponRowName;

		Growth->AugmentTable->AddRow(AugmentId, Row);
	}

	/**
	 * 실제 증강 선택에 필요한 선택권과 후보 3개를 준비한다.
	 */
	void PrepareSelection(FName SelectedId)
	{
		Growth->PendingChoices = 1;

		Growth->CurrentOffers = { SelectedId, FName(TEXT("TestOtherB")), FName(TEXT("TestOtherC")) };
	}

	/**
	 * 실제 재계산 함수를 호출한다.
	 */
	bool Build(const TMap<FName, int32>& Ranks, FWeaponMods& OutMods) const
	{
		return Growth->TryBuildWeaponMods(Ranks, OutMods);
	}

	/**
	 * 현재 선택 후보를 반환한다.
	 * 선택 실패 시 후보가 유지되는지 검증할 때 사용한다.
	 */
	const TArray<FName>& GetOffers() const
	{
		return Growth->CurrentOffers;
	}

	/**
	 * 테스트 대상 증강의 정의를 조회한다.
	 * 테스트 전용 데이터테이블에서만 사용한다.
	 */
	FAugmentRow* FindAugment(FName AugmentId) const
	{
		return Growth->AugmentTable->FindRow<FAugmentRow>(AugmentId, TEXT("FWeaponModTestContext::FindAugment"), false);
	}

	/**
	 * 무기 개조 계산 실패 시 기본 공격으로 복귀하는지 검증하기 위해
	 * 테스트 전용 무기 개조 캐시를 직접 설정한다.
	 *
	 * 정상적인 증강 선택 과정에서는 잘못된 데이터가 차단되므로
	 * 방어 코드 검증에 한해 비정상 상태를 구성한다.
	 */
	void SetWeaponModsForTest(const FWeaponMods& Mods)
	{
		Growth->CachedWeaponMods = Mods;
	}
};

namespace BasicFireTest
{
	/**
	 * 실제 ProjectileSubsystem의 투사체 생성 조건을 만족하는
	 * 테스트용 기본 발사 데이터를 생성한다.
	 *
	 * 테스트 World에 생성된 Actor를 발사 주체로 사용한다.
	 */
	static FProjectileSpawnParams MakeParams(AActor* SourceActor)
	{
		FProjectileSpawnParams Params;

		// 실제 테스트 World에 소속된 발사 주체를 지정한다.
		Params.SourceActor = SourceActor;

		// 타기팅 과정과 분리하여 발사 처리만 검증한다.
		Params.Position = FVector(0.0, 0.0, 100.0);
		Params.Direction = FVector::ForwardVector;

		// 기본 공격의 C++ 기본 수치를 기준으로 설정한다.
		Params.Speed = 1800.0f;
		Params.LifeTime = 2.0f;
		Params.CollisionRadius = 8.0f;
		Params.Damage = 20.0f;

		// 투사체 생성에 필요한 GameplayEffect 클래스 참조를 제공한다.
		// 이번 테스트에서는 실제 명중 및 피해 적용까지 수행하지 않는다.
		Params.DamageEffectClass = UGameplayEffect::StaticClass();

		return Params;
	}

	/**
	 * 실제 발사 함수를 실행하고 활성 투사체 수의 증가량을 검증한다.
	 *
	 * 테스트 도중 World Tick을 진행하지 않으므로
	 * 생성된 투사체가 이동 또는 소멸하기 전 상태를 확인할 수 있다.
	 */
	template <typename TFireFunction>
	static bool VerifyShot(FAutomationTestBase& Test, const FString& Label, UProjectileSubsystem* Subsystem,
		const FProjectileSpawnParams& Params, int32 ExpectedCount, TFireFunction FireFunction)
	{
		if (!Test.TestNotNull(Label + TEXT(" - 투사체 서브시스템 확인"), Subsystem))
		{
			return false;
		}

		// 이번 공격 이전에 존재하던 투사체 수를 기록한다.
		const int32 Before = Subsystem->GetActiveProjectileCount();

		// 실제 기본 공격의 무기 개조 적용 및 발사 함수를 실행한다.
		const bool bFired = FireFunction(Subsystem, Params);

		// 이전 공격에서 생성된 투사체를 제외하고
		// 현재 공격에서 새로 생성된 투사체 수만 계산한다.
		const int32 After = Subsystem->GetActiveProjectileCount();
		const int32 SpawnedCount = After - Before;

		bool bPassed = true;

		bPassed &= Test.TestTrue(Label + TEXT(" - 발사 성공"), bFired);

		bPassed &= Test.TestEqual(Label + TEXT(" - 실제 생성 탄환 수"), SpawnedCount, ExpectedCount);

		Test.AddInfo(FString::Printf(TEXT("[BasicFire] %s | Expected=%d | Spawned=%d | Passed=%s"),
			*Label,ExpectedCount,SpawnedCount,bPassed ? TEXT("True") : TEXT("False")));

		return bPassed;
	}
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

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireDefaultTest, "ProjectYakuza.Growth.BasicFire.Default",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireDefaultTest::RunTest(const FString& Parameters)
{
	FWeaponModTestContext Context;

	// 테스트 성공 여부와 관계없이 임시 World를 정리한다.
	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("기본 공격 테스트 환경 생성"),
		Context.InitializeWeaponTest()))
	{
		return false;
	}

	UProjectileSubsystem* Subsystem = Context.World->GetSubsystem<UProjectileSubsystem>();

	if (!TestNotNull(TEXT("투사체 서브시스템 생성"), Subsystem))
	{
		return false;
	}

	bool bPassed = true;

	// 1. 성장 컴포넌트가 없는 기존 Actor를 생성한다.
	AActor* PlainActor = Context.World->SpawnActor<AActor>();

	if (!TestNotNull(TEXT("일반 Actor 생성"), PlainActor))
	{
		return false;
	}

	const FProjectileSpawnParams PlainParams = BasicFireTest::MakeParams(PlainActor);

	// 성장 시스템이 없는 경우에도 기존 기본 공격을 유지해야 한다.
	bPassed &= BasicFireTest::VerifyShot(*this, TEXT("NoGrowth"), Subsystem, PlainParams, 1, &UGA_BasicFire::FireWithWeaponMods);

	// 2. 성장 컴포넌트는 존재하지만 무기 개조는 없는 상태이다.
	const FProjectileSpawnParams GrowthParams = BasicFireTest::MakeParams(Context.Owner);

	bPassed &= TestEqual(TEXT("초기 추가 탄환 수"), Context.Growth->GetWeaponMods().ExtraProjectiles, 0);

	bPassed &= BasicFireTest::VerifyShot(*this, TEXT("NoWeaponMods"), Subsystem,
		GrowthParams, 1, &UGA_BasicFire::FireWithWeaponMods);

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireMultiShotTest, "ProjectYakuza.Growth.BasicFire.MultiShot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireMultiShotTest::RunTest(const FString& Parameters)
{
	FWeaponModTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("다중 발사 테스트 환경 생성"), Context.InitializeWeaponTest()))
	{
		return false;
	}

	UProjectileSubsystem* Subsystem = Context.World->GetSubsystem<UProjectileSubsystem>();

	if (!TestNotNull(TEXT("투사체 서브시스템 생성"), Subsystem))
	{
		return false;
	}

	// 기존 임시 무기 개조 테이블의 다중 발사 증강을 선택한다.
	Context.PrepareSelection(Context.MultiId);

	if (!TestTrue(TEXT("다중 발사 증강 선택 성공"), Context.Growth->TrySelectAugment(Context.MultiId)))
	{
		return false;
	}

	// 실제 증강 선택 과정에서 무기 개조 캐시가 갱신되었는지 확인한다.
	if (!TestEqual(TEXT("추가 탄환 캐시 갱신"), Context.Growth->GetWeaponMods().ExtraProjectiles, 2))
	{
		return false;
	}

	const FProjectileSpawnParams Params = BasicFireTest::MakeParams(Context.Owner);

	// 기본 탄환 1발과 추가 탄환 2발이 실제로 생성되어야 한다.
	return BasicFireTest::VerifyShot(*this, TEXT("MultiShot"), Subsystem, Params, 3, &UGA_BasicFire::FireWithWeaponMods);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireUpgradeTest, "ProjectYakuza.Growth.BasicFire.Upgrade",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireUpgradeTest::RunTest(const FString& Parameters)
{
	FWeaponModTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("다중 발사 강화 테스트 환경 생성"), Context.InitializeWeaponTest()))
	{
		return false;
	}

	UProjectileSubsystem* Subsystem = Context.World->GetSubsystem<UProjectileSubsystem>();

	if (!TestNotNull(TEXT("투사체 서브시스템 생성"), Subsystem))
	{
		return false;
	}

	// 강화 단계별 추가 탄환 수를 제공하는 임시 커브를 생성한다.
	// 실제 프로젝트 CurveTable 에셋은 변경하지 않는다.
	TStrongObjectPtr<UCurveTable> CurveTable(NewObject<UCurveTable>());

	if (!TestNotNull(TEXT("강화 단계 커브 생성"), CurveTable.Get()))
	{
		return false;
	}

	const FName CurveName(TEXT("TestFireProjectiles"));

	FRichCurve& Curve = CurveTable->AddRichCurve(CurveName);

	Curve.AddKey(1.0f, 2.0f);
	Curve.AddKey(2.0f, 4.0f);
	Curve.AddKey(3.0f, 6.0f);

	// 강화 단계별 탄환 수와 확산각을 가진 무기 개조 데이터를 구성한다.
	FWeaponModRow WeaponRow;

	WeaponRow.ExtraProjectiles.Value = 1.0f;
	WeaponRow.ExtraProjectiles.Curve.CurveTable = CurveTable.Get();
	WeaponRow.ExtraProjectiles.Curve.RowName = CurveName;

	// 실제 확산 방향 계산 경로도 실행되도록 설정한다.
	WeaponRow.SpreadAngle.Value = 60.0f;

	const FName WeaponName(TEXT("TestFireBarrels"));
	const FName AugmentId(TEXT("TestFireUpgrade"));

	Context.WeaponTable->AddRow(WeaponName, WeaponRow);

	Context.AddWeaponAugment(AugmentId, WeaponName);

	const FProjectileSpawnParams Params = BasicFireTest::MakeParams(Context.Owner);

	bool bPassed = true;

	// 동일 증강을 연속으로 획득하여 단계별 발사 수를 검증한다.
	for (int32 Rank = 1; Rank <= 3; ++Rank)
	{
		Context.PrepareSelection(AugmentId);

		if (!TestTrue(FString::Printf(TEXT("%d단계 증강 선택 성공"), Rank), Context.Growth->TrySelectAugment(AugmentId)))
		{
			return false;
		}

		const FWeaponMods Mods = Context.Growth->GetWeaponMods();

		// 동일 증강의 이전 단계 수치가 중복 합산되지 않아야 한다.
		bPassed &= TestEqual(FString::Printf(TEXT("%d단계 보유 상태"), Rank), Context.Growth->GetAugmentRank(AugmentId), Rank);

		bPassed &= TestEqual(FString::Printf(TEXT("%d단계 추가 탄환 수"), Rank), Mods.ExtraProjectiles, Rank * 2);

		// 기본 탄환 1발을 포함한 최종 발사 수를 계산한다.
		const int32 ExpectedCount = 1 + Rank * 2;

		bPassed &= BasicFireTest::VerifyShot(*this, FString::Printf(TEXT("UpgradeRank%d"), Rank), Subsystem,
			Params, ExpectedCount, &UGA_BasicFire::FireWithWeaponMods);
	}

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireFallbackTest, "ProjectYakuza.Growth.BasicFire.Fallback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireFallbackTest::RunTest(const FString& Parameters)
{
	FWeaponModTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("기본 공격 복귀 테스트 환경 생성"), Context.InitializeWeaponTest()))
	{
		return false;
	}

	UProjectileSubsystem* Subsystem = Context.World->GetSubsystem<UProjectileSubsystem>();

	if (!TestNotNull(TEXT("투사체 서브시스템 생성"), Subsystem))
	{
		return false;
	}

	const FProjectileSpawnParams Params = BasicFireTest::MakeParams(Context.Owner);

	bool bPassed = true;

	// 테스트 전용 캐시에 비정상 데이터를 설정하고
	// 기본 탄환 1발로 복귀하는지 공통으로 확인한다.
	const auto VerifyFallback = [this, &Context, &Params, Subsystem, &bPassed]
		(const FString& Label, const FWeaponMods& InvalidMods)
	{
		Context.SetWeaponModsForTest(InvalidMods);

		bPassed &= BasicFireTest::VerifyShot(*this, Label, Subsystem, Params, 1, &UGA_BasicFire::FireWithWeaponMods);
	};

	// 1. 투사체 수치 계산에 실패하는 경우.
	{
		FWeaponMods Mods;
		Mods.ExtraProjectiles = 2;
		Mods.DamageMultiplier = 0.0f;

		VerifyFallback(TEXT("InvalidDamage"), Mods);
	}

	// 2. 추가 탄환 수가 음수인 경우.
	{
		FWeaponMods Mods;
		Mods.ExtraProjectiles = -1;

		VerifyFallback(TEXT("NegativeProjectiles"), Mods);
	}

	// 3. 최대 허용 발사 수를 초과하는 경우.
	{
		FWeaponMods Mods;
		Mods.ExtraProjectiles = 64;

		VerifyFallback(TEXT("ProjectileOverflow"), Mods);
	}

	// 4. 발사 방향 계산에 실패하는 경우.
	{
		FWeaponMods Mods;
		Mods.ExtraProjectiles = 2;
		Mods.SpreadAngle = 361.0f;

		VerifyFallback(TEXT("InvalidSpread"), Mods);
	}

	// 정상적인 무기 개조 상태로 복구한다.
	Context.SetWeaponModsForTest(FWeaponMods{});

	// 5. 발사 주체가 존재하지 않으면 발사를 차단해야 한다.
	const int32 Before = Subsystem->GetActiveProjectileCount();

	FProjectileSpawnParams InvalidParams = Params;
	InvalidParams.SourceActor = nullptr;

	bPassed &= TestFalse(TEXT("발사 주체 누락 시 발사 차단"), UGA_BasicFire::FireWithWeaponMods(Subsystem, InvalidParams));

	// 6. 투사체 서브시스템이 존재하지 않으면 발사를 차단한다.
	bPassed &= TestFalse(TEXT("서브시스템 누락 시 발사 차단"), UGA_BasicFire::FireWithWeaponMods(nullptr, Params));

	// 발사 실패 시 잘못된 투사체가 추가되지 않아야 한다.
	bPassed &= TestEqual(TEXT("발사 실패 시 투사체 수 유지"), Subsystem->GetActiveProjectileCount(), Before);

	AddInfo(FString::Printf(TEXT("[BasicFireFallback] FallbackCases=4 | RejectedCases=2 | Passed=%s"),
		bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

#endif // WITH_EDITOR

#endif // WITH_DEV_AUTOMATION_TESTS