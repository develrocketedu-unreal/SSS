#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/Abilities/GA_Dodge.h"
#include "AbilitySystem/ProjectGameplayTags.h"
#include "AbilitySystemComponent.h"
#include "GameplayAbilitySpec.h"
#include "GameplayEffect.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Tests/Growth/Shared/GrowthTestHelpers.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FSharedCooldownTest, "ProjectYakuza.Abilities.SharedCooldown",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FSharedCooldownTest::RunTest(const FString& Parameters)
{
	UClass* DodgeClass = LoadClass<UGA_Dodge>(nullptr,
		TEXT("/Game/Game/AbilitySystem/Abilities/GA_Dodge_Player.GA_Dodge_Player_C"));
	UClass* CommonEffect = LoadClass<UGameplayEffect>(nullptr,
		TEXT("/Game/Game/AbilitySystem/Effects/GE_CommonCooldown.GE_CommonCooldown_C"));
	if (!TestNotNull(TEXT("Dodge ability"), DodgeClass) || !TestNotNull(TEXT("Shared cooldown GE"), CommonEffect))
	{
		return false;
	}

	UWorld* World = GrowthTest::CreateTestWorld();
	ON_SCOPE_EXIT { GrowthTest::DestroyTestWorld(World); };
	AActor* Owner = World ? World->SpawnActor<AActor>() : nullptr;
	if (!TestNotNull(TEXT("Test owner"), Owner))
	{
		return false;
	}
	auto* ASC = NewObject<UAbilitySystemComponent>(Owner);
	ASC->RegisterComponent();
	ASC->InitAbilityActorInfo(Owner, Owner);
	const auto Handle = ASC->GiveAbility(FGameplayAbilitySpec(DodgeClass, 1));
	const auto* Info = ASC->AbilityActorInfo.Get();
	const auto* Spec = ASC->FindAbilitySpecFromHandle(Handle);
	UGameplayAbility* Dodge = Spec ? Spec->GetPrimaryInstance() : nullptr;
	if (!TestNotNull(TEXT("Dodge instance"), Dodge))
	{
		return false;
	}
	TestTrue(TEXT("Dodge uses common GE"), Dodge->GetCooldownGameplayEffect() == CommonEffect->GetDefaultObject());

	// 다른 스킬이 같은 GE에 별도 시간을 지정한 상태에서 실제 회피 쿨다운을 커밋한다.
	const auto Other = ASC->MakeOutgoingSpec(CommonEffect, 1.f, ASC->MakeEffectContext());
	if (!Other.IsValid())
	{
		return false;
	}
	Other.Data->SetSetByCallerMagnitude(ProjectGameplayTags::Data_Cooldown, 5.f);
	Other.Data->DynamicGrantedTags.AddTag(ProjectGameplayTags::Cooldown_Test_SelfDamage);
	const auto OtherHandle = ASC->ApplyGameplayEffectSpecToSelf(*Other.Data.Get());
	TestTrue(TEXT("Other cooldown active"), OtherHandle.IsValid());
	TestTrue(TEXT("Other tag permits dodge"), Dodge->CheckCooldown(Handle, Info));
	TestTrue(TEXT("Commit dodge"), Dodge->CommitAbilityCooldown(Handle, Info, {}, false));
	TestTrue(TEXT("Dodge tag granted"), ASC->HasMatchingGameplayTag(ProjectGameplayTags::Cooldown_Dodge));
	TestFalse(TEXT("Repeated dodge blocked"), Dodge->CheckCooldown(Handle, Info));
	const float Remaining = Dodge->GetCooldownTimeRemaining(Info);
	TestTrue(TEXT("Dodge has a positive duration"), Remaining > 0.f);
	TestTrue(TEXT("Other tag is still present"), ASC->HasMatchingGameplayTag(ProjectGameplayTags::Cooldown_Test_SelfDamage));
	ASC->RemoveActiveGameplayEffect(OtherHandle);
	TestFalse(TEXT("Removing other effect keeps dodge cooldown"), Dodge->CheckCooldown(Handle, Info));
	TestEqual(TEXT("Remaining time stays independent"), Dodge->GetCooldownTimeRemaining(Info), Remaining);
	return true;
}

#endif
