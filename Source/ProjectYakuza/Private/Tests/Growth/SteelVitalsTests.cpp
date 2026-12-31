#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
// 액티브 스킬 통합 전후의 공용 테스트 도우미 위치를 모두 지원한다.
#if __has_include("Tests/Growth/Shared/GrowthTestHelpers.h")
#include "Tests/Growth/Shared/GrowthTestHelpers.h"
#else
#include "GrowthTestHelpers.h"
#endif
#include "Growth/UI/PlayerVitalsWidget.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "Character/ProjectYakuzaCharacter.h"
#include "Components/ProgressBar.h"
#include "Components/TextBlock.h"
#include "Engine/World.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSteelVitalsGASTest,
    "ProjectYakuza.Growth.Vitals.SteelGAS",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FSteelVitalsGASTest::RunTest(const FString&)
{
    // 기존 테스트와 동일한 플레이어 BP와 GAS를 사용한다.
    UWorld* World=GrowthTest::CreateTestWorld();
    if(!TestNotNull(TEXT("World"),World)) return false;
    ON_SCOPE_EXIT { GrowthTest::DestroyTestWorld(World); };
    auto* Class=LoadClass<AProjectYakuzaCharacter>(nullptr,
        TEXT("/Game/Game/Characters/BP_WraithCharacter.BP_WraithCharacter_C"));
    if(!TestNotNull(TEXT("Player BP"),Class)) return false;
    auto* Player=World->SpawnActor<AProjectYakuzaCharacter>(Class);
    if(!TestNotNull(TEXT("Player"),Player)) return false;
    auto* ASC=Player->GetAbilitySystemComponent();
    if(!TestNotNull(TEXT("ASC"),ASC)) return false;
    auto* WidgetClass=LoadClass<UPlayerVitalsWidget>(nullptr,
        TEXT("/Game/Game/Gameplay/Growth/UI/WBP_PlayerVitals.WBP_PlayerVitals_C"));
    if(!TestNotNull(TEXT("Vitals BP"),WidgetClass)) return false;
    TStrongObjectPtr<UPlayerVitalsWidget> View(NewObject<UPlayerVitalsWidget>(World,WidgetClass));
    View->Initialize();
    View->NativeConstruct();
    ON_SCOPE_EXIT { View->NativeDestruct(); };
    auto SetHP=[&](float V){ASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(),V);};
    ASC->SetNumericAttributeBase(UBaseAttributeSet::GetMaxHealthAttribute(),200.f);
    SetHP(150);
    View->BindAttributes(Player);
    if (!TestNotNull(TEXT("Health binding"), View->HealthFill.Get()) ||
        !TestNotNull(TEXT("Value binding"), View->HealthValue.Get()) ||
        !TestNotNull(TEXT("Q binding"), View->SlotState0.Get())) return false;
    TestEqual(TEXT("Initial"), View->HealthFill->GetPercent(), .75f);
    SetHP(100);
    TestEqual(TEXT("Damage"), View->HealthFill->GetPercent(), .5f);
    SetHP(150);
    TestEqual(TEXT("Heal"), View->HealthFill->GetPercent(), .75f);
    TestTrue(TEXT("Initial lock"), View->SlotState0->GetText().EqualTo(View->LockedText));
    View->SetSlotState(View->SlotState0, true, 3);
    TestEqual(TEXT("Remaining"), View->SlotState0->GetText().ToString(), FString(TEXT("3")));
    View->SetSlotState(View->SlotState0, true, 0);
    TestTrue(TEXT("Ready"), View->SlotState0->GetText().EqualTo(View->ReadyText));
    View->BindAttributes(nullptr);
    SetHP(90);
    TestTrue(TEXT("Disconnected"), !View->BoundASC.IsValid() && !View->GrowthSource.IsValid()
        && !View->CommitHandle.IsValid() && !View->RemovalHandle.IsValid() && !View->CooldownTimer.IsValid());
    TestTrue(TEXT("Reset lock"), View->SlotState0->GetText().EqualTo(View->LockedText));
    TestTrue(TEXT("No stale HUD"), View->GetVisibility() == ESlateVisibility::Collapsed);
    TestEqual(TEXT("Reset HP"), View->HealthFill->GetPercent(), 0.f);
    return true;
}
#endif

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Editor.h"
#include "Tests/AutomationCommon.h"
#include "Tests/AutomationEditorCommon.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "GameFramework/PlayerController.h"
#include "AbilitySystemGlobals.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SViewport.h"
#include "ImageUtils.h"
#include "Components/Button.h"
#include "Growth/UI/AugmentSelectionWidget.h"
#include "Growth/GrowthComponent.h"
#include "Growth/UI/AugmentCardWidget.h"
#include "Misc/FileHelper.h"
#include "Misc/CommandLine.h"

