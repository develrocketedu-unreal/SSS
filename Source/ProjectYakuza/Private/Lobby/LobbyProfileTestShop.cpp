#include "Lobby/LobbyProfileTestShop.h"

#include "Components/Button.h"
#include "Lobby/LobbyUpgradeDataAsset.h"
#include "System/ProjectYakuzaProfileSubsystem.h"

#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
#include "Blueprint/WidgetBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Components/VerticalBox.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/ConfigCacheIni.h"
#include "Misc/CoreDelegates.h"
#include "Misc/DelayedAutoRegister.h"
#include "ProjectYakuza.h"
#include "UObject/UObjectGlobals.h"
#endif

void ULobbyProfileTestShopRow::SetUpgrade(const FDataTableRowHandle& Handle, FLobbyTestUpgradeClicked OnClicked)
{
	UpgradeRow = Handle;
	OnUpgradeClicked = MoveTemp(OnClicked);
	BuyButton->OnClicked.AddUniqueDynamic(this, &ULobbyProfileTestShopRow::HandleBuy);
}

void ULobbyProfileTestShopRow::Refresh(const UProjectYakuzaProfileSubsystem& Profile)
{
	const FLobbyUpgradeRow* const Row = UpgradeRow.GetRow<FLobbyUpgradeRow>(TEXT("Lobby test shop"));
	int32 Level = 0;
	const FText Name = Row && !Row->DisplayName.IsEmpty() ? Row->DisplayName : FText::FromName(UpgradeRow.RowName);
	if (!Row || !Profile.TryGetPermanentUpgradeLevel(Row->UpgradeTag, Level) || Level < 0 || Row->Levels.IsEmpty())
	{
		BuyButton->SetIsEnabled(false);
		DisplayUnavailableOffer(Name);
		return;
	}

	const bool bCanLevelUp = Row->Levels.IsValidIndex(Level);
	BuyButton->SetIsEnabled(bCanLevelUp);
	if (bCanLevelUp)
	{
		DisplayOffer(Name, Level, Row->Levels[Level].Price);
	}
	else
	{
		DisplayMaxLevel(Name, Level);
	}
}

void ULobbyProfileTestShopRow::HandleBuy()
{
	if (const FLobbyUpgradeRow* const Row = UpgradeRow.GetRow<FLobbyUpgradeRow>(TEXT("Lobby test shop")))
	{
		OnUpgradeClicked.ExecuteIfBound(Row->UpgradeTag);
	}
}

#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
namespace
{
	const FDelayedAutoRegisterHelper RegisterLobbyTestShop(EDelayedRegisterRunPhase::ObjectSystemReady, []
	{
		const FDelegateHandle Handle = FWorldDelegates::OnWorldInitializedActors.AddStatic(
			&ULobbyProfileTestShop::OnWorldInitialized);
		FCoreDelegates::OnEnginePreExit.AddLambda([Handle]
		{
			FWorldDelegates::OnWorldInitializedActors.Remove(Handle);
		});
	});
}

void ULobbyProfileTestShop::OnWorldInitialized(const FActorsInitializedParams& Params)
{
	UWorld* const World = Params.World;
	if (World && World->IsGameWorld() && UGameplayStatics::GetCurrentLevelName(World) == TEXT("RobbyLevel"))
	{
		World->OnWorldBeginPlay.AddStatic(&ULobbyProfileTestShop::ShowInLobby, TWeakObjectPtr<UWorld>(World));
	}
}

void ULobbyProfileTestShop::ShowInLobby(TWeakObjectPtr<UWorld> LobbyWorld)
{
	UWorld* const World = LobbyWorld.Get();
	if (!World || !World->GetGameViewport())
	{
		return;
	}
	APlayerController* const Player = UGameplayStatics::GetPlayerController(World, 0);
	if (!Player || !Player->IsLocalPlayerController())
	{
		return;
	}

	TArray<UUserWidget*> ExistingWidgets;
	UWidgetBlueprintLibrary::GetAllWidgetsOfClass(World, ExistingWidgets, StaticClass());
	if (!ExistingWidgets.IsEmpty())
	{
		return;
	}

	FString WidgetPath;
	if (!GConfig->GetString(TEXT("LobbyProfileDebug"), TEXT("ShopWidget"), WidgetPath, GGameIni) || WidgetPath.IsEmpty())
	{
		return;
	}

	const TSubclassOf<ULobbyProfileTestShop> WidgetClass = LoadClass<ULobbyProfileTestShop>(nullptr, *WidgetPath);
	if (!WidgetClass)
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Could not load the lobby shop widget '%s'."), *WidgetPath);
		return;
	}
	if (ULobbyProfileTestShop* const Shop = CreateWidget<ULobbyProfileTestShop>(Player, WidgetClass))
	{
		Shop->AddToViewport(20);
	}
}

