#include "System/LevelFlowSubsystem.h"

#include "Combat/Wave/CombatManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Growth/GrowthComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Lobby/LobbyPermanentUpgrades.h"
#include "Lobby/LevelFlowNoticeWidget.h"
#include "Misc/PackageName.h"
#include "ProjectYakuza.h"
#include "System/ProjectYakuzaProfileSubsystem.h"
#include "UObject/Package.h"

#define LOCTEXT_NAMESPACE "LevelFlowSubsystem"

#if !(UE_BUILD_SHIPPING || UE_BUILD_TEST)
#include "HAL/IConsoleManager.h"

namespace
{
	void RunLevelFlowConsoleCommand(
		UWorld* World, ELevelFlowTravelResult (ULevelFlowSubsystem::*Request)())
	{
		UGameInstance* const Instance = World ? World->GetGameInstance() : nullptr;
		ULevelFlowSubsystem* const Flow = Instance
			? Instance->GetSubsystem<ULevelFlowSubsystem>()
			: nullptr;
		if (Flow)
		{
			UE_LOG(LogProjectYakuza, Display, TEXT("Level flow command: %s"),
				*UEnum::GetValueAsString((Flow->*Request)()));
		}
		else
		{
			UE_LOG(LogProjectYakuza, Warning, TEXT("Level flow commands require a running game world."));
		}
	}

	FAutoConsoleCommandWithWorld StartRunCommand(
		TEXT("ProjectYakuza.StartRun"),
		TEXT("Request travel from the lobby to the combat map."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			RunLevelFlowConsoleCommand(World, &ULevelFlowSubsystem::RequestStartRun);
		}));

	FAutoConsoleCommandWithWorld ReturnToLobbyCommand(
		TEXT("ProjectYakuza.ReturnToLobby"),
		TEXT("Request travel from the combat map to the lobby."),
		FConsoleCommandWithWorldDelegate::CreateLambda([](UWorld* World)
		{
			RunLevelFlowConsoleCommand(World, &ULevelFlowSubsystem::RequestReturnToLobby);
		}));
}
#endif

void ULevelFlowSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	ActorsInitializedHandle = FWorldDelegates::OnWorldInitializedActors.AddUObject(this, &ThisClass::HandleActorsInitialized);
	WorldTearDownHandle = FWorldDelegates::OnWorldBeginTearDown.AddUObject(this, &ThisClass::HandleWorldBeginTearDown);
	TravelFailureHandle = GEngine->OnTravelFailure().AddWeakLambda(this,
		[this](UWorld* World, ETravelFailure::Type FailureType, const FString& Error)
		{
			if (World && World->GetGameInstance() == GetGameInstance() && IsTravelling())
			{
				UE_LOG(LogProjectYakuza, Error, TEXT("Level flow travel failed (%d): %s"), static_cast<int32>(FailureType), *Error);
				SetState(World->HasBegunPlay() && !World->bIsTearingDown
					? GetStateForWorld(*World)
					: ELevelFlowState::Unavailable);
			}
		});
}

void ULevelFlowSubsystem::Deinitialize()
{
	FWorldDelegates::OnWorldInitializedActors.Remove(ActorsInitializedHandle);
	FWorldDelegates::OnWorldBeginTearDown.Remove(WorldTearDownHandle);
	if (GEngine)
	{
		GEngine->OnTravelFailure().Remove(TravelFailureHandle);
	}
	StopObservingWorld();
	Super::Deinitialize();
}

ELevelFlowTravelResult ULevelFlowSubsystem::RequestStartRun()
{
	return RequestTravel(ELevelFlowState::Lobby, ELevelFlowState::LoadingCombat, CombatMap);
}

ELevelFlowTravelResult ULevelFlowSubsystem::RequestReturnToLobby()
{
	return RequestTravel(ELevelFlowState::InGame, ELevelFlowState::ReturningToLobby, LobbyMap);
}

