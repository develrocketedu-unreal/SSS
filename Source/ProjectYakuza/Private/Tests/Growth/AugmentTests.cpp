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

#endif // WITH_DEV_AUTOMATION_TESTS