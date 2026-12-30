#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UObject/SoftObjectPtr.h"
#include "LevelFlowSubsystem.generated.h"

class ACombatManager;
class UWorld;
struct FActorsInitializedParams;
enum class ECombatRunState : uint8;

UENUM(BlueprintType)
enum class ELevelFlowState : uint8
{
	Unavailable,
	Lobby,
	LoadingCombat,
	InGame,
	ReturningToLobby
};

UENUM(BlueprintType)
enum class ELevelFlowTravelResult : uint8
{
	Queued,
	AlreadyTravelling,
	UnavailableInCurrentWorld,
	InvalidDestination
};

/** Coordinates level travel for the standalone lobby and combat loop. */
UCLASS(Config = Game)
class PROJECTYAKUZA_API ULevelFlowSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// Queued means the request was accepted. The state changes to InGame after the destination starts.
	UFUNCTION(BlueprintCallable, Category = "Game Flow")
	ELevelFlowTravelResult RequestStartRun();

	UFUNCTION(BlueprintCallable, Category = "Game Flow")
	ELevelFlowTravelResult RequestReturnToLobby();

	UFUNCTION(BlueprintPure, Category = "Game Flow")
	ELevelFlowState GetFlowState() const { return State; }

private:
	ELevelFlowTravelResult RequestTravel(
		ELevelFlowState RequiredState,
		ELevelFlowState TravelState,
		const TSoftObjectPtr<UWorld>& Destination);
	ELevelFlowState GetStateForWorld(const UWorld& World) const;
	bool IsTravelling() const;
	void SetState(ELevelFlowState NewState);
	void HandleActorsInitialized(const FActorsInitializedParams& Params);
	void HandleWorldBeginPlay();
	void HandleWorldBeginTearDown(UWorld* World);
	void ApplyCombatEntryUpgrades(UWorld& World, bool bAllowRetry);
	bool ObserveCombatManager(UWorld& World);
	void StopObservingWorld();

	UFUNCTION()
	void HandleCombatStateChanged(ECombatRunState CombatState);

	UPROPERTY(Config)
	TSoftObjectPtr<UWorld> LobbyMap;

	UPROPERTY(Config)
	TSoftObjectPtr<UWorld> CombatMap;

	ELevelFlowState State = ELevelFlowState::Unavailable;
	bool bReturnToLobbyOnCombatEnd = false;
	bool bRetryLobbyUpgradesWhenReady = false;
	TWeakObjectPtr<UWorld> ObservedWorld;
	TWeakObjectPtr<ACombatManager> ObservedCombatManager;
	FDelegateHandle ActorsInitializedHandle;
	FDelegateHandle WorldBeginPlayHandle;
	FDelegateHandle WorldTearDownHandle;
	FDelegateHandle TravelFailureHandle;
};