ELevelFlowTravelResult ULevelFlowSubsystem::RequestTravel(
	ELevelFlowState RequiredState,
	ELevelFlowState TravelState,
	const TSoftObjectPtr<UWorld>& Destination)
{
	if (IsTravelling())
	{
		return ELevelFlowTravelResult::AlreadyTravelling;
	}

	UWorld* const World = ObservedWorld.Get();
	if (State != RequiredState || !World || World->bIsTearingDown || GetGameInstance()->GetWorld() != World)
	{
		return ELevelFlowTravelResult::UnavailableInCurrentWorld;
	}

	const FString PackageName = Destination.ToSoftObjectPath().GetLongPackageName();
	if (PackageName.IsEmpty() || PackageName == UWorld::RemovePIEPrefix(World->GetPackage()->GetName())
		|| !FPackageName::DoesPackageExist(PackageName))
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Level flow cannot travel to the configured map '%s'."), *PackageName);
		return ELevelFlowTravelResult::InvalidDestination;
	}
	if (!TrySavePendingCombatReward())
	{
		ShowFlowNotice(LOCTEXT("RewardSaveFailed", "전투 보상을 저장하지 못했습니다. 저장 상태를 확인한 뒤 다시 시도해 주세요."));
		return ELevelFlowTravelResult::RewardSaveFailed;
	}

	SetState(TravelState);
	UGameplayStatics::OpenLevelBySoftObjectPtr(World, Destination);
	return ELevelFlowTravelResult::Queued;
}

ELevelFlowState ULevelFlowSubsystem::GetStateForWorld(const UWorld& World) const
{
	const FName PackageName(*UWorld::RemovePIEPrefix(World.GetPackage()->GetName()));
	if (PackageName == LobbyMap.ToSoftObjectPath().GetLongPackageFName())
	{
		return ELevelFlowState::Lobby;
	}
	if (PackageName == CombatMap.ToSoftObjectPath().GetLongPackageFName())
	{
		return ELevelFlowState::InGame;
	}
	return ELevelFlowState::Unavailable;
}

bool ULevelFlowSubsystem::IsTravelling() const
{
	return State == ELevelFlowState::LoadingCombat || State == ELevelFlowState::ReturningToLobby;
}

void ULevelFlowSubsystem::SetState(ELevelFlowState NewState)
{
	if (State != NewState)
	{
		State = NewState;
		UE_LOG(LogProjectYakuza, Display, TEXT("Level flow state: %s"), *UEnum::GetValueAsString(State));
	}
}

void ULevelFlowSubsystem::HandleActorsInitialized(const FActorsInitializedParams& Params)
{
	UWorld* const World = Params.World;
	if (!World || !World->IsGameWorld() || World->GetNetMode() != NM_Standalone
		|| World->GetGameInstance() != GetGameInstance() || ObservedWorld.Get() == World)
	{
		return;
	}

	StopObservingWorld();
	ObservedWorld = World;
	if (GetStateForWorld(*World) == ELevelFlowState::Lobby)
	{
		// 로비 위젯이 BeginPlay에서 프로필을 읽기 전에 보상을 정산한다.
		TrySavePendingCombatReward();
	}
	WorldBeginPlayHandle = World->OnWorldBeginPlay.AddUObject(this, &ThisClass::HandleWorldBeginPlay);
}

void ULevelFlowSubsystem::HandleWorldBeginPlay()
{
	UWorld* const World = ObservedWorld.Get();
	if (!World)
	{
		return;
	}

	// 월드 시작 처리와 영구 강화 적용은 새 월드마다 한 번만 실행한다.
	World->OnWorldBeginPlay.Remove(WorldBeginPlayHandle);
	WorldBeginPlayHandle.Reset();

	const ELevelFlowState PreviousState = State;
	SetState(GetStateForWorld(*World));
	if (State == ELevelFlowState::Lobby && PendingCombatReward > 0)
	{
		ShowFlowNotice(LOCTEXT("RewardSaveFailed", "전투 보상을 저장하지 못했습니다. 저장 상태를 확인한 뒤 다시 시도해 주세요."));
	}
	if (State != ELevelFlowState::InGame)
	{
		return;
	}

	// 테스트로 전투 맵을 직접 열 수 있다. 로비에서 출격한 경우에만 자동으로 복귀한다.
	bReturnToLobbyOnCombatEnd = PreviousState == ELevelFlowState::LoadingCombat;
	ApplyCombatEntryUpgrades(*World, true);
	if (!bReturnToLobbyOnCombatEnd && !bRetryLobbyUpgradesWhenReady)
	{
		return;
	}
	if (!ObserveCombatManager(*World) && bRetryLobbyUpgradesWhenReady)
	{
		bRetryLobbyUpgradesWhenReady = false;
		UE_LOG(LogProjectYakuza, Warning, TEXT("Could not retry lobby upgrades. Combat will use the existing stats."));
		ShowFlowNotice(LOCTEXT("UpgradeNotApplied", "이번 전투에 로비 강화를 적용하지 못했습니다."));
	}
}

