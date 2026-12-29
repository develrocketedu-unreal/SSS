#if WITH_DEV_AUTOMATION_TESTS

#include "AbilitySystem/ProjectGameplayTags.h"
#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/AutomationTest.h"
#include "Misc/Guid.h"
#include "Misc/ScopeExit.h"
#include "Serialization/MemoryReader.h"
#include "System/ProjectYakuzaProfileSubsystem.h"
#include "System/ProjectYakuzaSaveGame.h"
#include "UObject/StrongObjectPtr.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectYakuzaProfileLoadTest, "ProjectYakuza.Profile.LoadSlot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FProjectYakuzaProfileLoadTest::RunTest(const FString& Parameters)
{
	const FString SlotName = TEXT("ProjectYakuza_ProfileTest_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
	constexpr int32 UserIndex = 0;
	const TStrongObjectPtr<UGameInstance> GameInstance(NewObject<UGameInstance>());
	const TStrongObjectPtr<UProjectYakuzaProfileSubsystem> Subsystem(
		NewObject<UProjectYakuzaProfileSubsystem>(GameInstance.Get()));

	ON_SCOPE_EXIT
	{
		if (UGameplayStatics::DoesSaveGameExist(SlotName, UserIndex))
		{
			TestTrue(TEXT("Remove the test slot"), UGameplayStatics::DeleteGameInSlot(SlotName, UserIndex));
		}
	};

	const FGameplayTag AttackSpeedTag = ProjectGameplayTags::Upgrade_Lobby_AttackSpeed;
	const FGameplayTag MaxHealthTag = ProjectGameplayTags::Upgrade_Lobby_MaxHealth;
	int64 Balance = -1;
	int32 Level = -1;

	Subsystem->LoadProfileFromSlot(SlotName, UserIndex);
	TestEqual(TEXT("Missing slot creates a new profile"), Subsystem->GetLoadResult(), EProjectYakuzaProfileLoadResult::NewProfile);
	TestTrue(TEXT("New profile balance is readable"), Subsystem->TryGetCurrencyBalance(Balance));
	TestEqual(TEXT("New profile uses the default balance"), Balance, GetDefault<UProjectYakuzaSaveGame>()->CurrencyBalance);
	TestTrue(TEXT("New profile upgrade is readable"), Subsystem->TryGetPermanentUpgradeLevel(AttackSpeedTag, Level));
	TestEqual(TEXT("New profile starts at level zero"), Level, 0);
	TestFalse(TEXT("Loading a new profile does not create a save file"), UGameplayStatics::DoesSaveGameExist(SlotName, UserIndex));

	const TStrongObjectPtr<UProjectYakuzaSaveGame> TestSave(NewObject<UProjectYakuzaSaveGame>());
	TestSave->CurrencyBalance = 150;
	FPermanentUpgradeSaveEntry& Upgrade = TestSave->PermanentUpgrades.AddDefaulted_GetRef();
	Upgrade.UpgradeTag = AttackSpeedTag;
	Upgrade.Level = 2;
	if (!TestTrue(TEXT("Write the test profile"), UGameplayStatics::SaveGameToSlot(TestSave.Get(), SlotName, UserIndex)))
	{
		return false;
	}

	Subsystem->LoadProfileFromSlot(SlotName, UserIndex);
	TestEqual(TEXT("Existing profile is loaded"), Subsystem->GetLoadResult(), EProjectYakuzaProfileLoadResult::Loaded);
	TestTrue(TEXT("Saved balance is readable"), Subsystem->TryGetCurrencyBalance(Balance));
	TestEqual(TEXT("Saved balance is restored"), Balance, int64{150});
	TestTrue(TEXT("Saved upgrade is readable"), Subsystem->TryGetPermanentUpgradeLevel(AttackSpeedTag, Level));
	TestEqual(TEXT("Saved upgrade level is restored"), Level, 2);
	TestTrue(TEXT("Unowned upgrade is readable"), Subsystem->TryGetPermanentUpgradeLevel(MaxHealthTag, Level));
	TestEqual(TEXT("Unowned upgrade is level zero"), Level, 0);

	TArray<uint8> SaveBytes;
	if (!TestTrue(TEXT("Read the test slot bytes"), UGameplayStatics::LoadDataFromSlot(SaveBytes, SlotName, UserIndex)))
	{
		return false;
	}

	// Keep the valid header and remove its property data to exercise a partial read.
	const int32 HeaderSize = static_cast<int32>(UGameplayStatics::StripSaveGameHeader(SaveBytes).Tell());
	if (!TestTrue(TEXT("The save contains a header and property data"), HeaderSize > 0 && HeaderSize < SaveBytes.Num()))
	{
		return false;
	}
	SaveBytes.SetNum(HeaderSize);
	if (!TestTrue(TEXT("Write a truncated profile"), UGameplayStatics::SaveDataToSlot(SaveBytes, SlotName, UserIndex)))
	{
		return false;
	}

	AddExpectedError(TEXT("Failed to read profile slot"), EAutomationExpectedErrorFlags::Contains, 1);
	Subsystem->LoadProfileFromSlot(SlotName, UserIndex);
	TestEqual(TEXT("An unreadable slot fails to load"), Subsystem->GetLoadResult(), EProjectYakuzaProfileLoadResult::Failed);
	TestFalse(TEXT("A failed load does not expose a balance"), Subsystem->TryGetCurrencyBalance(Balance));
	TestFalse(TEXT("A failed load does not expose upgrade levels"), Subsystem->TryGetPermanentUpgradeLevel(AttackSpeedTag, Level));

	TArray<uint8> RemainingBytes;
	TestTrue(TEXT("The unreadable file remains in the slot"), UGameplayStatics::LoadDataFromSlot(RemainingBytes, SlotName, UserIndex));
	TestTrue(TEXT("A failed load leaves the original bytes intact"), RemainingBytes == SaveBytes);
	return true;
}

#endif