void ULobbyProfileTestShop::NativeConstruct()
{
	Super::NativeConstruct();
	UpgradeList->ClearChildren();
	ResetStatus();
	const ULobbyUpgradeDataAsset* const Catalog = FLobbyShopService::GetCatalog();
	if (!Catalog || !UpgradeRowClass)
	{
		DisplayUnavailableCatalog();
	}
	else
	{
		for (const FDataTableRowHandle& Handle : Catalog->UpgradeRows)
		{
			const FLobbyUpgradeRow* const Data = Handle.GetRow<FLobbyUpgradeRow>(TEXT("Lobby test shop"));
			if (Data && Data->UpgradeTag.IsValid())
			{
				ULobbyProfileTestShopRow* const Row = CreateWidget<ULobbyProfileTestShopRow>(GetOwningPlayer(), UpgradeRowClass);
				if (Row)
				{
					Row->SetUpgrade(Handle, FLobbyTestUpgradeClicked::CreateUObject(this, &ULobbyProfileTestShop::BuyUpgrade));
					UpgradeList->AddChildToVerticalBox(Row);
				}
			}
		}
	}
#if PLATFORM_WINDOWS
	UButton* const ResetButton = WidgetTree->ConstructWidget<UButton>();
	UTextBlock* const ResetLabel = WidgetTree->ConstructWidget<UTextBlock>();
	ResetLabel->SetText(NSLOCTEXT("LobbyTestShop", "ResetProfileButton", "세이브 초기화"));
	ResetButton->SetContent(ResetLabel);
	ResetButton->OnClicked.AddUniqueDynamic(this, &ULobbyProfileTestShop::HandleResetProfile);
	UpgradeList->AddChildToVerticalBox(ResetButton);
#endif
	RefreshShop();

	UWorld* const World = GetWorld();
	UGameViewportClient* const Viewport = World ? World->GetGameViewport() : nullptr;
	if (APlayerController* const Player = GetOwningPlayer(); Player && Viewport)
	{
		PreviousCaptureMode = Viewport->GetMouseCaptureMode();
		bPreviousShowMouseCursor = Player->bShowMouseCursor;
		bHasCaptureState = true;
		Viewport->SetMouseCaptureMode(EMouseCaptureMode::CaptureDuringMouseDown);
		Player->bShowMouseCursor = true;
	}
}

void ULobbyProfileTestShop::NativeDestruct()
{
	if (bHasCaptureState)
	{
		UWorld* const World = GetWorld();
		if (UGameViewportClient* const Viewport = World ? World->GetGameViewport() : nullptr)
		{
			Viewport->SetMouseCaptureMode(PreviousCaptureMode);
		}
		if (APlayerController* const Player = GetOwningPlayer())
		{
			Player->bShowMouseCursor = bPreviousShowMouseCursor;
		}
		bHasCaptureState = false;
	}
	Super::NativeDestruct();
}

UProjectYakuzaProfileSubsystem* ULobbyProfileTestShop::GetProfile() const
{
	UGameInstance* const Instance = GetGameInstance();
	return Instance ? Instance->GetSubsystem<UProjectYakuzaProfileSubsystem>() : nullptr;
}

void ULobbyProfileTestShop::RefreshShop()
{
	const UProjectYakuzaProfileSubsystem* const Profile = GetProfile();
	int64 Balance = 0;
	const bool bHasProfile = Profile && Profile->TryGetCurrencyBalance(Balance);
	if (bHasProfile)
	{
		DisplayBalance(Balance);
	}
	else
	{
		DisplayUnavailableProfile();
	}

	for (UWidget* const Child : UpgradeList->GetAllChildren())
	{
		if (ULobbyProfileTestShopRow* const Row = Cast<ULobbyProfileTestShopRow>(Child))
		{
			Row->SetIsEnabled(bHasProfile);
			if (bHasProfile)
			{
				Row->Refresh(*Profile);
			}
		}
	}
}

void ULobbyProfileTestShop::BuyUpgrade(FGameplayTag UpgradeTag)
{
	UProjectYakuzaProfileSubsystem* const Profile = GetProfile();
	const ELobbyShopResult Result = Profile
		? FLobbyShopService::Purchase(*Profile, UpgradeTag)
		: ELobbyShopResult::ProfileUnavailable;
	DisplayPurchaseResult(Result);
	RefreshShop();
}
#endif

void ULobbyProfileTestShop::HandleResetProfile()
{
#if PLATFORM_WINDOWS && !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
	UProjectYakuzaProfileSubsystem* const Profile = GetProfile();
	if (!Profile || !Profile->ResetProfileForTesting())
	{
		StatusText->SetText(NSLOCTEXT("LobbyTestShop", "ResetProfileFailed", "세이브를 초기화하지 못했습니다"));
		return;
	}

	StatusText->SetText(NSLOCTEXT("LobbyTestShop", "ResetProfileSucceeded", "세이브가 초기화되었습니다"));
	RefreshShop();
#endif
}