void ULevelFlowSubsystem::HandleWorldBeginTearDown(UWorld* World)
{
	if (ObservedWorld.Get() == World)
	{
		StopObservingWorld();
		if (!IsTravelling())
		{
			SetState(ELevelFlowState::Unavailable);
		}
	}
}

void ULevelFlowSubsystem::ApplyCombatEntryUpgrades(UWorld& World, bool bAllowRetry)
{
	using LobbyPermanentUpgrades::EApplyResult;
	bRetryLobbyUpgradesWhenReady = false;
	APawn* const Player = UGameplayStatics::GetPlayerPawn(&World, 0);
	const EApplyResult Result = IsValid(Player)
		? LobbyPermanentUpgrades::ApplyToPlayer(*Player)
		: EApplyResult::PlayerNotReady;
	switch (Result)
	{
	case EApplyResult::Applied:
	case EApplyResult::NoUpgrades:
		return;
	case EApplyResult::PlayerNotReady:
		if (bAllowRetry)
		{
			bRetryLobbyUpgradesWhenReady = true;
			UE_LOG(LogProjectYakuza, Log, TEXT("Waiting to retry lobby upgrades when the combat player is ready."));
			return;
		}
		UE_LOG(LogProjectYakuza, Warning, TEXT("Player was still not ready for lobby upgrades at combat start. Using the existing stats."));
		break;
	case EApplyResult::DataUnavailable:
		UE_LOG(LogProjectYakuza, Warning, TEXT("Lobby upgrade data is unavailable. Combat will use the existing stats."));
		break;
	case EApplyResult::NoAuthority:
		UE_LOG(LogProjectYakuza, Warning, TEXT("Player has no authority to apply lobby upgrades. Using the existing stats."));
		break;
	}
	ShowFlowNotice(LOCTEXT("UpgradeNotApplied", "이번 전투에 로비 강화를 적용하지 못했습니다."));
}

bool ULevelFlowSubsystem::ObserveCombatManager(UWorld& World)
{
	TActorIterator<ACombatManager> Managers(&World);
	if (!Managers)
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Level flow found no CombatManager in '%s'."), *World.GetName());
		return false;
	}

	ACombatManager* const Manager = *Managers;
	++Managers;
	if (Managers)
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Level flow found multiple CombatManagers in '%s'."), *World.GetName());
		return false;
	}

	ObservedCombatManager = Manager;
	Manager->OnCombatStateChanged.AddUniqueDynamic(this, &ThisClass::HandleCombatStateChanged);
	HandleCombatStateChanged(Manager->GetCombatState());
	return true;
}

void ULevelFlowSubsystem::HandleCombatStateChanged(ECombatRunState CombatState)
{
	if (State != ELevelFlowState::InGame)
	{
		return;
	}

	if (CombatState == ECombatRunState::Running)
	{
		if (UWorld* const World = ObservedWorld.Get())
		{
			if (bReturnToLobbyOnCombatEnd)
			{
				TrackCombatReward(*World);
			}
			if (bRetryLobbyUpgradesWhenReady)
			{
				ApplyCombatEntryUpgrades(*World, false);
			}
		}
		return;
	}
	if (CombatState != ECombatRunState::Completed && CombatState != ECombatRunState::Failed)
	{
		return;
	}
	bRetryLobbyUpgradesWhenReady = false;
	if (!bReturnToLobbyOnCombatEnd)
	{
		return;
	}

	// 저장이나 맵 전환을 재시도하더라도 전투 결과는 한 번만 처리한다.
	bReturnToLobbyOnCombatEnd = false;
	// 전투가 끝나면 성장 컴포넌트가 사라지거나 값이 바뀔 수 있어 마지막으로 기록한 전투 중 누계를 사용한다.
	PendingCombatReward = EarnedCombatReward;
	if (!CombatGrowth.IsValid())
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Combat ended without a valid GrowthComponent. Settling the recorded reward of %lld."), PendingCombatReward);
	}
	StopTrackingCombatReward();
	UE_LOG(LogProjectYakuza, Display, TEXT("Level flow received combat result: %s"), *UEnum::GetValueAsString(CombatState));
	const ELevelFlowTravelResult Result = RequestReturnToLobby();
	if (Result != ELevelFlowTravelResult::Queued)
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Level flow could not return to the lobby: %s"), *UEnum::GetValueAsString(Result));
	}
}