// 명시적으로 요청한 그래픽 테스트에서만 PIE 게임 영역을 저장한다.
DEFINE_LATENT_AUTOMATION_COMMAND_THREE_PARAMETER(FCaptureVitalsViewport, FAutomationTestBase*, Test, FString, Label, float, NextRatio);
bool FCaptureVitalsViewport::Update()
{
    UWorld* World = GEditor->PlayWorld;
    UGameViewportClient* Client = World ? World->GetGameViewport() : nullptr;
    TSharedPtr<SViewport> Viewport = Client ? Client->GetGameViewportWidget() : nullptr;
    TArray<FColor> Pixels;
    FIntVector Size = FIntVector::ZeroValue;
    if (!Viewport || !FSlateApplication::Get().TakeScreenshot(Viewport.ToSharedRef(), Pixels, Size)
        || Size.X < 1 || Size.Y < 1 || Pixels.Num() != Size.X * Size.Y)
    {
        Test->AddError(TEXT("Failed to capture the PIE game viewport."));
        return true;
    }

    // 렌더 타깃의 미사용 알파가 뷰어에서 투명하게 보이지 않도록 한다.
    for (FColor& Pixel : Pixels) Pixel.A = 255;
    TArray64<uint8> Bytes;
    FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Bytes);
    const FString Path = FPaths::ProjectSavedDir() / (Label + TEXT(".png"));
    Test->TestTrue(TEXT("Saved viewport PNG"), !Bytes.IsEmpty() && FFileHelper::SaveArrayToFile(Bytes, *Path));
    TArray<UUserWidget*> Views;
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Views, UPlayerVitalsWidget::StaticClass(), true);
    if (!Test->TestEqual(TEXT("Single combat HUD"), Views.Num(), 1)) return true;
    auto* V = CastChecked<UPlayerVitalsWidget>(Views[0]);
    auto* Growth = V->GrowthSource.Get();
    if (!Test->TestNotNull(TEXT("Live growth source"), Growth)) return true;
    if (Label == TEXT("VitalsPIE"))
    {
        Growth->TryAddXP(Growth->GetRequiredXP() / 2);
        Test->TestTrue(TEXT("XP event"), Growth->GetXP() > 0);
    }
    if (Label == TEXT("VitalsReady"))
    {
        Growth->TryAddXP(Growth->GetRequiredXP() - Growth->GetXP());
        Test->TestTrue(TEXT("Level choice"), Growth->GetPendingChoices() > 0);
    }
    if (Label == TEXT("VitalsCards"))
    {
        TArray<UUserWidget*> Cards;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Cards, UAugmentCardWidget::StaticClass(), false);
        if (!Test->TestEqual(TEXT("Three augment cards"), Cards.Num(), 3)) return true;
        TArray<UUserWidget*> Panels;
        UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Panels, UAugmentSelectionWidget::StaticClass(), true);
        if (!Test->TestEqual(TEXT("Selection panel"), Panels.Num(), 1)) return true;
        auto* Button = Cast<UButton>(Panels[0]->GetWidgetFromName(TEXT("ConfirmButton")));
        if (!Test->TestNotNull(TEXT("Confirmation button"), Button)) return true;
        // 무작위 후보 중 패시브를 우선 선택하고 별도 확정 전에는 소비되지 않는지 확인한다.
        auto* Chosen = CastChecked<UAugmentCardWidget>(Cards[0]);
        for (auto* Card : Cards)
        {
            auto* Candidate = CastChecked<UAugmentCardWidget>(Card);
            if (Candidate->GetCardData().Kind == EAugmentKind::Passive) { Chosen = Candidate; break; }
        }
        const auto Data = Chosen->GetCardData();
        Chosen->RequestSelection();
        Test->TestEqual(TEXT("Preview preserves choice"), Growth->GetPendingChoices(), 1);
        Test->TestTrue(TEXT("Confirm enabled"), Button->GetIsEnabled());
        Button->OnClicked.Broadcast();
        Test->TestEqual(TEXT("Confirmed choice"), Growth->GetPendingChoices(), 0);
        if (Data.Kind == EAugmentKind::Passive)
        {
            Test->TestEqual(TEXT("Acquired rank"), Growth->GetAugmentRank(Data.Id), 1);
        }
    }
    // 일회성 PIE 세션에서 다음 캡처의 체력을 조절한다. 피해 계산은 실행하지 않는다.
    if (NextRatio > 0.f)
    {
        auto* PC = World->GetFirstPlayerController();
        APawn* Pawn = PC ? PC->GetPawn() : nullptr;
        auto* ASC = Pawn ? UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn) : nullptr;
        if (!Test->TestNotNull(TEXT("Capture ASC"), ASC)) return true;
        const float Target = NextRatio * ASC->GetNumericAttribute(UBaseAttributeSet::GetMaxHealthAttribute());
        ASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(), Target);
        Test->TestTrue(TEXT("Applied capture health"), FMath::IsNearlyEqual(
            ASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute()), Target, 0.01f));
    }
    return true;
}

