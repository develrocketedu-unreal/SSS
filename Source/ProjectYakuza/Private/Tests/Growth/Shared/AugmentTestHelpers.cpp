#include "AugmentTestHelpers.h"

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
#include "AbilitySystemComponent.h"
#include "GameFramework/Actor.h"
#include "GrowthTestHelpers.h"
#endif

// 증강 자동화 테스트에서만 사용하는 임시 데이터 생성 함수.
// 실제 게임의 데이터테이블 및 에셋은 변경하지 않는다.
namespace AugmentTest
{
    /**
     * 지정된 등급의 일반 증강 데이터를 생성한다.
     */
    FAugmentRow MakeNormal(EAugmentGrade Grade)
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
    FAugmentRow MakeValidationRow()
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
    UDataTable* MakeWeaponModTable()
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
    bool VerifyValidation(FAutomationTestBase& Test,const TCHAR* CaseName,const FAugmentRow& Row,EDataValidationResult ExpectedResult,
        uint32 ExpectedErrors,const TCHAR* ExpectedMessage)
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

    bool FPassiveTestContext::Initialize()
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
    void FPassiveTestContext::Cleanup()
    {
        if (World)
        {
            GrowthTest::DestroyTestWorld(World);
            World = nullptr;
        }
    }

#endif // WITH_EDITOR

    /**
     * 후보 보충 검증용 대체 보상 데이터를 생성한다.
     *
     * 실제 효과 적용은 이번 테스트의 범위에 포함하지 않는다.
     * 기본 GameplayEffect의 Instant 정책을 활용한다.
     */
    FAugmentRow MakeFallback()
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
    void AddGradeCurve(UCurveTable* Table,FName RowName,float Weight)
    {
        FRichCurve& Curve = Table->AddRichCurve(RowName);

        Curve.AddKey(1.0f, Weight);
    }
}

#endif // WITH_DEV_AUTOMATION_TESTS
