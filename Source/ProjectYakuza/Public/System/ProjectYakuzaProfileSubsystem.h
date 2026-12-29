#pragma once

#include "CoreMinimal.h"
#include "GameplayTagContainer.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "ProjectYakuzaProfileSubsystem.generated.h"

class FLobbyShopService;
class ULobbyProfileTestShop;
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

private:
	friend class FProjectYakuzaProfileLoadTest;
	friend class FLobbyShopService;
	friend class ULobbyProfileTestShop;

	void LoadProfileFromSlot(const FString& SlotName, int32 UserIndex);
	bool SavePermanentUpgradeProgress(FGameplayTag UpgradeTag, int32 NewLevel, int64 NewBalance);
#if PLATFORM_WINDOWS && !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	bool ResetProfileForTesting();
#endif

	UPROPERTY(Transient)
	TObjectPtr<UProjectYakuzaSaveGame> Profile;

	EProjectYakuzaProfileLoadResult LoadResult = EProjectYakuzaProfileLoadResult::NotLoaded;
};