// 실행 중인 사용자 세션에는 개입하지 않고 TestLevel에서만 검증한다.
DEFINE_LATENT_AUTOMATION_COMMAND_TWO_PARAMETER(FCheckPlayerVitalsPIE, FAutomationTestBase*, Test, double, Deadline);
bool FCheckPlayerVitalsPIE::Update()
{
    UWorld* World = GEditor->PlayWorld;
    auto* PC = World ? World->GetFirstPlayerController() : nullptr;
    APawn* Pawn = PC ? PC->GetPawn() : nullptr;
    if (!Pawn && FPlatformTime::Seconds() < Deadline) return false;
    if (!Test->TestNotNull(TEXT("PIE pawn"), Pawn)) return true;
    TArray<UUserWidget*> Views;
    UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Views, UPlayerVitalsWidget::StaticClass(), true);
    if (!Test->TestEqual(TEXT("One vitals HUD"), Views.Num(), 1)) return true;
    auto* View = CastChecked<UPlayerVitalsWidget>(Views[0]);
    auto* ASC = UAbilitySystemGlobals::GetAbilitySystemComponentFromActor(Pawn);
    Test->TestTrue(TEXT("Local owner"), View->GetOwningPlayer() == PC);
    Test->TestTrue(TEXT("Visible and click-through"), View->GetVisibility() == ESlateVisibility::HitTestInvisible);
    Test->TestTrue(TEXT("Bound to possessed pawn"), ASC && View->BoundASC.Get() == ASC);
    Test->TestTrue(TEXT("Designer health"), View->HealthFill && View->HealthFill->GetPercent() > 0.f);
    Test->TestTrue(TEXT("Four Designer slots"), View->SlotState0 && View->SlotState1 &&
        View->SlotState2 && View->SlotState3);
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPlayerVitalsPIE, "ProjectYakuza.UI.Vitals.TestLevel",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPlayerVitalsPIE::RunTest(const FString&)
{
    if (!GEditor || GEditor->PlayWorld || GEditor->GetEditorWorldContext().World()->GetMapName()!=TEXT("TestLevel"))
    {
        AddError(TEXT("Requires TestLevel with PIE stopped."));
        return false;
    }
    ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
    ADD_LATENT_AUTOMATION_COMMAND(FCheckPlayerVitalsPIE(this, FPlatformTime::Seconds()+30.0));
    if (FParse::Param(FCommandLine::Get(), TEXT("CaptureVitalsHUD")))
    {
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.0f));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureVitalsViewport(this, TEXT("VitalsPIE"), .5f));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureVitalsViewport(this, TEXT("VitalsDamage"), .75f));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureVitalsViewport(this, TEXT("VitalsHeal"), .14f));
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.5f));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureVitalsViewport(this, TEXT("VitalsCritical"), -1.f));
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(.6f));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureVitalsViewport(this, TEXT("VitalsReady"), -1.f));
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.4f));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureVitalsViewport(this, TEXT("VitalsCards"), -1.f));
        ADD_LATENT_AUTOMATION_COMMAND(FWaitLatentCommand(1.5f));
        ADD_LATENT_AUTOMATION_COMMAND(FCaptureVitalsViewport(this, TEXT("VitalsOwned"), -1.f));
    }
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif

