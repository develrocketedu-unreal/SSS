#include "System/ProjectYakuzaProfileSubsystem.h"

#include "Kismet/GameplayStatics.h"
#include "PlatformFeatures.h"
#include "ProjectYakuza.h"
#include "SaveGameSystem.h"
#include "System/ProjectYakuzaSaveGame.h"

namespace
{
	const FString DefaultProfileSlotName = TEXT("PlayerProfile");
	constexpr int32 DefaultProfileUserIndex = 0;
}

void UProjectYakuzaProfileSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadProfileFromSlot(DefaultProfileSlotName, DefaultProfileUserIndex);
}

void UProjectYakuzaProfileSubsystem::Deinitialize()
{
	Profile = nullptr;
	LoadResult = EProjectYakuzaProfileLoadResult::NotLoaded;
	Super::Deinitialize();
}

void UProjectYakuzaProfileSubsystem::LoadProfileFromSlot(const FString& SlotName, int32 UserIndex)
{
	Profile = nullptr;
	LoadResult = EProjectYakuzaProfileLoadResult::Failed;

	ISaveGameSystem* const SaveGameSystem = IPlatformFeaturesModule::Get().GetSaveGameSystem();
	if (!SaveGameSystem)
	{
		UE_LOG(LogProjectYakuza, Error, TEXT("Cannot check profile slot '%s': the platform save system is unavailable."), *SlotName);
		return;
	}

	using ESlotStatus = ISaveGameSystem::ESaveExistsResult;
	const ESlotStatus SlotStatus = SaveGameSystem->DoesSaveGameExistWithResult(*SlotName, UserIndex);
	if (SlotStatus == ESlotStatus::DoesNotExist)
	{
		Profile = NewObject<UProjectYakuzaSaveGame>(this);
		LoadResult = EProjectYakuzaProfileLoadResult::NewProfile;
		return;
	}

	if (SlotStatus != ESlotStatus::OK)
	{
		UE_LOG(LogProjectYakuza, Error, TEXT("Cannot check profile slot '%s' for user %d: save system result %d."),
			*SlotName, UserIndex, static_cast<int32>(SlotStatus));
		return;
	}

	UProjectYakuzaSaveGame* const LoadedProfile = Cast<UProjectYakuzaSaveGame>(
		UGameplayStatics::LoadGameFromSlot(SlotName, UserIndex));
	if (!LoadedProfile || !LoadedProfile->WasDeserializedSuccessfully())
	{
		UE_LOG(LogProjectYakuza, Error, TEXT("Failed to read profile slot '%s' for user %d as a ProjectYakuza save."),
			*SlotName, UserIndex);
		return;
	}

	Profile = LoadedProfile;
	LoadResult = EProjectYakuzaProfileLoadResult::Loaded;
}

bool UProjectYakuzaProfileSubsystem::TryGetCurrencyBalance(int64& OutCurrencyBalance) const
{
	OutCurrencyBalance = 0;
	if (!Profile)
	{
		return false;
	}

	OutCurrencyBalance = Profile->CurrencyBalance;
	return true;
}

bool UProjectYakuzaProfileSubsystem::TryGetPermanentUpgradeLevel(FGameplayTag UpgradeTag, int32& OutLevel) const
{
	OutLevel = 0;
	if (!Profile || !UpgradeTag.IsValid())
	{
		return false;
	}

	const FPermanentUpgradeSaveEntry* const Entry = Profile->PermanentUpgrades.FindByPredicate(
		[UpgradeTag](const FPermanentUpgradeSaveEntry& Candidate)
		{
			return Candidate.UpgradeTag == UpgradeTag;
		});
	OutLevel = Entry ? Entry->Level : 0;
	return true;
}
