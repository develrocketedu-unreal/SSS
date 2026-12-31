#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Tests/Growth/Shared/AugmentTestHelpers.h"
#include "Misc/AutomationTest.h"
#include "Growth/GrowthComponent.h"
#include "Engine/DataTable.h"
#include "Engine/CurveTable.h"
#include "UObject/StrongObjectPtr.h"
#include "Curves/RichCurve.h"
#include "AbilitySystemComponent.h"
#include "GameplayAbilitySpec.h"
#include "Misc/ScopeExit.h"
#include "Tests/Growth/Shared/GA_ActiveSkillTest.h"
#include "AbilitySystem/ProjectGameplayTags.h"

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
        TEXT("AimInvalidConfig"),

        // 실제 장착 슬롯을 통한 조준 입력 처리 검증
        TEXT("InputStart"),
        TEXT("InputToggle"),
        TEXT("InputConfirm"),
        TEXT("InputDuplicate"),
        TEXT("InputCancel"),
        TEXT("InputEmpty"),
        TEXT("InputInvalid"),
        TEXT("InputOtherSlot"),
        TEXT("InputSelecting"),
        TEXT("InputReactivation")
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

    if (!TestNotNull(TEXT("등록된 AbilitySpec 확인"), Spec))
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

    // 슬롯 입력 테스트는 기존에 지급한 액티브 증강과
    // 실제 무작위 배정 결과를 그대로 재사용한다.
    if (Parameters.StartsWith(TEXT("Input")))
    {
        UGA_ActiveSkillTest* OtherAbility = nullptr;
        int32 OtherSlotIndex = INDEX_NONE;

        // 다른 슬롯 입력 검증에서만 두 번째 스킬을 지급한다.
        if (Parameters == TEXT("InputOtherSlot"))
        {
            const FName OtherId(TEXT("TestActiveSecondary"));

            FAugmentRow OtherRow = Row;

            // 동일 GA 클래스 중복 지급 제한을 준수한다.
            OtherRow.AbilityClass = UGA_ActiveSkillSecondaryTest::StaticClass();

            Growth->AugmentTable->AddRow(OtherId, OtherRow);

            // 실제 레벨업 이후 새로운 증강 선택 상황을 재현한다.
            Growth->PendingChoices = 1;

            Growth->CurrentOffers =
            {
                OtherId,
                FName(TEXT("TestCandidateD")),
                FName(TEXT("TestCandidateE"))
            };

            if (!TestTrue(TEXT("두 번째 액티브 증강 획득"), Growth->TrySelectAugment(OtherId)))
            {
                return false;
            }

            // 두 번째 스킬이 배정된 실제 슬롯을 조회한다.
            OtherSlotIndex = Growth->FindActiveSlot(OtherId);

            if (!TestTrue(TEXT("서로 다른 슬롯 배정"), Growth->ActiveSlots.IsValidIndex(OtherSlotIndex)
                && OtherSlotIndex != SlotIndex))
            {
                return false;
            }

            const FGameplayAbilitySpecHandle OtherHandle = Growth->GrantedAbilities.FindRef(OtherId);

            FGameplayAbilitySpec* OtherSpec = ASC->FindAbilitySpecFromHandle(OtherHandle);

            if (!TestNotNull(TEXT("두 번째 AbilitySpec 조회"), OtherSpec))
            {
                return false;
            }

            OtherAbility = Cast<UGA_ActiveSkillTest>(OtherSpec->GetPrimaryInstance());

            if (!TestNotNull(TEXT("두 번째 GA 인스턴스 조회"), OtherAbility))
            {
                return false;
            }
        }

        // 증강을 선택하는 도중 액티브 스킬 입력이
        // 처리되지 않는지 검증한다.
        if (Parameters == TEXT("InputSelecting"))
        {
            Growth->bSelectingAugment = true;

            Growth->HandleActiveSkillInput(SlotIndex);

            Growth->bSelectingAugment = false;

            TestEqual(TEXT("증강 선택 중 신규 발동 차단"), TestAbility->ActivationCount, 0);

            TestFalse(TEXT("증강 선택 중 GA 비활성 유지"), TestAbility->IsActive());
        }

        // 기존 friend 테스트에서만 private 선택 상태를 변경한다.
        // 헬퍼는 전달받은 콜백을 통해 선택 상태를 재현한다.
        const auto SetSelecting = [Growth](bool bSelecting)
        {
            Growth->bSelectingAugment = bSelecting;
        };

        // 기존 테스트 환경과 실제 지급된 GA를 전달한다.
        const bool bPassed = AugmentTest::RunActiveSkillInputTest(*this, Parameters, Context, TestAbility, SlotIndex,
            OtherAbility, OtherSlotIndex, SetSelecting);

        return bPassed && !HasAnyErrors();
    }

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

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