// 액티브 스킬 모듈이 포함된 빌드에서만 전투 중 획득·발동·재사용을 검사한다.
#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS && __has_include("Tests/Growth/Shared/GA_ActiveSkillTest.h")
#include "Tests/Growth/Shared/GA_ActiveSkillTest.h"
#include "Tests/Growth/Shared/AugmentTestHelpers.h"
#include "AbilitySystem/ProjectGameplayTags.h"
#include "Combat/Wave/CombatManager.h"
#include "Engine/DataTable.h"
#include "EngineUtils.h"
#include "GameplayEffect.h"
#include "UObject/UnrealType.h"

// 운영 DT, 클래스 기본값, 플레이어 저장 데이터에는 기록하지 않는다.
class FVerifyCombatHUD final : public IAutomationLatentCommand
{
public:
	explicit FVerifyCombatHUD(FAutomationTestBase* InTest) : Test(InTest) {}

	virtual bool Update() override
	{
		UWorld* World = GEditor->PlayWorld;
		if (FPlatformTime::Seconds() > Deadline) return Fail(TEXT("Timed out waiting for combat or cooldown"));
		if (!World) return false;
		TActorIterator<ACombatManager> Manager(World);
		if (!Manager) return false;
		if (Manager->GetCombatState() == ECombatRunState::Failed) return Fail(Manager->GetFailureReason());
		if (Manager->GetCombatState() != ECombatRunState::Running || Manager->GetElapsedCombatTime() <= 0.f)
		{
			return false;
		}

		if (!View.IsValid())
		{
			if (Manager->GetAliveEnemyCount() < 1) return false;
			TArray<UUserWidget*> Widgets;
			UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, Widgets, UPlayerVitalsWidget::StaticClass(), true);
			if (Widgets.Num() != 1) return Fail(TEXT("Combat HUD count is not one"));
			View = CastChecked<UPlayerVitalsWidget>(Widgets[0]);
			Test->AddInfo(FString::Printf(TEXT("Wave=%d Alive=%d"), Manager->GetCurrentWaveNumber(),
				Manager->GetAliveEnemyCount()));
		}

		auto* Growth = View->GrowthSource.Get();
		auto* ASC = View->BoundASC.Get();
		if (!Growth || !ASC) return Fail(TEXT("Missing player GAS or growth"));
		if (Phase == 0)
		{
			if (!Equip(*Growth, *ASC)) return Fail(TEXT("Test skill setup failed"));
			++Phase;
			return false;
		}

