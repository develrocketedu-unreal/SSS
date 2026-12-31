#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Growth/AugmentTypes.h"
#include "Misc/AutomationTest.h"

class UCurveTable;
class UDataTable;
class UGrowthComponent;
class UAbilitySystemComponent;

namespace AugmentTest
{
    FAugmentRow MakeNormal(EAugmentGrade Grade);
    FAugmentRow MakeFallback();
    void AddGradeCurve(UCurveTable* Table, FName RowName, float Weight);

#if WITH_EDITOR
    FAugmentRow MakeValidationRow();
    UDataTable* MakeWeaponModTable();
    bool VerifyValidation(FAutomationTestBase& Test, const TCHAR* CaseName, const FAugmentRow& Row,
        EDataValidationResult ExpectedResult, uint32 ExpectedErrors, const TCHAR* ExpectedMessage = nullptr);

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
        bool Initialize();
        void Cleanup();
    };
#endif // WITH_EDITOR
}

#endif // WITH_DEV_AUTOMATION_TESTS
