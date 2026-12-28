#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "LobbyUpgradeDataAsset.generated.h"

UENUM(BlueprintType)
enum class ELobbyUpgradeModifierType : uint8
{
	// A fraction of the base stat, e.g. 0.05 adds five percent of the base value.
	PercentOfBase,
	Flat
};

USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FLobbyUpgradeLevel
{
	GENERATED_BODY()

	// The total bonus at this level, expressed in the row's modifier units.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby Upgrade", meta = (ClampMin = "0.0"))
	float Bonus = 0.0f;

	// Currency paid to buy this level from the previous level.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby Upgrade", meta = (ClampMin = "0"))
	int64 Price = 0;
};

USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FLobbyUpgradeRow : public FTableRowBase
{
	GENERATED_BODY()

	// Stable identifier stored in the player's permanent upgrade save entry.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby Upgrade", meta = (Categories = "Upgrade.Lobby"))
	FGameplayTag UpgradeTag;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby Upgrade")
	FText DisplayName;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby Upgrade")
	ELobbyUpgradeModifierType ModifierType = ELobbyUpgradeModifierType::Flat;

	// Index 0 is the first purchase. An unowned upgrade has no bonus or price.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby Upgrade")
	TArray<FLobbyUpgradeLevel> Levels;
};

UCLASS(BlueprintType)
class PROJECTYAKUZA_API ULobbyUpgradeDataAsset : public UDataAsset
{
	GENERATED_BODY()

public:
	// The rows available in the lobby, in display order.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Lobby Upgrade", meta = (RowType = "/Script/ProjectYakuza.LobbyUpgradeRow"))
	TArray<FDataTableRowHandle> UpgradeRows;
};
