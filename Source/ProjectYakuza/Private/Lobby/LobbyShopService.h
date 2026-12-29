#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LobbyShopService.generated.h"

class ULobbyUpgradeDataAsset;
class UProjectYakuzaProfileSubsystem;
struct FLobbyUpgradeRow;

UENUM(BlueprintType)
enum class ELobbyShopResult : uint8
{
	Saved,
	ProfileUnavailable,
	UpgradeUnavailable,
	MaxLevel,
	InsufficientCurrency,
	SaveFailed
};

class FLobbyShopService
{
public:
	static const ULobbyUpgradeDataAsset* GetCatalog();
	static const FLobbyUpgradeRow* FindUniqueUpgrade(const ULobbyUpgradeDataAsset& Catalog, const FGameplayTag& UpgradeTag);
	static ELobbyShopResult Purchase(UProjectYakuzaProfileSubsystem& Profile, FGameplayTag UpgradeTag);
};
