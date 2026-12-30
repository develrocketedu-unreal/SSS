#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ProjectYakuzaProfileSubsystem.generated.h"

class FLobbyShopService;
class UProjectYakuzaSaveGame;

UENUM(BlueprintType)
enum class EProjectYakuzaProfileLoadResult : uint8
{
	NotLoaded,
	Loaded,
	NewProfile,
	Failed
};

UCLASS()
class PROJECTYAKUZA_API UProjectYakuzaProfileSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	UFUNCTION(BlueprintPure, Category = "Profile")
	EProjectYakuzaProfileLoadResult GetLoadResult() const { return LoadResult; }

	// Returns false when there is no usable profile.
	UFUNCTION(BlueprintPure, Category = "Profile")
	bool TryGetCurrencyBalance(int64& OutCurrencyBalance) const;

	// An unowned upgrade is level 0. The tag is matched exactly.
	UFUNCTION(BlueprintPure, Category = "Profile")
	bool TryGetPermanentUpgradeLevel(FGameplayTag UpgradeTag, int32& OutLevel) const;

	// Commits a positive combat reward to the current profile before the caller discards it.
	bool SaveCombatReward(int64 Amount);

private:
	friend class FProjectYakuzaProfileLoadTest;
	friend class FLobbyShopService;

	void LoadProfileFromSlot(const FString& SlotName, int32 UserIndex);
	bool SavePermanentUpgradeProgress(FGameplayTag UpgradeTag, int32 NewLevel, int64 NewBalance);
	bool CommitProfileUpdate(UProjectYakuzaSaveGame& Updated);

	UPROPERTY(Transient)
	TObjectPtr<UProjectYakuzaSaveGame> Profile;

	EProjectYakuzaProfileLoadResult LoadResult = EProjectYakuzaProfileLoadResult::NotLoaded;
};
