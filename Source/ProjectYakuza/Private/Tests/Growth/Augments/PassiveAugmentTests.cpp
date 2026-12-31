#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Tests/Growth/Shared/AugmentTestHelpers.h"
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

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
