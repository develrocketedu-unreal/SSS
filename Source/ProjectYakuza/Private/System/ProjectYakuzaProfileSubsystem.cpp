#include "System/ProjectYakuzaProfileSubsystem.h"

#include "Kismet/GameplayStatics.h"
#include "PlatformFeatures.h"
#include "ProjectYakuza.h"
#include "SaveGameSystem.h"
#include "System/ProjectYakuzaSaveGame.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/UObjectGlobals.h"

#if PLATFORM_WINDOWS
#include "HAL/FileManager.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Windows/WindowsHWrapper.h"
#endif

namespace
{
	const FString DefaultProfileSlotName = TEXT("PlayerProfile");
	constexpr int32 DefaultProfileUserIndex = 0;

#if PLATFORM_WINDOWS
	FString GetProfileSlotFilePath(const FString& SlotName)
	{
		const FString Filename = FPaths::ProjectSavedDir() / TEXT("SaveGames") / (SlotName + TEXT(".sav"));
		return IFileManager::Get().ConvertToAbsolutePathForExternalAppForWrite(*Filename);
	}
#endif

	bool SaveProfile(UProjectYakuzaSaveGame* Updated)
	{
#if PLATFORM_WINDOWS
		// Use the engine's slot format, then replace the destination only once the staged file is complete.
		const FString StagingSlot = DefaultProfileSlotName + TEXT("_Pending_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		const bool bStaged = UGameplayStatics::SaveGameToSlot(Updated, StagingSlot, DefaultProfileUserIndex);
		if (bStaged)
		{
			const FString Source = GetProfileSlotFilePath(StagingSlot);
			const FString Destination = GetProfileSlotFilePath(DefaultProfileSlotName);
			if (::MoveFileExW(*Source, *Destination, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
			{
				return true;
			}
		}
		if (UGameplayStatics::DoesSaveGameExist(StagingSlot, DefaultProfileUserIndex))
		{
			UGameplayStatics::DeleteGameInSlot(StagingSlot, DefaultProfileUserIndex);
		}
		return false;
#else
		return UGameplayStatics::SaveGameToSlot(Updated, DefaultProfileSlotName, DefaultProfileUserIndex);
#endif
	}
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

bool UProjectYakuzaProfileSubsystem::SavePermanentUpgradeProgress(FGameplayTag UpgradeTag, int32 NewLevel, int64 NewBalance)
{
	if (!Profile || !UpgradeTag.IsValid() || NewLevel <= 0 || NewBalance < 0)
	{
		return false;
	}

	const TStrongObjectPtr<UProjectYakuzaSaveGame> Updated(DuplicateObject<UProjectYakuzaSaveGame>(Profile, this));
	FPermanentUpgradeSaveEntry* Entry = Updated->PermanentUpgrades.FindByPredicate(
		[UpgradeTag](const FPermanentUpgradeSaveEntry& Candidate)
		{
			return Candidate.UpgradeTag == UpgradeTag;
		});
	if (!Entry)
	{
		Entry = &Updated->PermanentUpgrades.AddDefaulted_GetRef();
		Entry->UpgradeTag = UpgradeTag;
	}
	Entry->Level = NewLevel;
	Updated->CurrencyBalance = NewBalance;

	if (!SaveProfile(Updated.Get()))
	{
		UE_LOG(LogProjectYakuza, Error, TEXT("Could not update profile slot '%s'."), *DefaultProfileSlotName);
		return false;
	}

	Profile = Updated.Get();
	return true;
}

#if PLATFORM_WINDOWS && !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
bool UProjectYakuzaProfileSubsystem::ResetProfileForTesting()
{
	ISaveGameSystem* const SaveGameSystem = IPlatformFeaturesModule::Get().GetSaveGameSystem();
	if (!SaveGameSystem)
	{
		UE_LOG(LogProjectYakuza, Error, TEXT("Could not reset the test profile: the platform save system is unavailable."));
		return false;
	}

	using ESlotStatus = ISaveGameSystem::ESaveExistsResult;
	const ESlotStatus SlotStatus = SaveGameSystem->DoesSaveGameExistWithResult(*DefaultProfileSlotName, DefaultProfileUserIndex);
	if (SlotStatus == ESlotStatus::OK)
	{
		const FString BackupSlot = DefaultProfileSlotName + TEXT("_Backup_") + FGuid::NewGuid().ToString(EGuidFormats::Digits);
		const FString Source = GetProfileSlotFilePath(DefaultProfileSlotName);
		const FString Destination = GetProfileSlotFilePath(BackupSlot);
		// Move the original bytes without overwriting any previous backup.
		if (!::MoveFileExW(*Source, *Destination, MOVEFILE_WRITE_THROUGH))
		{
			const uint32 Error = ::GetLastError();
			UE_LOG(LogProjectYakuza, Error, TEXT("Could not back up profile slot '%s' before reset (Win32 error %u)."),
				*DefaultProfileSlotName, Error);
			return false;
		}
	}
	else if (SlotStatus != ESlotStatus::DoesNotExist)
	{
		UE_LOG(LogProjectYakuza, Error, TEXT("Could not check profile slot '%s' before reset (save system result %d)."),
			*DefaultProfileSlotName, static_cast<int32>(SlotStatus));
		return false;
	}

	Profile = NewObject<UProjectYakuzaSaveGame>(this);
	LoadResult = EProjectYakuzaProfileLoadResult::NewProfile;
	return true;
}
#endif