void ULevelFlowSubsystem::TrackCombatReward(UWorld& World)
{
	if (CombatGrowth.IsValid())
	{
		return;
	}
	APawn* const Player = UGameplayStatics::GetPlayerPawn(&World, 0);
	UGrowthComponent* const Growth = IsValid(Player) ? Player->FindComponentByClass<UGrowthComponent>() : nullptr;
	if (!IsValid(Growth))
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Could not track combat rewards: the player has no GrowthComponent."));
		return;
	}
	CombatGrowth = Growth;
	// 현재 재화 보상은 증강 선택으로 지급되며, 지급 후 선택권 변경 이벤트가 발생한다.
	Growth->OnChoicesChanged.AddUniqueDynamic(this, &ThisClass::HandleCombatChoicesChanged);
	EarnedCombatReward = Growth->GetRewardCurrency();
}

void ULevelFlowSubsystem::HandleCombatChoicesChanged(int32 /* PendingChoices */)
{
	const ACombatManager* const Manager = ObservedCombatManager.Get();
	if (!bReturnToLobbyOnCombatEnd || !Manager)
	{
		return;
	}
	const ECombatRunState CombatState = Manager->GetCombatState();
	if (CombatState != ECombatRunState::Running && CombatState != ECombatRunState::BossBattle)
	{
		return;
	}
	// 성장 컴포넌트는 보상을 반영한 뒤 선택권 변경을 알린다. 이후 Pawn이 제거돼도 누계는 남긴다.
	if (const UGrowthComponent* const Growth = CombatGrowth.Get())
	{
		EarnedCombatReward = Growth->GetRewardCurrency();
	}
}

void ULevelFlowSubsystem::StopTrackingCombatReward()
{
	if (UGrowthComponent* const Growth = CombatGrowth.Get())
	{
		Growth->OnChoicesChanged.RemoveDynamic(this, &ThisClass::HandleCombatChoicesChanged);
	}
	CombatGrowth.Reset();
	EarnedCombatReward = 0;
}

bool ULevelFlowSubsystem::TrySavePendingCombatReward()
{
	if (PendingCombatReward <= 0)
	{
		if (PendingCombatReward < 0)
		{
			UE_LOG(LogProjectYakuza, Warning, TEXT("Ignoring invalid negative combat reward: %lld."), PendingCombatReward);
			PendingCombatReward = 0;
		}
		return true;
	}
	UProjectYakuzaProfileSubsystem* const Profile = GetGameInstance()->GetSubsystem<UProjectYakuzaProfileSubsystem>();
	if (!Profile || !Profile->SaveCombatReward(PendingCombatReward))
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Could not save combat reward of %lld."), PendingCombatReward);
		return false;
	}
	UE_LOG(LogProjectYakuza, Display, TEXT("Combat reward saved: %lld."), PendingCombatReward);
	PendingCombatReward = 0;
	return true;
}

void ULevelFlowSubsystem::ShowFlowNotice(const FText& Message)
{
	if (ULevelFlowNoticeWidget* const PreviousNotice = NoticeWidget.Get())
	{
		PreviousNotice->RemoveFromParent();
	}
	UWorld* const World = ObservedWorld.Get();
	APlayerController* const Player = World ? World->GetFirstPlayerController() : nullptr;
	if (!IsValid(Player) || !Player->IsLocalController())
	{
		return;
	}
	const TSubclassOf<ULevelFlowNoticeWidget> WidgetClass = NoticeWidgetClass.LoadSynchronous();
	if (!WidgetClass)
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Could not load level flow notice widget '%s'."), *NoticeWidgetClass.ToString());
		return;
	}
	if (ULevelFlowNoticeWidget* const Widget = CreateWidget<ULevelFlowNoticeWidget>(Player, WidgetClass))
	{
		NoticeWidget = Widget;
		Widget->ShowMessage(Message);
	}
}

void ULevelFlowSubsystem::StopObservingWorld()
{
	if (ULevelFlowNoticeWidget* const Widget = NoticeWidget.Get())
	{
		Widget->RemoveFromParent();
	}
	NoticeWidget.Reset();
	bReturnToLobbyOnCombatEnd = false;
	bRetryLobbyUpgradesWhenReady = false;
	StopTrackingCombatReward();
	if (ACombatManager* Manager = ObservedCombatManager.Get())
	{
		Manager->OnCombatStateChanged.RemoveDynamic(this, &ThisClass::HandleCombatStateChanged);
	}
	ObservedCombatManager.Reset();
	if (UWorld* World = ObservedWorld.Get())
	{
		World->OnWorldBeginPlay.Remove(WorldBeginPlayHandle);
	}
	WorldBeginPlayHandle.Reset();
	ObservedWorld.Reset();
}

#undef LOCTEXT_NAMESPACE
