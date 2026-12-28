#include "System/LevelFlowSubsystem.h"

#include "Combat/Wave/CombatManager.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"
#include "ProjectYakuza.h"
#include "UObject/Package.h"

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
	WorldBeginPlayHandle = World->OnWorldBeginPlay.AddUObject(this, &ThisClass::HandleWorldBeginPlay);
}

void ULevelFlowSubsystem::HandleWorldBeginPlay()
{
	UWorld* const World = ObservedWorld.Get();
	if (!World)
	{
		return;
	}

	const ELevelFlowState PreviousState = State;
	SetState(GetStateForWorld(*World));

	// Tests may open the combat map directly. Only a run requested from the lobby returns automatically.
	if (PreviousState == ELevelFlowState::LoadingCombat && State == ELevelFlowState::InGame)
	{
		ObserveCombatManager(*World);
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

void ULevelFlowSubsystem::ObserveCombatManager(UWorld& World)
{
	TActorIterator<ACombatManager> Managers(&World);
	if (!Managers)
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Automatic lobby return found no CombatManager in '%s'."), *World.GetName());
		return;
	}

	ACombatManager* const Manager = *Managers;
	++Managers;
	if (Managers)
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Automatic lobby return found multiple CombatManagers in '%s'."), *World.GetName());
		return;
	}

	ObservedCombatManager = Manager;
	Manager->OnCombatStateChanged.AddUniqueDynamic(this, &ThisClass::HandleCombatStateChanged);
	HandleCombatStateChanged(Manager->GetCombatState());
}

void ULevelFlowSubsystem::HandleCombatStateChanged(ECombatRunState CombatState)
{
	if (State != ELevelFlowState::InGame
		|| (CombatState != ECombatRunState::Completed && CombatState != ECombatRunState::Failed))
	{
		return;
	}

	UE_LOG(LogProjectYakuza, Display, TEXT("Level flow received combat result: %s"), *UEnum::GetValueAsString(CombatState));
	const ELevelFlowTravelResult Result = RequestReturnToLobby();
	if (Result != ELevelFlowTravelResult::Queued)
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Level flow could not return to the lobby: %s"), *UEnum::GetValueAsString(Result));
	}
}

void ULevelFlowSubsystem::StopObservingWorld()
{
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
