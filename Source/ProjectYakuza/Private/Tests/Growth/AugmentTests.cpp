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
#include "GA_ActiveSkillTest.h"
#include "AbilitySystem/ProjectGameplayTags.h"
#include <limits>

// 실제 투사체 충돌 및 피해 적용 검증
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "Character/EnemyCharacter.h"

// Mass 일반 적 생성 및 체력 조회
#include "Combat/Enemy/EnemySpawner.h"
#include "Combat/Enemy/MassEnemySubsystem.h"
#include "Combat/Enemy/EnemySimulationFragment.h"
#include "Combat/Wave/StageWaveData.h"
#include "Engine/SkeletalMesh.h"
#include "NavMesh/RecastNavMesh.h"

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

/**
 * 액티브 스킬 발동 통합 검증.
 *
 * 기존 GAS 테스트 환경을 재사용하여 슬롯 조회부터
 * 실제 GameplayAbility 실행까지의 경로를 검증한다.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FAugmentActiveActivationTest,"ProjectYakuza.Growth.Augment.ActiveActivation",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

void FAugmentActiveActivationTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
    // 각 발동 조건을 독립적인 테스트로 등록한다.
    const TCHAR* Cases[] =
    {
        TEXT("Activate"),
        TEXT("Upgraded"),
        TEXT("Empty"),
        TEXT("InvalidIndex"),
        TEXT("MissingHandle"),
        TEXT("StaleHandle"),
        TEXT("RankMismatch"),
        TEXT("Dead"),
        TEXT("Stunned"),
        TEXT("Selecting"),

        // 액티브 스킬 공통 부모 클래스 및 조준 수치 연동 검증
        TEXT("AimEvaluate"),
        TEXT("AimUpgraded"),
        TEXT("AimNone"),
        TEXT("AimInvalidHandle"),
        TEXT("AimStaleHandle"),
        TEXT("AimForeignHandle"),
        TEXT("AimInvalidConfig")
    };

    for (const TCHAR* CaseName : Cases)
    {
        OutBeautifiedNames.Add(CaseName);
        OutTestCommands.Add(CaseName);
    }
}

bool FAugmentActiveActivationTest::RunTest(const FString& Parameters)
{
    // 기존 테스트 월드, Actor, ASC 및 성장 컴포넌트를 재사용한다.
    AugmentTest::FPassiveTestContext Context;

    // 테스트가 중간에 실패해도 생성된 월드는 반드시 정리한다.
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

    // QWER 슬롯이 정상적으로 초기화되었는지 확인한다.
    if (!TestEqual(TEXT("액티브 슬롯 개수"), Growth->ActiveSlots.Num(), 4))
    {
        return false;
    }

    // 1. 빈 슬롯에서는 어떠한 Ability도 발동하지 않아야 한다.
    if (Parameters == TEXT("Empty"))
    {
        for (int32 Index = 0; Index < Growth->ActiveSlots.Num(); ++Index)
        {
            TestFalse(TEXT("빈 슬롯 발동 차단"), Growth->TryActivateActiveSlot(Index));
        }

        TestEqual(TEXT("빈 슬롯 접근 시 GA 지급 방지"), ASC->GetActivatableAbilities().Num(), 0);

        return !HasAnyErrors();
    }

    // 2. 배열 범위를 벗어난 슬롯 접근을 차단한다.
    if (Parameters == TEXT("InvalidIndex"))
    {
        TestFalse(TEXT("음수 인덱스 발동 차단"), Growth->TryActivateActiveSlot(-1));

        TestFalse(TEXT("슬롯 범위 초과 발동 차단"), Growth->TryActivateActiveSlot(4));

        TestFalse(TEXT("매우 큰 인덱스 발동 차단"), Growth->TryActivateActiveSlot(MAX_int32));

        return !HasAnyErrors();
    }

    // 실제 게임의 DT_Augment에 영향을 주지 않도록
    // 테스트용 임시 데이터테이블을 생성한다.
    Growth->AugmentTable = NewObject<UDataTable>(Growth);
    Growth->AugmentTable->RowStruct = FAugmentRow::StaticStruct();

    const FName Id(TEXT("TestActiveActivation"));

    // 기존 데이터 검증용 Row 생성 함수를 재사용한다.
    FAugmentRow Row = AugmentTest::MakeValidationRow();

    Row.Kind = EAugmentKind::Active;
    Row.AbilityClass = UGA_ActiveSkillTest::StaticClass();
    Row.MaxRank = 3;

    Growth->AugmentTable->AddRow(Id, Row);

    // 실제 레벨업 이후 후보 3개가 제공된 상황을 재현한다.
    const auto PrepareSelection = [&]()
    {
        Growth->PendingChoices = 1;

        Growth->CurrentOffers =
        {
            Id,
            FName(TEXT("TestCandidateB")),
            FName(TEXT("TestCandidateC"))
        };
    };

    PrepareSelection();

    // 기존 액티브 증강 지급 경로를 그대로 사용한다.
    if (!TestTrue(TEXT("테스트 액티브 증강 획득"), Growth->TrySelectAugment(Id)))
    {
        return false;
    }

    // 무작위로 배정된 실제 슬롯을 조회한다.
    const int32 SlotIndex = Growth->FindActiveSlot(Id);

    if (!TestTrue(TEXT("유효한 액티브 슬롯 배정"), Growth->ActiveSlots.IsValidIndex(SlotIndex)))
    {
        return false;
    }

    // 성장 시스템에 저장된 실제 Ability 핸들을 조회한다.
    const FGameplayAbilitySpecHandle Handle = Growth->GrantedAbilities.FindRef(Id);

    if (!TestTrue(TEXT("유효한 Ability 핸들"), Handle.IsValid()))
    {
        return false;
    }

    // 실제 ASC에 등록된 AbilitySpec을 조회한다.
    FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handle);

    if (!TestNotNull(
        TEXT("등록된 AbilitySpec 확인"),
        Spec))
    {
        return false;
    }

    // InstancedPerActor로 생성된 실제 Ability 인스턴스를 조회한다.
    // 클래스 기본 객체(CDO)의 값을 검사하지 않도록 주의한다.
    UGA_ActiveSkillTest* TestAbility = Cast<UGA_ActiveSkillTest>(Spec->GetPrimaryInstance());

    if (!TestNotNull(TEXT("테스트 GA 인스턴스 확인"), TestAbility))
    {
        return false;
    }

    // GA 지급만으로 스킬이 자동 실행되지 않아야 한다.
    TestEqual(TEXT("발동 전 실행 횟수"), TestAbility->ActivationCount, 0);

    // 발동 전 성장 시스템 상태를 저장한다.
    const TArray<FName> OriginalSlots = Growth->ActiveSlots;

    const int32 OriginalSlotSeed = Growth->SlotRandom.GetCurrentSeed();

    const int32 OriginalAugmentSeed = Growth->AugmentRandom.GetCurrentSeed();

    // 공통 부모 클래스의 조준 수치 검증에 필요한
    // 임시 CurveTable과 설정을 준비한다.
    if (Parameters.StartsWith(TEXT("Aim")))
    {
        // 기존 테스트에서 초기화한 실제 ASC의 ActorInfo를 사용한다.
        const FGameplayAbilityActorInfo* ActorInfo = ASC->AbilityActorInfo.Get();

        if (!TestNotNull(TEXT("GAS ActorInfo 확인"), ActorInfo))
        {
            return false;
        }

        // 테스트 종료 시 자동으로 참조가 해제되는 임시 CurveTable
        TStrongObjectPtr<UCurveTable> AimTable(NewObject<UCurveTable>());

        if (!TestNotNull(TEXT("조준 CurveTable 생성"), AimTable.Get()))
        {
            return false;
        }

        const FName RangeName(TEXT("TestActiveRange"));
        const FName AngleName(TEXT("TestActiveAngle"));

        // 강화 단계별 최대 사거리
        {
            FRichCurve& Curve = AimTable->AddRichCurve(RangeName);

            Curve.AddKey(1.0f, 800.0f);
            Curve.AddKey(2.0f, 900.0f);
            Curve.AddKey(3.0f, 1000.0f);
        }

        // 강화 단계별 전체 확산각
        {
            FRichCurve& Curve = AimTable->AddRichCurve(AngleName);

            Curve.AddKey(1.0f, 40.0f);
            Curve.AddKey(2.0f, 50.0f);
            Curve.AddKey(3.0f, 60.0f);
        }

        FSkillAimConfig Config;

        Config.Shape = ESkillAimShape::Cone;
        Config.Origin = ESkillAimOrigin::Caster;

        Config.Range = FScalableFloat(1.0f);
        Config.Range.Curve.CurveTable = AimTable.Get();
        Config.Range.Curve.RowName = RangeName;

        Config.Angle = FScalableFloat(1.0f);
        Config.Angle.Curve.CurveTable = AimTable.Get();
        Config.Angle.Curve.RowName = AngleName;

        // ASC에서 지급한 실제 Ability 인스턴스에만 설정한다.
        TestAbility->SetTestAimConfig(Config);

        FSkillAimValues Result;

        // 실패 시 기존 출력값 보존 여부를 검사하기 위한 초기값
        Result.Range = 1234.0f;
        Result.Angle = 77.0f;

        // 최초 획득한 액티브 스킬의 1단계 조준 수치 검증
        if (Parameters == TEXT("AimEvaluate"))
        {
            TestTrue(TEXT("조준 사용 여부"), TestAbility->TestUsesAim());

            if (!TestTrue(TEXT("1단계 조준 수치 평가"), TestAbility->EvaluateTestAim(Handle, ActorInfo, Result)))
            {
                return false;
            }

            TestEqual(TEXT("1단계 사거리"), Result.Range, 800.0f);

            TestEqual(TEXT("1단계 확산각"), Result.Angle, 40.0f);

            TestTrue(TEXT("부채꼴 형태 유지"), Result.Shape == ESkillAimShape::Cone);

            TestTrue(TEXT("시전자 기준 유지"), Result.Origin == ESkillAimOrigin::Caster);

            AddInfo(FString::Printf(TEXT("[ActiveAim] Rank=1 | Range=%.1f | Angle=%.1f"),
                Result.Range, Result.Angle));

            return !HasAnyErrors();
        }

        // 실제 증강 중복 선택을 통한 조준 수치 갱신 검증
        if (Parameters == TEXT("AimUpgraded"))
        {
            const float ExpectedRanges[] = {800.0f, 900.0f, 1000.0f};

            const float ExpectedAngles[] = {40.0f, 50.0f, 60.0f};

            for (int32 Rank = 1; Rank <= 3; ++Rank)
            {
                // 최초 1단계는 기존 테스트 준비 과정에서 지급되었다.
                if (Rank > 1)
                {
                    PrepareSelection();

                    if (!TestTrue(TEXT("액티브 증강 중복 강화"), Growth->TrySelectAugment(Id)))
                    {
                        return false;
                    }
                }

                // 강화 이후 기존 핸들이 유지되는지 확인한다.
                TestTrue(TEXT("기존 Ability 핸들 유지"), Growth->GrantedAbilities.FindRef(Id) == Handle);

                // 강화 과정에서 Spec 배열이 변경될 수 있으므로 다시 조회한다.
                const FGameplayAbilitySpec* CurrentSpec = ASC->FindAbilitySpecFromHandle(Handle);

                if (!TestNotNull(TEXT("강화 이후 AbilitySpec 확인"), CurrentSpec))
                {
                    return false;
                }

                TestEqual(TEXT("AbilitySpec 강화 단계"), CurrentSpec->Level, Rank);

                if (!TestTrue(TEXT("기존 GA 인스턴스 유지"), CurrentSpec->GetPrimaryInstance() == TestAbility))
                {
                    return false;
                }

                // 변경된 Spec Level을 이용하여 조준 수치를 다시 평가한다.
                if (!TestTrue(TEXT("강화 단계별 조준 평가"), TestAbility->EvaluateTestAim(Handle, ActorInfo, Result)))
                {
                    return false;
                }

                TestEqual(TEXT("강화 단계별 사거리"), Result.Range, ExpectedRanges[Rank - 1]);

                TestEqual(TEXT("강화 단계별 확산각"), Result.Angle, ExpectedAngles[Rank - 1]);

                AddInfo(FString::Printf(TEXT("[ActiveAim] Rank=%d | Range=%.1f | Angle=%.1f"),
                    Rank, Result.Range, Result.Angle));
            }

            // 강화 이후 동일 Ability가 추가 지급되지 않아야 한다.
            TestEqual(TEXT("GA 중복 지급 방지"), ASC->GetActivatableAbilities().Num(), 1);

            return !HasAnyErrors();
        }

        // 조준 설정이 없는 즉시 시전 스킬 검증
        if (Parameters == TEXT("AimNone"))
        {
            Config.Shape = ESkillAimShape::None;

            TestAbility->SetTestAimConfig(Config);

            TestFalse(TEXT("조준 미사용 확인"), TestAbility->TestUsesAim());

            TestFalse(TEXT("불필요한 조준 수치 평가 차단"), TestAbility->EvaluateTestAim(Handle, ActorInfo, Result));

            TestEqual(TEXT("기존 사거리 보존"), Result.Range, 1234.0f);

            return !HasAnyErrors();
        }

        // 잘못된 GAS 입력값에 대한 방어 처리 검증
        if (Parameters == TEXT("AimInvalidHandle"))
        {
            const FGameplayAbilitySpecHandle InvalidHandle;

            TestFalse(TEXT("유효하지 않은 핸들 차단"), TestAbility->EvaluateTestAim(InvalidHandle, ActorInfo, Result));

            TestFalse(TEXT("ActorInfo 누락 차단"), TestAbility->EvaluateTestAim(Handle, nullptr, Result));

            TestEqual(TEXT("기존 사거리 보존"), Result.Range, 1234.0f);

            TestEqual(TEXT("기존 확산각 보존"), Result.Angle, 77.0f);

            return !HasAnyErrors();
        }

        // 실제로 지급한 뒤 제거한 Ability의 핸들 검증
        if (Parameters == TEXT("AimStaleHandle"))
        {
            // 기존 테스트 인스턴스는 유지하고
            // 제거할 별도의 AbilitySpec을 지급한다.
            FGameplayAbilitySpec TempSpec(UGA_ActiveSkillTest::StaticClass(), 3);

            const FGameplayAbilitySpecHandle StaleHandle = ASC->GiveAbility(TempSpec);

            if (!TestTrue(TEXT("임시 Ability 지급"), StaleHandle.IsValid()))
            {
                return false;
            }

            // ASC에서 해당 Ability를 제거한다.
            ASC->ClearAbility(StaleHandle);

            TestNull(TEXT("제거된 AbilitySpec 확인"), ASC->FindAbilitySpecFromHandle(StaleHandle));

            // 핸들 식별값은 존재하지만 실제 Spec은 없는 상태
            TestTrue(TEXT("기존 핸들 식별값 유지"), StaleHandle.IsValid());

            TestFalse(TEXT("제거된 Ability 핸들 평가 차단"),
                TestAbility->EvaluateTestAim(StaleHandle, ActorInfo, Result));

            TestEqual(TEXT("잘못된 1단계 사거리 적용 방지"), Result.Range, 1234.0f);

            return !HasAnyErrors();
        }

        // 다른 Ability 인스턴스의 강화 단계 사용 방지
        if (Parameters == TEXT("AimForeignHandle"))
        {
            // 동일 클래스라도 별도로 지급된 Spec은
            // 독립적인 Ability 인스턴스를 가진다.
            FGameplayAbilitySpec ForeignSpec(UGA_ActiveSkillTest::StaticClass(), 3);

            const FGameplayAbilitySpecHandle ForeignHandle = ASC->GiveAbility(ForeignSpec);

            if (!TestTrue(TEXT("별도 Ability 지급"), ForeignHandle.IsValid()))
            {
                return false;
            }

            TestTrue(TEXT("서로 다른 Ability 핸들"), ForeignHandle != Handle);

            const FGameplayAbilitySpec* OtherSpec = ASC->FindAbilitySpecFromHandle(ForeignHandle);

            if (!TestNotNull(TEXT("별도 AbilitySpec 확인"), OtherSpec))
            {
                return false;
            }

            TestTrue(TEXT("독립적인 Ability 인스턴스"),
                OtherSpec->GetPrimaryInstance() != nullptr && OtherSpec->GetPrimaryInstance() != TestAbility);

            TestFalse(TEXT("다른 Ability 핸들 사용 차단"),
                TestAbility->EvaluateTestAim(ForeignHandle, ActorInfo, Result));

            TestEqual(TEXT("다른 스킬의 사거리 적용 방지"), Result.Range, 1234.0f);

            return !HasAnyErrors();
        }

        // 정상적인 GA를 지급했더라도
        // 잘못된 조준 설정은 사용할 수 없어야 한다.
        if (Parameters == TEXT("AimInvalidConfig"))
        {
            // 허용 가능한 최대 확산각을 초과한다.
            Config.Angle = FScalableFloat(361.0f);

            TestAbility->SetTestAimConfig(Config);

            TestFalse(TEXT("잘못된 확산각 차단"), TestAbility->EvaluateTestAim(Handle, ActorInfo, Result));

            TestEqual(TEXT("평가 실패 시 기존 사거리 보존"), Result.Range, 1234.0f);

            TestEqual(TEXT("평가 실패 시 기존 확산각 보존"), Result.Angle, 77.0f);

            // 정상 설정으로 복구하면 다시 계산할 수 있어야 한다.
            Config.Angle = FScalableFloat(60.0f);

            TestAbility->SetTestAimConfig(Config);

            TestTrue(TEXT("정상 설정 복구 이후 평가 성공"), TestAbility->EvaluateTestAim(Handle, ActorInfo, Result));

            TestEqual(TEXT("복구 후 정상 확산각"), Result.Angle, 60.0f);

            return !HasAnyErrors();
        }

        // 등록되지 않은 조준 테스트가 전달된 경우 명시적으로 실패한다.
        AddError(FString::Printf(TEXT("Unknown active aim test: %s"), *Parameters));

        return false;
    }

    // 3. 장착된 액티브 스킬의 실제 발동을 검증한다.
    if (Parameters == TEXT("Activate"))
    {
        TestTrue(TEXT("액티브 스킬 발동 성공"), Growth->TryActivateActiveSlot(SlotIndex));

        TestEqual(TEXT("실제 GA 발동 횟수"), TestAbility->ActivationCount, 1);

        TestEqual(TEXT("최초 발동 강화 단계"), TestAbility->LastActivatedLevel, 1);

        TestTrue(TEXT("장착된 GA 핸들 일치"), TestAbility->LastActivatedHandle == Handle);

        TestTrue(TEXT("발동 이후 기존 슬롯 유지"), Growth->ActiveSlots == OriginalSlots);

        TestEqual(TEXT("발동 시 슬롯 난수 유지"), Growth->SlotRandom.GetCurrentSeed(), OriginalSlotSeed);

        TestEqual(TEXT("발동 시 증강 난수 유지"), Growth->AugmentRandom.GetCurrentSeed(), OriginalAugmentSeed);

        TestEqual(TEXT("발동 시 GA 중복 지급 방지"), ASC->GetActivatableAbilities().Num(), 1);

        AddInfo(FString::Printf(TEXT("[ActiveActivation] Slot=%d | Count=%d | Level=%d"),
            SlotIndex, TestAbility->ActivationCount, TestAbility->LastActivatedLevel));

        return !HasAnyErrors();
    }

    // 4. 기존 액티브 스킬을 3단계까지 강화한 후
    // 실제 GA 발동에 변경된 강화 단계가 전달되는지 검증한다.
    if (Parameters == TEXT("Upgraded"))
    {
        for (int32 Rank = 2; Rank <= 3; ++Rank)
        {
            PrepareSelection();

            if (!TestTrue(TEXT("액티브 스킬 중복 강화"), Growth->TrySelectAugment(Id)))
            {
                return false;
            }

            TestEqual(TEXT("보유 강화 단계 갱신"), Growth->GetAugmentRank(Id), Rank);
        }

        TestTrue(TEXT("강화 이후 기존 핸들 유지"), Growth->GrantedAbilities.FindRef(Id) == Handle);

        TestEqual(TEXT("강화 이후 기존 슬롯 유지"), Growth->FindActiveSlot(Id), SlotIndex);

        TestTrue(
            TEXT("3단계 액티브 스킬 발동"),
            Growth->TryActivateActiveSlot(SlotIndex));

        TestEqual(TEXT("실제 발동에 적용된 강화 단계"), TestAbility->LastActivatedLevel, 3);

        TestEqual(TEXT("강화 이후 실제 GA 발동 횟수"), TestAbility->ActivationCount, 1);

        TestEqual(TEXT("강화 이후 GA 등록 개수"), ASC->GetActivatableAbilities().Num(), 1);

        AddInfo(FString::Printf(TEXT("[ActiveActivation] Upgraded | Slot=%d | Count=%d | Level=%d"),
            SlotIndex, TestAbility->ActivationCount, TestAbility->LastActivatedLevel));

        return !HasAnyErrors();
    }

    // 5. 성장 시스템에서 지급 핸들이 사라진 경우
    if (Parameters == TEXT("MissingHandle"))
    {
        // ASC에는 Ability가 존재하지만 성장 시스템의
        // 지급 정보만 유실된 상황을 재현한다.
        Growth->GrantedAbilities.Remove(Id);

        AddExpectedMessagePlain(
            TEXT("[Growth] Active ability handle not found:"),
            ELogVerbosity::Warning,
            EAutomationExpectedMessageFlags::Contains,
            1);

        TestFalse(
            TEXT("핸들 누락 시 발동 차단"),
            Growth->TryActivateActiveSlot(SlotIndex));

        TestEqual(
            TEXT("누락된 핸들의 GA 실행 방지"),
            TestAbility->ActivationCount,
            0);

        TestEqual(
            TEXT("불필요한 GA 재지급 방지"),
            ASC->GetActivatableAbilities().Num(),
            1);

        TestTrue(
            TEXT("기존 슬롯 유지"),
            Growth->ActiveSlots == OriginalSlots);

        return !HasAnyErrors();
    }

    // 6. 성장 시스템에는 핸들이 남아 있지만
    // 실제 ASC에서 해당 Ability가 제거된 경우
    if (Parameters == TEXT("StaleHandle"))
    {
        ASC->ClearAbility(Handle);

        // 실제 ASC에서 Ability가 제거되었는지 먼저 확인한다.
        TestNull(TEXT("기존 Ability 제거 확인"), ASC->FindAbilitySpecFromHandle(Handle));

        AddExpectedMessagePlain(TEXT("[Growth] Invalid active ability spec:"),
            ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

        TestFalse(TEXT("오래된 핸들 발동 차단"), Growth->TryActivateActiveSlot(SlotIndex));

        TestEqual(TEXT("발동 과정에서 GA 자동 재지급 방지"), ASC->GetActivatableAbilities().Num(), 0);

        TestTrue(TEXT("기존 슬롯 상태 유지"), Growth->ActiveSlots == OriginalSlots);

        TestEqual(TEXT("기존 강화 단계 유지"), Growth->GetAugmentRank(Id), 1);

        return !HasAnyErrors();
    }

    // 7. 성장 시스템과 GAS의 강화 단계가 다른 상황을 재현한다.
    if (Parameters == TEXT("RankMismatch"))
    {
        // 성장 시스템은 1단계, GAS는 2단계로 설정한다.
        Spec->Level = 2;

        AddExpectedMessagePlain(TEXT("[Growth] Active ability rank mismatch:"),
            ELogVerbosity::Warning, EAutomationExpectedMessageFlags::Contains, 1);

        TestFalse(TEXT("강화 단계 불일치 시 발동 차단"), Growth->TryActivateActiveSlot(SlotIndex));

        TestEqual(TEXT("잘못된 강화 단계의 GA 실행 방지"), TestAbility->ActivationCount, 0);

        TestEqual(TEXT("기존 성장 단계 유지"), Growth->GetAugmentRank(Id), 1);

        TestEqual(TEXT("임의의 GA 단계 보정 방지"), Spec->Level, 2);

        return !HasAnyErrors();
    }

    // 8~9. 사망 및 기절 상태에서 액티브 발동을 차단한다.
    if (Parameters == TEXT("Dead") || Parameters == TEXT("Stunned"))
    {
        // 기존 프로젝트의 GameplayTag를 그대로 재사용한다.
        FGameplayTag BlockTag = ProjectGameplayTags::State_Dead;

        if (Parameters == TEXT("Stunned"))
        {
            BlockTag = ProjectGameplayTags::State_Stunned;
        }

        // 실제 GAS에 상태 태그를 부여한다.
        ASC->AddLooseGameplayTag(BlockTag);

        TestTrue(TEXT("차단 상태 태그 부여 확인"), ASC->HasMatchingGameplayTag(BlockTag));

        TestFalse(TEXT("상태 이상 중 액티브 발동 차단"), Growth->TryActivateActiveSlot(SlotIndex));

        TestEqual(TEXT("상태 이상 중 실제 GA 실행 방지"), TestAbility->ActivationCount, 0);

        // 사망 또는 기절 상태를 해제한다.
        ASC->RemoveLooseGameplayTag(BlockTag);

        TestFalse(TEXT("차단 상태 태그 제거 확인"), ASC->HasMatchingGameplayTag(BlockTag));

        // 상태가 해제된 뒤에는 정상 발동할 수 있어야 한다.
        TestTrue(TEXT("상태 해제 이후 액티브 발동"), Growth->TryActivateActiveSlot(SlotIndex));

        TestEqual(TEXT("상태 해제 이후 실제 실행 횟수"), TestAbility->ActivationCount, 1);

        AddInfo(FString::Printf(TEXT("[ActiveActivation] State=%s | Recovered=%d"),
            *Parameters,TestAbility->ActivationCount));

        return !HasAnyErrors();
    }

    // 10. 증강 선택 처리 중에는 기존 스킬의 발동을 차단한다.
    if (Parameters == TEXT("Selecting"))
    {
        // 실제 증강 적용 처리 도중인 상태를 재현한다.
        Growth->bSelectingAugment = true;

        TestFalse(TEXT("증강 선택 처리 중 발동 차단"), Growth->TryActivateActiveSlot(SlotIndex));

        TestEqual(TEXT("증강 선택 처리 중 실제 실행 방지"), TestAbility->ActivationCount, 0);

        // 증강 선택 처리 완료 상황을 재현한다.
        Growth->bSelectingAugment = false;

        TestTrue(TEXT("증강 선택 처리 완료 이후 발동"), Growth->TryActivateActiveSlot(SlotIndex));

        TestEqual(TEXT("선택 처리 완료 이후 실제 실행 횟수"), TestAbility->ActivationCount, 1);

        return !HasAnyErrors();
    }

    // 등록되지 않은 테스트 매개변수는 실패로 처리한다.
    AddError(FString::Printf(TEXT("Unknown active activation test case: %s"), *Parameters));

    return false;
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
    const FGameplayAbilitySpecHandle* Handle = Growth->GrantedAbilities.Find(Id);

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

    TestEqual(TEXT("저장된 Ability 핸들 개수"),Growth->GrantedAbilities.Num(), 1);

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

        const FGameplayAbilitySpecHandle* Handle = Growth->GrantedAbilities.Find(Id);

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

        TestEqual(TEXT("저장된 핸들 개수 유지"),Growth->GrantedAbilities.Num(), 1);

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
    AddExpectedMessagePlain(TEXT("[Growth] Augment ability already granted: TestExternalAbility"),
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

    TestEqual(TEXT("외부 Ability 핸들 등록 방지"),Growth->GrantedAbilities.Num(),0);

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

    const FGameplayAbilitySpecHandle* FoundHandle = Growth->GrantedAbilities.Find(Id);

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
    TestTrue(TEXT("오래된 핸들 보관 상태 재현"),Growth->GrantedAbilities.FindRef(Id) == OldHandle);

    TestEqual(TEXT("외부 제거 이후 증강 단계 유지"),Growth->GetAugmentRank(Id),1);

    // 3. 동일 증강을 다시 획득한다.
    Growth->PendingChoices = 1;
    Growth->CurrentOffers = { Id, IdB, IdC };

    if (!TestTrue(TEXT("오래된 핸들 복구 및 재획득"),Growth->TrySelectAugment(Id)))
    {
        return false;
    }

    // 4. 새롭게 발급된 Ability 핸들을 조회한다.
    const FGameplayAbilitySpecHandle* NewHandle = Growth->GrantedAbilities.Find(Id);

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

    TestEqual(TEXT("오래된 핸들 정리"),Growth->GrantedAbilities.Num(),1);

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
	 * 지정한 성장 컴포넌트에 테스트용 무기 개조 수치를 설정한다.
	 * 실제 증강 추첨과 강화 과정을 생략하고
	 * 기본 공격의 무기 개조 연동만 독립적으로 검증한다.
	 */
	static void SetCachedMods(UGrowthComponent& TargetGrowth, const FWeaponMods& Mods)
	{
		TargetGrowth.CachedWeaponMods = Mods;
	}

	/**
	 * 기존 테스트 환경의 성장 컴포넌트에
	 * 테스트용 무기 개조 수치를 설정한다.
	 */
	void SetWeaponModsForTest(const FWeaponMods& Mods)
	{
		SetCachedMods(*Growth, Mods);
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

	/**
	 * 동일한 위치와 방향으로 투사체를 생성한 뒤,
	 * 한 번의 Tick에서 모든 투사체의 충돌을 처리한다.
	 *
	 * 확산각과 타기팅의 영향을 제외하고
	 * 동일 대상에 대한 다중 피해 적용 여부를 검증한다.
	 */
	static bool FireAtTarget(FAutomationTestBase& Test,UWorld* World,AEnemyCharacter* Source,const FVector& TargetLocation,
		int32 ProjectileCount,float DamagePerProjectile)
	{
		// 실제 프로젝트의 투사체 처리 시스템을 사용한다.
		UProjectileSubsystem* Subsystem = World->GetSubsystem<UProjectileSubsystem>();

		if (!Test.TestNotNull(TEXT("투사체 서브시스템 조회"), Subsystem))
		{
			return false;
		}

		// 다른 투사체가 테스트 결과에 영향을 주지 않도록 확인한다.
		if (!Test.TestEqual(TEXT("초기 투사체 수"),Subsystem->GetActiveProjectileCount(),0))
		{
			return false;
		}

		// 기존 기본 공격 테스트의 투사체 생성 설정을 재사용한다.
		FProjectileSpawnParams Params = MakeParams(Source);

		// 대상의 100cm 앞에서 동일한 방향으로 발사한다.
		Params.Position = TargetLocation - FVector(100.0, 0.0, 0.0);
		Params.Direction = FVector::ForwardVector;
		Params.Damage = DamagePerProjectile;

		// 기존 생성 테스트의 빈 GE를 실제 피해 GE로 교체한다.
		Params.DamageEffectClass = LoadClass<UGameplayEffect>
			(nullptr,TEXT("/Game/Game/AbilitySystem/Effects/GE_ProjectileDamage.GE_ProjectileDamage_C"));

		if (!Test.TestNotNull(TEXT("실제 투사체 피해 GameplayEffect 로드"),Params.DamageEffectClass.Get()))
		{
			return false;
		}

		// 모든 투사체를 동일한 프레임에 생성한다.
		for (int32 Index = 0; Index < ProjectileCount; ++Index)
		{
			if (!Test.TestTrue(FString::Printf(TEXT("투사체 %d 생성"), Index + 1),Subsystem->SpawnProjectile(Params)))
			{
				return false;
			}
		}

		// 충돌 처리 전 요청한 수량만큼 생성되었는지 확인한다.
		if (!Test.TestEqual(TEXT("충돌 전 투사체 수"),Subsystem->GetActiveProjectileCount(),ProjectileCount))
		{
			return false;
		}

		// 탄속 1800cm/s 기준 0.1초 동안 180cm 이동한다.
		// 100cm 앞의 대상과 충돌하도록 한 번만 처리한다.
		Subsystem->Tick(0.1f);

		// 충돌 후 모든 투사체가 소멸했는지 확인한다.
		return Test.TestEqual(TEXT("충돌 이후 남은 투사체 수"),Subsystem->GetActiveProjectileCount(),0);
	}

	/**
	 * GAS 기반 적의 실제 Health Attribute를 조회하여
	 * 동일 대상에 대한 투사체 피해 누적을 검증한다.
	 */
	static bool VerifyGASDamage(FAutomationTestBase& Test,int32 ProjectileCount,float DamagePerProjectile)
	{
		// 기존 성장 시스템 테스트 월드를 재사용한다.
		UWorld* World = GrowthTest::CreateTestWorld();

		if (!Test.TestNotNull(TEXT("GAS 테스트 월드 생성"), World))
		{
			return false;
		}

		// 중간에 검증이 실패하더라도 테스트 월드를 정리한다.
		ON_SCOPE_EXIT
		{
			GrowthTest::DestroyTestWorld(World);
		};

		const FVector SourceLocation(-500.0, 0.0, 100.0);
		const FVector TargetLocation(500.0, 0.0, 100.0);

		// 발사자는 IAbilitySystemInterface와 ASC가 필요하므로
		// 기존 GAS 캐릭터 생성 헬퍼를 재사용한다.
		AEnemyCharacter* Source = GrowthTest::SpawnEnemy(World, SourceLocation);

		AEnemyCharacter* Target = GrowthTest::SpawnEnemy(World, TargetLocation);

		if (!Test.TestNotNull(TEXT("GAS 발사자 생성"), Source) || !Test.TestNotNull(TEXT("GAS 피격 대상 생성"), Target))
		{
			return false;
		}

		UAbilitySystemComponent* SourceASC = Source->GetAbilitySystemComponent();

		UAbilitySystemComponent* TargetASC = Target->GetAbilitySystemComponent();

		if (!Test.TestNotNull(TEXT("발사자 ASC 조회"), SourceASC) || !Test.TestNotNull(TEXT("피격 대상 ASC 조회"), TargetASC))
		{
			return false;
		}

		// 대상의 초기 체력을 100으로 통일한다.
		constexpr float InitialHealth = 100.0f;

		TargetASC->SetNumericAttributeBase(UBaseAttributeSet::GetMaxHealthAttribute(),InitialHealth);

		TargetASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(),InitialHealth);

		const float BeforeHealth = TargetASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute());

		if (!Test.TestTrue(TEXT("GAS 대상 초기 체력 확인"),
			FMath::IsNearlyEqual(BeforeHealth, InitialHealth, 0.01f)))
		{
			return false;
		}

		// 실제 투사체 생성 및 충돌 처리를 실행한다.
		if (!FireAtTarget(Test,World,Source,TargetLocation,ProjectileCount,DamagePerProjectile))
		{
			return false;
		}

		// 실제 GameplayEffect 적용 이후의 체력을 조회한다.
		const float AfterHealth = TargetASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute());

		const float ExpectedDamage = ProjectileCount * DamagePerProjectile;

		const float ExpectedHealth = BeforeHealth - ExpectedDamage;

		const float ActualDamage = BeforeHealth - AfterHealth;

		// 부동소수점 연산 오차를 고려하여 비교한다.
		const bool bPassed = Test.TestTrue(TEXT("GAS 동일 대상 누적 피해량 확인"),
			FMath::IsNearlyEqual(AfterHealth, ExpectedHealth, 0.01f));

		Test.AddInfo(FString::Printf(TEXT("[GASDamage] Shots=%d | Before=%.2f | After=%.2f | ExpectedDamage=%.2f | ActualDamage=%.2f"),
			ProjectileCount,BeforeHealth,AfterHealth,ExpectedDamage,ActualDamage));

		return bPassed;
	}

	/**
	 * Mass 적의 실제 시뮬레이션 데이터를 조회한다.
	 *
	 * 표시용 메시나 Actor의 상태를 사용하지 않고
	 * 대상 엔티티의 Health 값을 직접 확인한다.
	 */
	static bool TryGetMassHealth(UMassEnemySubsystem* Mass,const FEnemyTarget& Target,const FVector& TargetLocation,float& OutHealth)
	{
		// 유효하지 않은 서브시스템 또는 엔티티 접근을 방지한다.
		if (!IsValid(Mass) || !Target.Entity.IsSet())
		{
			return false;
		}

		bool bFound = false;
		float FoundHealth = 0.0f;

		// 대상 위치 주변의 Mass 엔티티를 조회한다.
		Mass->Visit(TargetLocation,TargetLocation,100.0f,
			[&](FMassEntityHandle Entity,const FEnemySimulationFragment& Enemy)
			{
				// 다른 몬스터의 체력을 잘못 읽지 않도록
				// 생성할 때 반환된 엔티티 핸들을 비교한다.
				if (Entity != Target.Entity)
				{
					return;
				}

				FoundHealth = Enemy.Health;
				bFound = true;
			});

		// 대상 조회에 실패하면 기존 출력값을 유지한다.
		if (!bFound)
		{
			return false;
		}

		OutHealth = FoundHealth;
		return true;
	}

	/**
	 * Mass 피격 테스트에 필요한 월드와 발사자,
	 * 피격 대상 및 초기 체력 조건을 공통으로 구성한다.
	 *
	 * 실제 검증 내용은 호출자가 전달한 함수에서 실행한다.
	 */
	static bool WithMassTarget(FAutomationTestBase& Test,TFunctionRef<bool(UWorld*,AEnemyCharacter*,UMassEnemySubsystem*,
			const FEnemyTarget&,const FVector&,float)> Verify)
	{
		// 기존 성장 시스템의 독립 테스트 월드를 재사용한다.
		UWorld* World = GrowthTest::CreateTestWorld();

		if (!Test.TestNotNull(TEXT("Mass 테스트 월드 생성"), World))
		{
			return false;
		}

		// 중간 실패 시에도 테스트 월드와 생성된 자원을 정리한다.
		ON_SCOPE_EXIT
		{
			GrowthTest::DestroyTestWorld(World);
		};

		// 실제 프로젝트의 Mass 적 관리 시스템을 조회한다.
		UMassEnemySubsystem* Mass = World->GetSubsystem<UMassEnemySubsystem>();

		if (!Test.TestNotNull(TEXT("Mass 적 서브시스템 조회"), Mass))
		{
			return false;
		}

		// 다른 Mass 엔티티의 영향을 받지 않는 환경인지 확인한다.
		if (!Test.TestEqual(TEXT("초기 Mass 적 수"),Mass->Count(),0))
		{
			return false;
		}

		// GAS 테스트와 동일한 공간 조건을 사용한다.
		const FVector SourceLocation(-500.0, 0.0, 100.0);
		const FVector TargetLocation(500.0, 0.0, 100.0);

		// 투사체 발사자의 ASC 및 인터페이스 조건을 만족시킨다.
		AEnemyCharacter* Source = GrowthTest::SpawnEnemy(World, SourceLocation);

		if (!Test.TestNotNull(TEXT("Mass 테스트 발사자 생성"), Source))
		{
			return false;
		}

		// Mass 적의 표시 자원과 이동 설정을 소유할 스포너를 생성한다.
		AEnemySpawner* Spawner = World->SpawnActor<AEnemySpawner>();

		if (!Test.TestNotNull(TEXT("Mass 적 스포너 생성"), Spawner))
		{
			return false;
		}

		// GAS 테스트와 동일하게 초기 체력을 100으로 통일한다.
		constexpr float InitialHealth = 100.0f;

		// 실제 프로젝트에서 사용하는 Mass 적 정의를 재사용한다.
		FMassEnemyDefinition Definition;

		Definition.MaxHealth = InitialHealth;
		Definition.Radius = 42.0f;
		Definition.HalfHeight = 88.0f;

		// 피격 검증과 관계없는 경험치 오브 생성을 비활성화한다.
		Definition.XP = 0;
		Definition.OrbClass = nullptr;

		// 실제 Mass 적 생성 조건을 충족하는 기존 메시를 사용한다.
		Definition.Mesh = LoadObject<USkeletalMesh>(nullptr,
			TEXT("/Game/Game/Enemies/Megaspikan/MegaspikanLarvae/Meshes/SK_MegaspikanLarvae.SK_MegaspikanLarvae"));

		if (!Test.TestNotNull(TEXT("Mass 적 메시 로드"),Definition.Mesh.Get()))
		{
			return false;
		}

		// 기존 팀원 코드의 데이터 유효성 검사 규칙을 재사용한다.
		if (!Test.TestTrue(TEXT("Mass 적 정의 유효성 검사"),Definition.IsConfigured()))
		{
			return false;
		}

		// 체력 및 공격력 배율은 기본값인 1배를 사용한다.
		const FEnemyStatScaling Scaling;

		// 이번 테스트는 이동과 경로 탐색을 실행하지 않는다.
		// Spawn에서 참조만 저장하는 내비게이션 데이터 자리에는
		// 기본 객체를 읽기 전용으로 전달한다.
		const ARecastNavMesh* Nav = GetDefault<ARecastNavMesh>();

		if (!Test.TestNotNull(TEXT("내비게이션 기본 객체 조회"), Nav))
		{
			return false;
		}

		// 실제 Mass 서브시스템에 엔티티를 생성하고
		// 충돌 검사에 필요한 공간 인덱스까지 등록한다.
		const FEnemyTarget Target = Mass->Spawn(*Spawner,Definition,Scaling,TargetLocation,*Nav);

		// 실제 생성된 Mass 엔티티 핸들을 확인한다.
		if (!Test.TestTrue(TEXT("Mass 적 엔티티 생성"),Target.IsSet() && Target.Entity.IsSet()))
		{
			return false;
		}

		if (!Test.TestEqual(TEXT("생성된 Mass 적 수"),Mass->Count(),1))
		{
			return false;
		}

		// 피격 전 Mass 시뮬레이션 데이터에서 체력을 조회한다.
		float BeforeHealth = 0.0f;

		if (!Test.TestTrue(TEXT("피격 전 Mass 체력 조회"),
			TryGetMassHealth(Mass,Target,TargetLocation,BeforeHealth)))
		{
			return false;
		}

		if (!Test.TestTrue(TEXT("Mass 대상 초기 체력 확인"),
			FMath::IsNearlyEqual(BeforeHealth,InitialHealth,0.01f)))
		{
			return false;
		}

				// 공통 테스트 환경 구성이 완료되면
		// 호출자가 전달한 검증 함수를 실행한다.
		return Verify(
			World,
			Source,
			Mass,
			Target,
			TargetLocation,
			BeforeHealth);
	}

	/**
	 * 실제 기본 공격 발사 함수를 통해 생성된 투사체의
	 * 생성 수, 충돌 이후 잔여 수, 누적 피해량을 검증한다.
	 *
	 * 기존 Mass 테스트 환경과 투사체 서브시스템을 재사용한다.
	 */
	template <typename TFireFunction>
	static bool VerifyBasicFireDamage(FAutomationTestBase& Test, const FString& Label, const FWeaponMods& Mods,
		float Distance, int32 ExpectedShots, int32 ExpectedRemaining, float ExpectedDamage, TFireFunction FireFunction)
	{
		return WithMassTarget(Test, [&](UWorld* World, AEnemyCharacter* Source,
				UMassEnemySubsystem* Mass, const FEnemyTarget& Target, const FVector& TargetLocation, float BeforeHealth)
			{
				// 테스트 공격자가 기존 성장 컴포넌트를 보유하고 있다면 재사용한다.
				UGrowthComponent* Growth = Source->FindComponentByClass<UGrowthComponent>();

				// 성장 컴포넌트가 없는 경우 테스트 환경에서만 생성한다.
				if (!Growth)
				{
					Growth = NewObject<UGrowthComponent>(Source);
					Growth->RegisterComponent();
				}

				if (!Test.TestTrue(Label + TEXT(" 성장 컴포넌트 준비"), IsValid(Growth) && Growth->IsRegistered()))
				{
					return false;
				}

				// 실제 기본 공격이 조회하는 무기 개조 캐시를 설정한다.
				FWeaponModTestContext::SetCachedMods(*Growth, Mods);

				UProjectileSubsystem* Subsystem = World->GetSubsystem<UProjectileSubsystem>();

				if (!Test.TestNotNull(Label + TEXT(" 투사체 서브시스템"), Subsystem))
				{
					return false;
				}

				// 이전 투사체가 측정 결과에 영향을 주지 않아야 한다.
				if (!Test.TestEqual(Label + TEXT(" 초기 투사체 수"), Subsystem->GetActiveProjectileCount(), 0))
				{
					return false;
				}

				// 기존 기본 공격 테스트의 발사 설정을 재사용한다.
				FProjectileSpawnParams Params = MakeParams(Source);

				// 대상과 지정한 거리만큼 떨어진 위치에서 정면 발사한다.
				Params.Position = TargetLocation - FVector(Distance, 0.0, 0.0);

				Params.Direction = FVector::ForwardVector;

				// 실제 프로젝트의 투사체 피해 GameplayEffect를 사용한다.
				Params.DamageEffectClass = LoadClass<UGameplayEffect>(nullptr,
					TEXT("/Game/Game/AbilitySystem/Effects/GE_ProjectileDamage.GE_ProjectileDamage_C"));

				if (!Test.TestNotNull(Label + TEXT(" 피해 GameplayEffect"), Params.DamageEffectClass.Get()))
				{
					return false;
				}

				// 실제 GA_BasicFire의 발사 함수를 호출하고
				// 생성된 투사체 수가 예상값과 일치하는지 검증한다.
				if (!VerifyShot(Test, Label, Subsystem, Params, ExpectedShots, FireFunction))
				{
					return false;
				}

				// 투사체가 대상을 통과할 수 있도록 충분한 시간을 진행한다.
				const float SimulationTime = (Distance + 100.0f) / Params.Speed;

				Subsystem->Tick(SimulationTime);

				// 빗나간 탄환이 예상한 개수만큼 남아 있는지 확인한다.
				const int32 Remaining = Subsystem->GetActiveProjectileCount();

				bool bPassed = Test.TestEqual(Label + TEXT(" 잔여 투사체 수"), Remaining, ExpectedRemaining);

				float AfterHealth = 0.0f;

				// 동일한 Mass 엔티티의 피격 이후 체력을 조회한다.
				if (!Test.TestTrue(Label + TEXT(" 피격 이후 체력 조회"),
					TryGetMassHealth(Mass, Target, TargetLocation, AfterHealth)))
				{
					return false;
				}

				// 실제 감소한 체력으로 누적 피해량을 검증한다.
				const float ActualDamage = BeforeHealth - AfterHealth;

				bPassed &= Test.TestTrue(Label + TEXT(" 실제 누적 피해량"),
					FMath::IsNearlyEqual(ActualDamage, ExpectedDamage, 0.01f));

				Test.AddInfo(FString::Printf(
					TEXT("[BasicFireDamage] Case=%s | Distance=%.0f | Shots=%d | Remaining=%d | Expected=%.2f | Actual=%.2f"),
					*Label, Distance, ExpectedShots,Remaining, ExpectedDamage, ActualDamage));

				return bPassed;
			});
	}

	/**
	 * 기존 Mass 단일 및 다중 피격 검증.
	 * 공통 테스트 환경을 이용하여 실제 누적 피해량을 확인한다.
	 */
	static bool VerifyMassDamage(FAutomationTestBase& Test,int32 ProjectileCount,float DamagePerProjectile)
	{
		return WithMassTarget(Test,[&](UWorld* World,AEnemyCharacter* Source,UMassEnemySubsystem* Mass,
				const FEnemyTarget& Target,const FVector& TargetLocation,float BeforeHealth)
			{
				// 기존 투사체 생성 및 실제 충돌 처리 함수를 재사용한다.
				if (!FireAtTarget(Test,World,Source,TargetLocation,ProjectileCount,DamagePerProjectile))
				{
					return false;
				}

				// 대상은 이번 피해량으로 사망하지 않아야 한다.
				if (!Test.TestEqual(TEXT("피격 이후 생존한 Mass 적 수"),Mass->Count(),1))
				{
					return false;
				}

				float AfterHealth = 0.0f;

				// 동일한 엔티티의 피격 이후 체력을 조회한다.
				if (!Test.TestTrue(TEXT("피격 후 Mass 체력 조회"),
					TryGetMassHealth(Mass,Target,TargetLocation,AfterHealth)))
				{
					return false;
				}

				const float ExpectedDamage = ProjectileCount * DamagePerProjectile;

				const float ExpectedHealth = BeforeHealth - ExpectedDamage;

				const float ActualDamage = BeforeHealth - AfterHealth;

				const bool bPassed = Test.TestTrue(TEXT("Mass 동일 대상 누적 피해량 확인"),
					FMath::IsNearlyEqual(AfterHealth,ExpectedHealth,0.01f));

				Test.AddInfo(FString::Printf(TEXT("[MassDamage] Shots=%d | Before=%.2f | After=%.2f | ExpectedDamage=%.2f | ActualDamage=%.2f"),
					ProjectileCount,BeforeHealth,AfterHealth,ExpectedDamage,ActualDamage));

				return bPassed;
			});
	}

	/**
	 * 실제 DT_WeaponMod에서 병렬 총열 데이터를 조회하여
	 * 지정한 강화 단계의 무기 개조 수치를 계산한다.
	 */
	static bool TryGetParallelBarrelsMods(FAutomationTestBase& Test,int32 Rank,FWeaponMods& OutMods)
	{
		// 프로젝트에서 사용하는 실제 무기 개조 데이터테이블을 로드한다.
		UDataTable* WeaponModTable = LoadObject<UDataTable>
			(nullptr,TEXT("/Game/Game/Gameplay/Growth/Data/DT_WeaponMod.DT_WeaponMod"));

		if (!Test.TestNotNull(TEXT("DT_WeaponMod 로드"),WeaponModTable))
		{
			return false;
		}

		// 실제 병렬 총열 행을 조회한다.
		const FWeaponModRow* Row = WeaponModTable->FindRow<FWeaponModRow>
			(FName(TEXT("ParallelBarrels")),TEXT("ParallelBarrelsDistanceTest"),false);

		if (!Test.TestNotNull(TEXT("ParallelBarrels 데이터 조회"),Row))
		{
			return false;
		}

		// 기존 강화 단계별 수치 계산 함수를 사용한다.
		// CT_AugmentValue에 설정된 실제 수치를 반영한다.
		if (!Test.TestTrue(TEXT("병렬 총열 강화 단계별 수치 계산"),Row->Evaluate(Rank, OutMods)))
		{
			return false;
		}

		return true;
	}

	/**
	 * 실제 무기 개조 수치와 확산각을 적용하여 투사체를 발사한다.
	 *
	 * 고정된 대상을 향해 발사하고,
	 * 대상 위치를 통과한 시점의 남은 투사체 수를 확인한다.
	 */
	static bool FireParallelBarrels(FAutomationTestBase& Test,UWorld* World,AEnemyCharacter* Source,
		const FVector& TargetLocation,const FWeaponMods& Mods,float Distance,
		int32& OutShotCount,int32& OutHitCount,float& OutDamagePerProjectile)
	{
		UProjectileSubsystem* Subsystem = World->GetSubsystem<UProjectileSubsystem>();

		if (!Test.TestNotNull(TEXT("거리별 테스트 투사체 시스템 조회"),Subsystem))
		{
			return false;
		}

		// 다른 투사체가 측정에 영향을 주지 않도록 확인한다.
		if (!Test.TestEqual(TEXT("거리별 테스트 초기 투사체 수"),Subsystem->GetActiveProjectileCount(),0))
		{
			return false;
		}

		// 기존 기본 공격 테스트의 투사체 설정을 재사용한다.
		FProjectileSpawnParams BaseParams = MakeParams(Source);

		// 발사 지점에서 대상 중심까지의 거리를 설정한다.
		BaseParams.Position = TargetLocation - FVector(Distance, 0.0, 0.0);

		BaseParams.Direction = FVector::ForwardVector;

		// 실제 프로젝트의 피해 GameplayEffect를 사용한다.
		BaseParams.DamageEffectClass = LoadClass<UGameplayEffect>
			(nullptr,TEXT("/Game/Game/AbilitySystem/Effects/GE_ProjectileDamage.GE_ProjectileDamage_C"));

		if (!Test.TestNotNull(TEXT("거리별 테스트 피해 GameplayEffect 로드"),BaseParams.DamageEffectClass.Get()))
		{
			return false;
		}

		// 기존 무기 개조 계산 경로를 사용하여
		// 피해량, 탄속, 충돌 반경 등을 적용한다.
		FProjectileSpawnParams ModifiedParams;

		if (!Test.TestTrue(TEXT("병렬 총열 투사체 수치 적용"),Mods.TryApplyToProjectile(BaseParams,ModifiedParams)))
		{
			return false;
		}

		// 실제 기본 공격에서 사용하는 다중 발사 방향 계산을 재사용한다.
		TArray<FVector> Directions;

		if (!Test.TestTrue(TEXT("병렬 총열 발사 방향 계산"),Mods.TryBuildFireDirections(BaseParams.Direction,Directions)))
		{
			return false;
		}

		if (!Test.TestEqual(TEXT("병렬 총열 발사 방향 개수"),Directions.Num(),Mods.ExtraProjectiles + 1))
		{
			return false;
		}

		// 대상의 중심을 충분히 지나도록 이동 시간을 계산한다.
		// 탄환이 수명 만료로 사라지는 경우를 충돌로 오인하지 않도록 한다.
		const float SimulationTime = (Distance + 100.0f) / ModifiedParams.Speed;

		if (!Test.TestTrue(TEXT("충돌 측정 시간 동안 투사체 수명 유지"),SimulationTime < ModifiedParams.LifeTime))
		{
			return false;
		}

		// 계산된 각 방향으로 실제 투사체를 생성한다.
		for (const FVector& Direction : Directions)
		{
			ModifiedParams.Direction = Direction;

			if (!Test.TestTrue(TEXT("병렬 총열 투사체 생성"),Subsystem->SpawnProjectile(ModifiedParams)))
			{
				return false;
			}
		}

		const int32 ShotCount = Subsystem->GetActiveProjectileCount();

		if (!Test.TestEqual(TEXT("병렬 총열 실제 생성 수"),ShotCount,Directions.Num()))
		{
			return false;
		}

		// 실제 투사체 충돌 검사와 Mass 피해 처리를 실행한다.
		Subsystem->Tick(SimulationTime);

		// 독립 월드에서 충돌로 제거된 투사체 수를 계산한다.
		const int32 RemainingCount = Subsystem->GetActiveProjectileCount();

		OutShotCount = ShotCount;
		OutHitCount = ShotCount - RemainingCount;
		OutDamagePerProjectile = ModifiedParams.Damage;

		return true;
	}

	/**
	 * 병렬 총열의 강화 단계와 발사 거리에 따른
	 * 적중 수, 적중률 및 실제 피해량을 검증한다.
	 */
	static bool VerifyParallelBarrelsDistance(FAutomationTestBase& Test,int32 Rank,float Distance,const FWeaponMods& Mods)
	{
		// 각 측정마다 독립적인 테스트 월드와 Mass 적을 생성한다.
		return WithMassTarget(Test,[&](UWorld* World,AEnemyCharacter* Source,UMassEnemySubsystem* Mass,
				const FEnemyTarget& Target,const FVector& TargetLocation,float BeforeHealth)
			{
				int32 ShotCount = 0;
				int32 HitCount = 0;
				float DamagePerProjectile = 0.0f;

				// 실제 확산각과 투사체 수치를 적용하여 발사한다.
				if (!FireParallelBarrels(Test,World,Source,TargetLocation,Mods,Distance,ShotCount,HitCount,DamagePerProjectile))
				{
					return false;
				}

				float AfterHealth = 0.0f;

				// 동일한 Mass 엔티티의 실제 체력을 다시 확인한다.
				if (!Test.TestTrue(TEXT("거리별 테스트 피격 이후 체력 조회"),
					TryGetMassHealth(Mass,Target,TargetLocation,AfterHealth)))
				{
					return false;
				}

				// 충돌한 탄환 수를 기준으로 기대 피해량을 계산한다.
				const float ExpectedDamage = HitCount * DamagePerProjectile;

				const float ActualDamage = BeforeHealth - AfterHealth;

				// 전체 발사 수 대비 적중한 탄환 비율을 계산한다.
				const float HitRate = static_cast<float>(HitCount) / static_cast<float>(ShotCount) * 100.0f;

				// 기존 기본 공격 테스트의 피해량을 기준으로 비교한다.
				const float BaseDamage = MakeParams(Source).Damage;

				const float DamageRatio = ActualDamage / BaseDamage * 100.0f;

				bool bPassed = true;

				// 중앙 탄환은 고정된 대상 중심에 적중해야 한다.
				bPassed &= Test.TestTrue(TEXT("중앙 탄환을 포함한 최소 1발 적중"),
					HitCount >= 1);

				// 발사 수보다 많은 적중이 발생할 수 없다.
				bPassed &= Test.TestTrue(TEXT("적중 수 유효성 검사"),
					HitCount <= ShotCount);

				// 충돌로 제거된 탄환 수와 실제 체력 감소량을 대조한다.
				bPassed &= Test.TestTrue(TEXT("거리별 충돌 수와 실제 피해량 일치"),
					FMath::IsNearlyEqual(ActualDamage,ExpectedDamage,0.01f));

				// 이후 밸런스 변경 전후 비교를 위해 측정 결과를 기록한다.
				Test.AddInfo(FString::Printf(TEXT("[ParallelBarrels] Rank=%d | Distance=%.0f | Shots=%d | Hits=%d | HitRate=%.2f%% | Damage=%.2f | Relative=%.2f%%"),
					Rank,Distance,ShotCount,HitCount,HitRate,ActualDamage,DamageRatio));

				return bPassed;
			});
	}

	/**
	 * 병렬 총열 A/B 비교 실험의 공통 측정 거리.
	 * 기존 측정 조건을 유지하여 피해 계산 방식에 따른
	 * 전투 효율 차이만 비교할 수 있도록 한다.
	 *
	 * 단위는 Unreal Engine 기본 거리 단위인 cm이다.
	 */
	static constexpr float ParallelBarrelsDistances[] = {100.0f, 200.0f, 300.0f, 500.0f, 1000.0f, 1500.0f};

	/**
	 * 기존 병렬 총열 A안의 거리별 실제 적중 수.
	 *
	 * 행은 강화 단계 I, II, III에 대응한다.
	 * 열은 ParallelBarrelsDistances의 측정 순서에 대응한다.
	 *
	 * 피해량 계산 방식 변경으로 발사 수와 확산각,
	 * 실제 충돌 결과가 달라지는 문제를 검출한다.
	 */
	static constexpr int32 ParallelBarrelsExpectedHits[][6] =
	{
		// 100, 200, 300, 500, 1000, 1500cm
		{3, 3, 1, 1, 1, 1}, // I
		{5, 3, 1, 1, 1, 1}, // II
		{7, 3, 3, 1, 1, 1} // III
	};

	// 측정 거리와 기대 적중 수의 열 개수가 일치해야 한다.
	static_assert(UE_ARRAY_COUNT(ParallelBarrelsDistances) == UE_ARRAY_COUNT(ParallelBarrelsExpectedHits[0]),
	              "Parallel barrels measurement count mismatch.");

	/**
	 * 병렬 총열 최초 A안의 실험 기준 데이터.
	 *
	 * 실제 게임 데이터가 변경되어도 기존 실험을 재현할 수 있도록
	 * 당시의 발사 수, 확산각 및 공통 피해 배율을 보존한다.
	 */
	struct FParallelBarrelsBaseline
	{
		// 기본 탄환을 제외하고 추가로 발사하는 탄환 수.
		int32 ExtraProjectiles;

		// 전체 부채꼴 확산각.
		float SpreadAngle;

		// 모든 탄환에 동일하게 적용하던 기존 피해 배율.
		float DamageMultiplier;
	};

	/**
	 * 최초 병렬 총열 I, II, III의 데이터테이블 설정.
	 * 기존 A안 실험 재현에만 사용한다.
	 */
	static constexpr FParallelBarrelsBaseline ParallelBarrelsBaseline[] =
	{
		{ 2, 24.0f, 0.55f },
		{ 4, 40.0f, 0.40f },
		{ 6, 54.0f, 0.33f }
	};

	// 기존 적중 수 기준 데이터와 강화 단계 개수가 일치해야 한다.
	static_assert(UE_ARRAY_COUNT(ParallelBarrelsBaseline) == UE_ARRAY_COUNT(ParallelBarrelsExpectedHits),
		"Parallel barrels baseline rank count mismatch.");

	/**
	 * 기존 병렬 총열 비교 실험용 무기 개조 수치를 생성한다.
	 *
	 * 실제 게임 데이터테이블의 변경과 관계없이
	 * 동일한 발사 조건을 재현하기 위해 사용한다.
	 */
	static bool TryBuildParallelBarrelsBaseline(FAutomationTestBase& Test, int32 Rank, FWeaponMods& OutMods)
	{
		// 강화 단계 유효성 검사 이후 배열에 접근한다.
		if (!Test.TestTrue(TEXT("병렬 총열 기준 데이터 강화 단계 검증"),
			Rank >= 1 && Rank <= static_cast<int32>(UE_ARRAY_COUNT(ParallelBarrelsBaseline))))
		{
			return false;
		}

		// 최초 실험 당시의 강화 단계별 설정을 조회한다.
		const FParallelBarrelsBaseline& Baseline = ParallelBarrelsBaseline[Rank - 1];

		// 기본 생성값을 사용하여 나머지 무기 개조 수치를 초기화한다.
		FWeaponMods Mods;

		Mods.ExtraProjectiles = Baseline.ExtraProjectiles;
		Mods.SpreadAngle = Baseline.SpreadAngle;
		Mods.DamageMultiplier = Baseline.DamageMultiplier;

		// A안에서는 모든 탄환이 동일한 피해량을 갖는다.
		Mods.ExtraDamageMultiplier = 1.0f;

		// 정상적으로 구성된 경우에만 출력값을 변경한다.
		OutMods = Mods;

		return true;
	}

	/**
	 * 병렬 총열 검증에 사용할 데이터의 출처.
	 */
	enum class EParallelBarrelsSource : uint8
	{
		// 최초 발사 조건에 실험용 피해 배율을 적용한다.
		Experiment,

		// 실제 게임 데이터테이블에서 조회한 수치를 그대로 사용한다.
		GameData
	};

	/**
	 * 병렬 총열 B안의 피해 배율 비교 실험 설정.
	 *
	 * 동일한 발사 및 충돌 환경에서 추가 탄환의
	 * 강화 단계별 피해 배율만 변경하여 비교한다.
	 */
	struct FParallelBarrelsVariant
	{
		// 실행 로그에서 실험 방식을 구분하기 위한 이름.
		const TCHAR* Name;

		// 병렬 총열 I, II, III의 추가 탄환 피해 배율.
		float ExtraDamageMultipliers[3];

		// 기본 공격력 20을 기준으로 한 추가 탄환 1발의 기대 피해량.
		// 배율 설정과 별개로 기대값을 정의하여 잘못된 설정을 검출한다.
		float ExpectedExtraDamage[3];
	};

	/**
	 * B-1 고정형.
	 * 모든 강화 단계에서 추가 탄환의 피해 배율을 25%로 유지한다.
	 */
	static constexpr FParallelBarrelsVariant ParallelBarrelsB1 =
	{
		TEXT("ParallelB1"),

		// 추가 탄환 피해 배율.
		{ 0.25f, 0.25f, 0.25f },

		// 기본 공격력 20 기준 추가 탄환 기대 피해량.
		{ 5.0f, 5.0f, 5.0f }
	};

	/**
	 * B-2 성장형.
	 * 강화 단계가 상승할수록 추가 탄환의 피해 배율도 증가한다.
	 */
	static constexpr FParallelBarrelsVariant ParallelBarrelsB2 =
	{
		TEXT("ParallelB2"),

		// 추가 탄환 피해 배율.
		{ 0.20f, 0.25f, 0.30f },

		// 기본 공격력 20 기준 추가 탄환 기대 피해량.
		{ 4.0f, 5.0f, 6.0f }
	};

	// 기존 거리별 적중 결과와 실험 설정의 강화 단계 수가
	// 서로 다르면 컴파일 단계에서 문제를 검출한다.
	static_assert(
		UE_ARRAY_COUNT(ParallelBarrelsExpectedHits) ==
		UE_ARRAY_COUNT(ParallelBarrelsB1.ExtraDamageMultipliers),
		"Parallel barrels multiplier rank count mismatch.");

	static_assert(
		UE_ARRAY_COUNT(ParallelBarrelsExpectedHits) ==
		UE_ARRAY_COUNT(ParallelBarrelsB1.ExpectedExtraDamage),
		"Parallel barrels expected damage rank count mismatch.");

	/**
	 * 최초 병렬 총열 A안의 거리별 전투 효율을 검증한다.
	 * 게임 데이터테이블과 독립된 기준 데이터를 사용한다.
	 */
	static bool VerifyParallelBarrelsRank(FAutomationTestBase& Test, int32 Rank)
	{
		FWeaponMods Mods;

		// 실제 게임 데이터가 변경되어도
		// 최초 A안의 발사 조건을 유지한다.
		if (!TryBuildParallelBarrelsBaseline(Test, Rank, Mods))
		{
			return false;
		}

		bool bPassed = true;

		// 기존 6개 측정 거리와 실제 충돌 검증 함수를 재사용한다.
		for (const float Distance : ParallelBarrelsDistances)
		{
			bPassed &= VerifyParallelBarrelsDistance(Test, Rank, Distance, Mods);
		}

		return bPassed;
	}

	/**
	 * 병렬 총열 실험 설정 또는 실제 게임 데이터를 이용하여
	 * 강화 단계별 발사 수, 적중 수 및 누적 피해량을 검증한다.
	 */
	template <typename TFireFunction>
	static bool VerifyParallelBarrelsVariantB(FAutomationTestBase& Test, int32 Rank, const FParallelBarrelsVariant& Variant,
		TFireFunction FireFunction, EParallelBarrelsSource DataSource = EParallelBarrelsSource::Experiment)
	{
		// 측정 결과 배열에 접근하기 전에 강화 단계를 검증한다.
		if (!Test.TestTrue(TEXT("병렬 총열 B안 강화 단계 유효성"),
			Rank >= 1 && Rank <= static_cast<int32>(UE_ARRAY_COUNT(ParallelBarrelsExpectedHits))))
		{
			return false;
		}

		FWeaponMods Mods;

		// 실험과 실제 게임 데이터 검증 경로를 구분한다.
		const bool bUseGameData = DataSource == EParallelBarrelsSource::GameData;

		if (bUseGameData)
		{
			// 실제 게임 데이터의 평가 결과를 그대로 가져온다.
			if (!TryGetParallelBarrelsMods(Test, Rank, Mods))
			{
				return false;
			}
		}
		else
		{
			// 비교 실험은 기존 발사 조건을 독립적으로 재현한다.
			if (!TryBuildParallelBarrelsBaseline(Test, Rank, Mods))
			{
				return false;
			}
		}

		// 강화 단계는 1부터 시작하고 배열 인덱스는 0부터 시작한다.
		// 함수 진입 시 강화 단계의 유효성을 검증한 이후 사용한다.
		const int32 RankIndex = Rank - 1;

		// 기본 탄환은 모든 강화 단계에서 기존 공격력을 유지한다.
		constexpr float BaseMultiplier = 1.0f;

		// 실험 설정에서 현재 강화 단계의 추가 탄환 피해 배율을 조회한다.
		const float ExtraMultiplier = Variant.ExtraDamageMultipliers[RankIndex];

		// 실제 피해량 계산과 독립적으로 정의한 기대값을 조회한다.
		const float ExpectedExtraDamage = Variant.ExpectedExtraDamage[RankIndex];

		if (bUseGameData)
		{
			// 실제 게임 데이터는 수치를 덮어쓰지 않는다.
			// 데이터테이블에 입력된 값을 기대 설정과 직접 비교한다.
			const FParallelBarrelsBaseline& Baseline = ParallelBarrelsBaseline[RankIndex];

			bool bValid = true;

			bValid &= Test.TestTrue(TEXT("실제 병렬 총열 기본탄 피해 배율"),
				FMath::IsNearlyEqual(Mods.DamageMultiplier, BaseMultiplier, 0.0001f));

			bValid &= Test.TestTrue(TEXT("실제 병렬 총열 추가탄 피해 배율"),
				FMath::IsNearlyEqual(Mods.ExtraDamageMultiplier, ExtraMultiplier, 0.0001f));

			bValid &= Test.TestTrue(TEXT("실제 병렬 총열 확산각 유지"),
				FMath::IsNearlyEqual(Mods.SpreadAngle, Baseline.SpreadAngle, 0.0001f));

			bValid &= Test.TestEqual(TEXT("실제 병렬 총열 추가 탄환 수"), Mods.ExtraProjectiles, Baseline.ExtraProjectiles);

			if (!bValid)
			{
				return false;
			}
		}
		else
		{
			// 실험 경로에서만 피해 배율을 변경한다.
			Mods.DamageMultiplier = BaseMultiplier;
			Mods.ExtraDamageMultiplier = ExtraMultiplier;
		}

		// 기존 발사 수가 유지되는지 독립적으로 검증한다.
		const int32 ExpectedShots = Rank * 2 + 1;

		if (!Test.TestEqual(TEXT("병렬 총열 B안 강화 단계별 발사 수"), Mods.ExtraProjectiles + 1, ExpectedShots))
		{
			return false;
		}

		// 기존 기본 공격 테스트에서 사용하는 기본 피해량.
		constexpr float BaseDamage = 20.0f;

		// 설정된 추가 탄환 피해 배율과 기대 피해량의 일관성을 검증한다.
		// 실험 데이터를 잘못 입력한 경우 실제 발사 전에 검출한다.
		if (!Test.TestTrue(FString::Printf(TEXT("%s Rank%d 추가 탄환 피해 배율 검증"), Variant.Name, Rank),
			FMath::IsNearlyEqual(BaseDamage * ExtraMultiplier, ExpectedExtraDamage, 0.01f)))
		{
			return false;
		}

		bool bPassed = true;

		// 기존 A안과 동일한 6개 거리에서 측정한다.
		for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(ParallelBarrelsDistances)); ++Index)
		{
			const float Distance = ParallelBarrelsDistances[Index];

			// 동일한 강화 단계와 거리에서 측정한 기존 적중 수를 사용한다.
			const int32 ExpectedHits = ParallelBarrelsExpectedHits[RankIndex][Index];

			// 적중하지 않고 남아 있어야 하는 투사체 수.
			const int32 ExpectedRemaining = ExpectedShots - ExpectedHits;

			// 중앙 기본 탄환 1발을 제외한 추가 탄환의 적중 수.
			const int32 ExtraHits = ExpectedHits - 1;

			// 중앙 기본 탄환과 추가 탄환의 기대 피해량을 합산한다.
			// 실제 개별 탄환 피해량 계산 함수는 사용하지 않는다.
			const float ExpectedDamage = BaseDamage + ExtraHits * ExpectedExtraDamage;

			// 실제 게임 데이터와 비교 실험 결과를 로그에서 구분한다.
			const TCHAR* CaseName = bUseGameData ? TEXT("ParallelLive") : Variant.Name;

			const FString Label = FString::Printf(TEXT("%s_Rank%d_Distance%.0f"), CaseName, Rank, Distance);

			// 기존 실제 기본 공격 검증 헬퍼를 재사용한다.
			bPassed &= VerifyBasicFireDamage(Test, Label, Mods, Distance, ExpectedShots, ExpectedRemaining,
				ExpectedDamage, FireFunction);
		}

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
	{
		// 실제 기본 공격의 탄환별 피해량 적용을 검증한다.
		FWeaponMods Mods;

		// 기본탄 1발과 추가 탄환 6발을 부채꼴로 발사한다.
		Mods.ExtraProjectiles = 6;
		Mods.SpreadAngle = 54.0f;

		// 추가 탄환은 기본 피해량의 25%를 적용한다.
		Mods.ExtraDamageMultiplier = 0.25f;

		const auto Fire = &UGA_BasicFire::FireWithWeaponMods;

		bool bIntegrationPassed = true;

		// 근거리에서는 모든 탄환이 적중해야 한다.
		// 기본탄 20 + 추가 탄환 5 × 6 = 50
		bIntegrationPassed &= BasicFireTest::VerifyBasicFireDamage(*this, TEXT("ParallelNear"), Mods,
			100.0f, 7, 0, 50.0f, Fire);

		// 원거리에서는 중앙 기본탄만 적중해야 한다.
		// 추가 탄환이 빗나가더라도 기본 피해량은 유지한다.
		bIntegrationPassed &= BasicFireTest::VerifyBasicFireDamage(*this, TEXT("ParallelFar"),
			Mods, 500.0f, 7, 6, 20.0f, Fire);

		// 공격력 증가와 병렬 총열의 조합을 검증한다.
		// 기본탄 36 + 추가 탄환 9 × 6 = 90
		Mods.DamageMultiplier = 1.8f;

		bIntegrationPassed &= BasicFireTest::VerifyBasicFireDamage(*this, TEXT("ParallelDamageCombo"), Mods,
			100.0f, 7, 0, 90.0f, Fire);

		// 병렬 총열 B-1 고정형과 B-2 성장형의 전투 효율을 비교한다.
		// 각 실험은 3개 강화 단계와 6개 측정 거리를 사용한다.
		// B-1 18개와 B-2 18개를 합산하여 총 36개 조건을 검증한다.
		for (int32 Rank = 1; Rank <= 3; ++Rank)
		{
			// B-1: 모든 강화 단계에서 추가 탄환 피해 배율 25% 유지.
			bIntegrationPassed &= BasicFireTest::VerifyParallelBarrelsVariantB(*this, Rank,
				BasicFireTest::ParallelBarrelsB1, Fire);

			// B-2: 강화 단계별 추가 탄환 피해 배율 20%, 25%, 30% 적용.
			bIntegrationPassed &= BasicFireTest::VerifyParallelBarrelsVariantB(*this, Rank,
				BasicFireTest::ParallelBarrelsB2, Fire);

			// 실제 DT_WeaponMod의 강화 단계별 설정을 검증한다.
			// B-2 채택 수치를 기대값으로 사용하되
			// 실제 데이터테이블의 값을 변경하지 않고 발사한다.
			bIntegrationPassed &= BasicFireTest::VerifyParallelBarrelsVariantB(*this, Rank,
				BasicFireTest::ParallelBarrelsB2, Fire, BasicFireTest::EParallelBarrelsSource::GameData);
		}

		if (!bIntegrationPassed)
		{
			return false;
		}
	}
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
	{
		// 첫 번째 탄환 계산은 성공하지만
		// 두 번째 탄환 계산에서 오버플로가 발생하도록 구성한다.
		FWeaponMods Mods;

		Mods.ExtraProjectiles = 2;
		Mods.SpreadAngle = 0.0f;
		Mods.DamageMultiplier = 1.8f;

		// 유한한 최댓값을 사용하여 입력 검증은 통과시키고
		// 추가 탄환 피해량의 곱셈에서 실패를 유도한다.
		Mods.ExtraDamageMultiplier = std::numeric_limits<float>::max();

		float ProjectileDamage = 0.0f;

		// 기본탄은 정상적으로 계산되어야 한다.
		if (!TestTrue(TEXT("첫 번째 기본탄 피해량 계산 성공"),
			Mods.TryGetProjectileDamage(0, 36.0f, ProjectileDamage)))
		{
			return false;
		}

		if (!TestEqual(TEXT("첫 번째 기본탄 피해량"), ProjectileDamage, 36.0f))
		{
			return false;
		}

		// 추가 탄환은 피해량 오버플로로 계산에 실패해야 한다.
		if (!TestFalse(TEXT("두 번째 추가 탄환 피해량 계산 실패"),
			Mods.TryGetProjectileDamage(1, 36.0f, ProjectileDamage)))
		{
			return false;
		}

		// 계산 도중 실패하더라도 개조 탄환은 생성되지 않고
		// 개조 이전의 기본 공격 1발만 발사되어야 한다.
		if (!BasicFireTest::VerifyBasicFireDamage(*this, TEXT("LateDamageFailure"), Mods, 100.0f, 1,
			0, 20.0f, &UGA_BasicFire::FireWithWeaponMods))
		{
			return false;
		}
	}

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

	// 7. 피해량이 0인 투사체의 직접 생성을 차단한다.
	// 무기 개조 계산을 우회하여 서브시스템 자체의 검증을 확인한다.
	{
		FProjectileSpawnParams InvalidDamage = Params;
		InvalidDamage.Damage = 0.0f;

		bPassed &= TestFalse(TEXT("피해량 0인 투사체 생성 차단"),Subsystem->SpawnProjectile(InvalidDamage));
	}

	// 8. 음수 피해량을 가진 투사체의 생성을 차단한다.
	{
		FProjectileSpawnParams NegativeDamage = Params;
		NegativeDamage.Damage = -1.0f;

		bPassed &= TestFalse(TEXT("음수 피해량 투사체 생성 차단"),Subsystem->SpawnProjectile(NegativeDamage));
	}

	// 9. 음수 관통 횟수를 가진 투사체의 생성을 차단한다.
	{
		FProjectileSpawnParams InvalidPierce = Params;
		InvalidPierce.PierceCount = -1;

		bPassed &= TestFalse(TEXT("음수 관통 횟수 투사체 생성 차단"),Subsystem->SpawnProjectile(InvalidPierce));
	}

	// 발사 실패 시 잘못된 투사체가 추가되지 않아야 한다.
	bPassed &= TestEqual(TEXT("발사 실패 시 투사체 수 유지"), Subsystem->GetActiveProjectileCount(), Before);

	AddInfo(FString::Printf(TEXT("[BasicFireFallback] FallbackCases=5 | RejectedCases=5 | Passed=%s"),
		bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireGASSingleHitTest,"ProjectYakuza.Growth.BasicFire.GASSingleHit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireGASSingleHitTest::RunTest(const FString& Parameters)
{
	// 기본 공격 1발이 실제 GAS 체력을 20 감소시키는지 검증한다.
	return BasicFireTest::VerifyGASDamage(*this,1,20.0f);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireGASMultiHitTest,"ProjectYakuza.Growth.BasicFire.GASMultiHit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireGASMultiHitTest::RunTest(const FString& Parameters)
{
	// 병렬 총열 III의 발당 피해량을 기준으로
	// 7발이 동일한 프레임에 적중했을 때 피해 누적을 검증한다.
	return BasicFireTest::VerifyGASDamage(*this,7,6.6f);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireMassSingleHitTest,"ProjectYakuza.Growth.BasicFire.MassSingleHit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireMassSingleHitTest::RunTest(const FString& Parameters)
{
	// 기본 공격 1발이 Mass 적의 체력을 20 감소시키는지 검증한다.
	return BasicFireTest::VerifyMassDamage(*this,1,20.0f);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireMassMultiHitTest,"ProjectYakuza.Growth.BasicFire.MassMultiHit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireMassMultiHitTest::RunTest(const FString& Parameters)
{
	// 병렬 총열 III의 발당 피해량을 적용한다.
	// 동일한 Mass 적에게 7발이 같은 Tick에 적중했을 때
	// 모든 투사체의 피해가 누적되는지 검증한다.
	return BasicFireTest::VerifyMassDamage(*this,7,6.6f);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireParallelBarrelsRank1Test,"ProjectYakuza.Growth.BasicFire.ParallelBarrelsRank1",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireParallelBarrelsRank1Test::RunTest(const FString& Parameters)
{
	// 병렬 총열 1단계의 거리별 적중률 및 피해량 검증
	return BasicFireTest::VerifyParallelBarrelsRank(*this,1);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireParallelBarrelsRank2Test,"ProjectYakuza.Growth.BasicFire.ParallelBarrelsRank2",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireParallelBarrelsRank2Test::RunTest(const FString& Parameters)
{
	// 병렬 총열 2단계의 거리별 적중률 및 피해량 검증
	return BasicFireTest::VerifyParallelBarrelsRank(*this,2);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireParallelBarrelsRank3Test,"ProjectYakuza.Growth.BasicFire.ParallelBarrelsRank3",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireParallelBarrelsRank3Test::RunTest(const FString& Parameters)
{
	// 병렬 총열 3단계의 거리별 적중률 및 피해량 검증
	return BasicFireTest::VerifyParallelBarrelsRank(*this,3);
}

#endif // WITH_EDITOR

#endif // WITH_DEV_AUTOMATION_TESTS
