#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "LobbyShopService.generated.h"

class ULobbyUpgradeDataAsset;
class UProjectYakuzaProfileSubsystem;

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
	static ELobbyShopResult Purchase(UProjectYakuzaProfileSubsystem& Profile, FGameplayTag UpgradeTag);
};
