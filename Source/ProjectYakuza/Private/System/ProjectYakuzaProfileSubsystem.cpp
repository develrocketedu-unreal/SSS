#include "System/ProjectYakuzaProfileSubsystem.h"

#include "Kismet/GameplayStatics.h"
#include "PlatformFeatures.h"
#include "ProjectYakuza.h"
#include "SaveGameSystem.h"
#include "System/ProjectYakuzaSaveGame.h"

#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
#include "Engine/Engine.h"
#include "Lobby/LobbyUpgradeDataAsset.h"
#include "Misc/ConfigCacheIni.h"
#include "UObject/UObjectGlobals.h"
#endif

namespace
{
	const FString DefaultProfileSlotName = TEXT("PlayerProfile");
	constexpr int32 DefaultProfileUserIndex = 0;

#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	void ShowLobbyProfileDebugMessage(const UProjectYakuzaProfileSubsystem& Profile)
	{
		FString UpgradeDataPath;
		if (!GConfig->GetString(TEXT("LobbyProfileDebug"), TEXT("UpgradeData"), UpgradeDataPath, GGameIni)
			|| UpgradeDataPath.IsEmpty())
		{
			return;
		}

		FString Message = TEXT("Lobby profile unavailable");
		FColor Color = FColor::Yellow;
		int64 Balance = 0;
		if (Profile.TryGetCurrencyBalance(Balance))
		{
			Message = FString::Printf(TEXT("Currency: %lld"), Balance);
			const ULobbyUpgradeDataAsset* const Catalog = LoadObject<ULobbyUpgradeDataAsset>(nullptr, *UpgradeDataPath);
			if (!Catalog || Catalog->UpgradeRows.IsEmpty())
			{
				Message += TEXT("\nLobby upgrade data unavailable");
			}
			else
			{
				Color = FColor::Cyan;
				for (const FDataTableRowHandle& RowHandle : Catalog->UpgradeRows)
				{
					const FLobbyUpgradeRow* const Row = RowHandle.GetRow<FLobbyUpgradeRow>(TEXT("Lobby profile debug display"));
					int32 Level = 0;
					if (Row && Profile.TryGetPermanentUpgradeLevel(Row->UpgradeTag, Level))
					{
						Message += FString::Printf(TEXT("\n%s: Lv.%d"), *RowHandle.RowName.ToString(), Level);
					}
					else
					{
						Message += FString::Printf(TEXT("\n%s: unavailable"), *RowHandle.RowName.ToString());
					}
				}
			}
		}

		UE_LOG(LogProjectYakuza, Display, TEXT("Lobby profile\n%s"), *Message);
		if (GEngine)
		{
			constexpr float DisplaySeconds = 15.0f;
			GEngine->AddOnScreenDebugMessage(static_cast<uint64>(Profile.GetUniqueID()), DisplaySeconds, Color, Message);
		}
	}
#endif
}

void UProjectYakuzaProfileSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	LoadProfileFromSlot(DefaultProfileSlotName, DefaultProfileUserIndex);

#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	ShowLobbyProfileDebugMessage(*this);
#endif
}

void UProjectYakuzaProfileSubsystem::Deinitialize()
{
#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	if (GEngine)
	{
		GEngine->RemoveOnScreenDebugMessage(static_cast<uint64>(GetUniqueID()));
	}
#endif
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
