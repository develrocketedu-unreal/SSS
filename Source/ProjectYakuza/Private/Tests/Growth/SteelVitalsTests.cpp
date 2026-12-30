#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "GrowthTestHelpers.h"
#include "Growth/UI/PlayerVitalsWidget.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "Character/ProjectYakuzaCharacter.h"
#include "Engine/Texture2D.h"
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
    if(!TestNotNull(TEXT("PNG texture"),View->Frame.Get())) return false;
    TestEqual(TEXT("Frame width"),View->Frame->GetSizeX(),2172);
    TestEqual(TEXT("Frame height"),View->Frame->GetSizeY(),724);
    auto SetHP=[&](float V){ASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(),V);};
    ASC->SetNumericAttributeBase(UBaseAttributeSet::GetMaxHealthAttribute(),200.f);
    SetHP(150);
    View->BindAttributes(Player);
    TestEqual(TEXT("Initial"),View->HP,150.f);
    TestEqual(TEXT("No initial flash"),View->OldRatio,.75f);
    SetHP(100);
    TestEqual(TEXT("Damage"),View->HP,100.f);
    TestEqual(TEXT("Damage trail start"),View->OldRatio,.75f);
    SetHP(150);
    TestEqual(TEXT("Heal start"),View->OldRatio,.5f);
    SetHP(28);
    TestEqual(TEXT("Critical ratio"),View->HP/View->Cap,.14f);
    View->BindAttributes(nullptr);
    SetHP(90);
    TestEqual(TEXT("Disconnected"),View->Cap,0.f);
    return true;
}
#endif

#if WITH_EDITOR && WITH_DEV_AUTOMATION_TESTS
#include "Editor.h"
#include "Tests/AutomationEditorCommon.h"
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "GameFramework/PlayerController.h"
#include "AbilitySystemGlobals.h"
#include "Engine/Engine.h"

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
    Test->TestTrue(TEXT("Frame and initial health"), View->Frame && View->Cap > 0.f);
    Test->AddInfo(FString::Printf(TEXT("PIE %s %s HP %.1f/%.1f"), *Pawn->GetName(), *View->GetName(), View->HP, View->Cap));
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
    ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
    return true;
}
#endif