		auto* Skill = Ability.Get();
		if (!Skill || !Label.IsValid()) return Fail(TEXT("Lost ability or slot"));
		const FGameplayTag Tag = ProjectGameplayTags::Cooldown_Test_SelfDamage;
		if (Phase == 1)
		{
			Capture(TEXT("HUD-Equipped"));
			if (!Growth->TryActivateActiveSlot(Index) || Skill->ExecutionCount != 1 ||
				!ASC->HasMatchingGameplayTag(Tag)) return Fail(TEXT("No actual cooldown after commit"));
			if (Growth->TryActivateActiveSlot(Index) || Skill->ExecutionCount != 1)
				return Fail(TEXT("Duplicate cast during cooldown"));
			++Phase;
			return false;
		}
		if (Phase == 2 && ASC->HasMatchingGameplayTag(Tag))
		{
			const int32 Value = FCString::Atoi(*Label->GetText().ToString());
			if (Value <= 0) return Fail(TEXT("Active cooldown is not visible"));
			if (Value != LastValue)
			{
				Test->AddInfo(FString::Printf(TEXT("Cooldown=%d"), Value));
				if (LastValue && Value > LastValue) return Fail(TEXT("Unexpected duration increase"));
				if (!LastValue) Capture(TEXT("HUD-Cooldown"));
				LastValue = Value;
				++Samples;
			}
			return false;
		}
		if (!Label->GetText().EqualTo(View->ReadyText) || View->CooldownTimer.IsValid())
			return false;

		if (Phase == 2)
		{
			if (Samples < 2) return Fail(TEXT("Expected multiple cooldown values"));
			Capture(TEXT("HUD-Ready"));
			if (!Growth->TryActivateActiveSlot(Index) || Skill->ExecutionCount != 2 ||
				!ASC->HasMatchingGameplayTag(Tag)) return Fail(TEXT("Recast after expiry failed"));
			// 자연 만료와 별도로 조기 제거 시 대기 없이 준비 상태가 복원되는지 확인한다.
			ASC->RemoveActiveEffectsWithGrantedTags(FGameplayTagContainer(Tag));
			RemovedAt = World->GetTimeSeconds();
			++Phase;
			return false;
		}
		Test->TestFalse(TEXT("No stale tag"), ASC->HasMatchingGameplayTag(Tag));
		Test->TestTrue(TEXT("Early removal refreshed before natural expiry"),
			World->GetTimeSeconds() - RemovedAt < 1.f);
		Test->AddInfo(TEXT("READY -> countdown -> READY, recast and early removal verified"));
		return true;
	}

