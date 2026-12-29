#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "GameFramework/SaveGame.h"
#include "ProjectYakuzaSaveGame.generated.h"

class FArchive;

USTRUCT()
struct PROJECTYAKUZA_API FPermanentUpgradeSaveEntry
{
	GENERATED_BODY()

	// Registered gameplay tag used as the stable identity of a permanent upgrade.
	UPROPERTY(SaveGame)
	FGameplayTag UpgradeTag;

	// Owned permanent upgrade level; gameplay effect values are defined elsewhere.
	UPROPERTY(SaveGame)
	int32 Level = 0;
};

UCLASS()
class PROJECTYAKUZA_API UProjectYakuzaSaveGame : public USaveGame
{
	GENERATED_BODY()

public:
	bool WasDeserializedSuccessfully() const { return bDeserializedSuccessfully; }

	// Bump when the serialized profile shape changes and requires migration.
	UPROPERTY(SaveGame)
	int32 SaveSchemaVersion = 1;

	// Whole-number currency balance for the persistent profile.
	UPROPERTY(SaveGame)
	int64 CurrencyBalance = 200;

	// Persistent upgrade ownership only; temporary run upgrades are not stored here.
	UPROPERTY(SaveGame)
	TArray<FPermanentUpgradeSaveEntry> PermanentUpgrades;

protected:
	virtual void Serialize(FArchive& Ar) override;

private:
	bool bDeserializedSuccessfully = false;
};
