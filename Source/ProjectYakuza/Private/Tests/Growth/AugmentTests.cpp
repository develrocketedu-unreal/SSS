#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Growth/GrowthComponent.h"
#include "Engine/DataTable.h"
#include "Engine/CurveTable.h"
#include "UObject/StrongObjectPtr.h"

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

#endif // WITH_DEV_AUTOMATION_TESTS