private:
	bool Fail(const FString& Reason)
	{
		Test->AddError(FString::Printf(TEXT("Combat HUD step %d: %s"), Phase, *Reason));
		return true;
	}

	void Capture(const TCHAR* Name)
	{
		if (FParse::Param(FCommandLine::Get(), TEXT("CaptureVitalsHUD")))
		{
			FCaptureVitalsViewport(Test, FString(Name), -1.f).Update();
		}
	}

	bool Equip(UGrowthComponent& Growth, UAbilitySystemComponent& ASC)
	{
		if (!Growth.AugmentTable || Growth.PendingChoices != 0) return false;
		auto* GE = LoadClass<UGameplayEffect>(nullptr,
			TEXT("/Game/Game/AbilitySystem/Effects/GE_CommonCooldown.GE_CommonCooldown_C"));
		if (!GE) return false;
		Growth.AugmentTable = DuplicateObject<UDataTable>(Growth.AugmentTable.Get(), &Growth);
		if (!Growth.AugmentTable) return false;
		const FName Id(TEXT("HUDCooldownTest"));
		FAugmentRow Row = AugmentTest::MakeValidationRow();
		Row.Kind = EAugmentKind::Active;
		Row.AbilityClass = UGA_ActiveSkillTest::StaticClass();
		Row.MaxRank = 3;
		Growth.AugmentTable->AddRow(Id, Row);
		Growth.CurrentOffers = {Id, FName(TEXT("CandidateB")), FName(TEXT("CandidateC"))};
		Growth.PendingChoices = 1;
		if (!Growth.TrySelectAugment(Id)) return false;

		Index = Growth.FindActiveSlot(Id);
		UTextBlock* Labels[] = {View->SlotState0, View->SlotState1, View->SlotState2, View->SlotState3};
		if (Index < 0 || Index >= UE_ARRAY_COUNT(Labels)) return false;
		for (int32 I = 0; I < UE_ARRAY_COUNT(Labels); ++I)
		{
			if (!Labels[I] || !Labels[I]->GetText().EqualTo(I == Index ? View->ReadyText : View->LockedText))
				return false;
		}
		Label = Labels[Index];
		int32 Rank = 0;
		const auto Handle = Growth.GetEquippedSkillHandle(Index, Rank);
		if (Rank != 1 || Handle != Growth.GrantedAbilities.FindRef(Id)) return false;
		auto* Spec = ASC.FindAbilitySpecFromHandle(Handle);
		auto* Skill = Spec ? Cast<UGA_ActiveSkillTest>(Spec->GetPrimaryInstance()) : nullptr;
		if (!Skill) return false;

		// 공용 테스트 GA의 이 인스턴스에만 에디터 노출 쿨다운 설정을 적용한다.
		auto* Duration = FindFProperty<FStructProperty>(Skill->GetClass(), TEXT("CooldownDuration"));
		auto* Tags = FindFProperty<FStructProperty>(Skill->GetClass(), TEXT("CooldownTags"));
		auto* Effect = FindFProperty<FClassProperty>(Skill->GetClass(), TEXT("CooldownGameplayEffectClass"));
		if (!Duration || Duration->Struct != FScalableFloat::StaticStruct() ||
			!Tags || Tags->Struct != FGameplayTagContainer::StaticStruct() || !Effect ||
			!GE->IsChildOf(Effect->MetaClass)) return false;
		*Duration->ContainerPtrToValuePtr<FScalableFloat>(Skill) = FScalableFloat(3.5f);
		Tags->ContainerPtrToValuePtr<FGameplayTagContainer>(Skill)->AddTag(ProjectGameplayTags::Cooldown_Test_SelfDamage);
		Effect->SetObjectPropertyValue_InContainer(Skill, GE);
		Skill->bUseParentActivation = true;
		Ability = Skill;
		Test->AddInfo(FString::Printf(TEXT("Equipped slot=%d rank=%d"), Index, Rank));
		return true;
	}

	FAutomationTestBase* Test;
	TWeakObjectPtr<UPlayerVitalsWidget> View;
	TWeakObjectPtr<UGA_ActiveSkillTest> Ability;
	TWeakObjectPtr<UTextBlock> Label;
	double Deadline = FPlatformTime::Seconds() + 45.;
	double RemovedAt = 0.;
	int32 Index = INDEX_NONE;
	int32 Phase = 0;
	int32 LastValue = 0;
	int32 Samples = 0;
};

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FCombatHUDCooldownPIE, "ProjectYakuza.UI.Vitals.CombatCooldown",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FCombatHUDCooldownPIE::RunTest(const FString&)
{
	if (!GEditor || GEditor->PlayWorld || !GEditor->GetEditorWorldContext().World() ||
		GEditor->GetEditorWorldContext().World()->GetMapName() != TEXT("TestLevel"))
	{
		AddError(TEXT("Requires TestLevel with PIE stopped"));
		return false;
	}
	ADD_LATENT_AUTOMATION_COMMAND(FStartPIECommand(false));
	ADD_LATENT_AUTOMATION_COMMAND(FVerifyCombatHUD(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}
#endif
