#include "Lobby/LobbyShopService.h"

#include "Lobby/LobbyUpgradeDataAsset.h"
#include "Misc/ConfigCacheIni.h"
#include "ProjectYakuza.h"
#include "System/ProjectYakuzaProfileSubsystem.h"
#include "UObject/UObjectGlobals.h"

const ULobbyUpgradeDataAsset* FLobbyShopService::GetCatalog()
{
	FString Path;
	GConfig->GetString(TEXT("LobbyProfileDebug"), TEXT("UpgradeData"), Path, GGameIni);
	return Path.IsEmpty() ? nullptr : LoadObject<ULobbyUpgradeDataAsset>(nullptr, *Path);
}

ELobbyShopResult FLobbyShopService::Purchase(UProjectYakuzaProfileSubsystem& Profile, FGameplayTag UpgradeTag)
{
	int64 Balance = 0;
	if (!Profile.TryGetCurrencyBalance(Balance))
	{
		return ELobbyShopResult::ProfileUnavailable;
	}

	int32 Level = 0;
	if (!Profile.TryGetPermanentUpgradeLevel(UpgradeTag, Level) || Level < 0)
	{
		return ELobbyShopResult::UpgradeUnavailable;
	}

	const ULobbyUpgradeDataAsset* const Catalog = GetCatalog();
	const FLobbyUpgradeRow* Offer = nullptr;
	if (Catalog)
	{
		for (const FDataTableRowHandle& Handle : Catalog->UpgradeRows)
		{
			const FLobbyUpgradeRow* const Row = Handle.GetRow<FLobbyUpgradeRow>(TEXT("Lobby shop purchase"));
			if (Row && Row->UpgradeTag == UpgradeTag)
			{
				if (Offer)
				{
					return ELobbyShopResult::UpgradeUnavailable;
				}
				Offer = Row;
			}
		}
	}

	if (!Offer || Offer->Levels.IsEmpty())
	{
		return ELobbyShopResult::UpgradeUnavailable;
	}
	if (!Offer->Levels.IsValidIndex(Level))
	{
		return ELobbyShopResult::MaxLevel;
	}

	const int64 Price = Offer->Levels[Level].Price;
	if (Price < 0)
	{
		return ELobbyShopResult::UpgradeUnavailable;
	}
	if (Balance < Price)
	{
		return ELobbyShopResult::InsufficientCurrency;
	}

	const int32 NewLevel = Level + 1;
	const int64 NewBalance = Balance - Price;
	if (!Profile.SavePermanentUpgradeProgress(UpgradeTag, NewLevel, NewBalance))
	{
		return ELobbyShopResult::SaveFailed;
	}

	UE_LOG(LogProjectYakuza, Display, TEXT("Lobby shop purchase saved: %s Lv.%d, currency %lld"),
		*UpgradeTag.ToString(), NewLevel, NewBalance);
	return ELobbyShopResult::Saved;
}
