#pragma once

#include "Blueprint/UserWidget.h"
#include "Engine/DataTable.h"
#include "Engine/EngineBaseTypes.h"
#include "GameplayTagContainer.h"
#include "Lobby/LobbyShopService.h"
#include "LobbyProfileTestShop.generated.h"

class UButton;
class UTextBlock;
class UVerticalBox;
class UProjectYakuzaProfileSubsystem;
struct FActorsInitializedParams;

DECLARE_DELEGATE_OneParam(FLobbyTestUpgradeClicked, FGameplayTag);

UCLASS(Abstract, Blueprintable)
class ULobbyProfileTestShopRow : public UUserWidget
{
	GENERATED_BODY()

public:
	void SetUpgrade(const FDataTableRowHandle& Handle, FLobbyTestUpgradeClicked OnClicked);
	void Refresh(const UProjectYakuzaProfileSubsystem& Profile);

protected:
	UFUNCTION(BlueprintImplementableEvent, Category = "Shop Display")
	void DisplayOffer(const FText& UpgradeName, int32 CurrentLevel, int64 NextPrice);

	UFUNCTION(BlueprintImplementableEvent, Category = "Shop Display")
	void DisplayMaxLevel(const FText& UpgradeName, int32 CurrentLevel);

	UFUNCTION(BlueprintImplementableEvent, Category = "Shop Display")
	void DisplayUnavailableOffer(const FText& UpgradeName);

private:
	UFUNCTION()
	void HandleBuy();

	UPROPERTY(BlueprintReadOnly, Category = "Shop Display", meta = (BindWidget, AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> UpgradeText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UButton> BuyButton;

	UPROPERTY(Transient)
	FDataTableRowHandle UpgradeRow;

	FLobbyTestUpgradeClicked OnUpgradeClicked;
};

UCLASS(Abstract, Blueprintable)
class ULobbyProfileTestShop : public UUserWidget
{
	GENERATED_BODY()

#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
public:
	static void OnWorldInitialized(const FActorsInitializedParams& Params);

protected:
	virtual void NativeConstruct() override;
	virtual void NativeDestruct() override;
#endif

protected:
	UFUNCTION(BlueprintImplementableEvent, Category = "Shop Display")
	void DisplayBalance(int64 Currency);

	UFUNCTION(BlueprintImplementableEvent, Category = "Shop Display")
	void DisplayUnavailableProfile();

	UFUNCTION(BlueprintImplementableEvent, Category = "Shop Display")
	void DisplayUnavailableCatalog();

	UFUNCTION(BlueprintImplementableEvent, Category = "Shop Display")
	void DisplayPurchaseResult(ELobbyShopResult Result);

	UFUNCTION(BlueprintImplementableEvent, Category = "Shop Display")
	void ResetStatus();

private:
	UFUNCTION()
	void HandleResetProfile();

#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	static void ShowInLobby(TWeakObjectPtr<UWorld> LobbyWorld);

	UProjectYakuzaProfileSubsystem* GetProfile() const;
	void RefreshShop();
	void BuyUpgrade(FGameplayTag UpgradeTag);

	EMouseCaptureMode PreviousCaptureMode = EMouseCaptureMode::NoCapture;
	bool bPreviousShowMouseCursor = false;
	bool bHasCaptureState = false;
#endif

	UPROPERTY(EditDefaultsOnly, Category = "Shop")
	TSubclassOf<ULobbyProfileTestShopRow> UpgradeRowClass;

	UPROPERTY(BlueprintReadOnly, Category = "Shop Display", meta = (BindWidget, AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> BalanceText;

	UPROPERTY(BlueprintReadOnly, Category = "Shop Display", meta = (BindWidget, AllowPrivateAccess = "true"))
	TObjectPtr<UTextBlock> StatusText;

	UPROPERTY(meta = (BindWidget))
	TObjectPtr<UVerticalBox> UpgradeList;
};
