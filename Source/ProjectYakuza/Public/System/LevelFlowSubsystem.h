#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "UObject/SoftObjectPtr.h"
#include "LevelFlowSubsystem.generated.h"

class ACombatManager;
class UGrowthComponent;
class ULevelFlowNoticeWidget;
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
	InvalidDestination,
	RewardSaveFailed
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
	void TrackCombatReward(UWorld& World);
	void StopTrackingCombatReward();
	bool TrySavePendingCombatReward();
	void ShowFlowNotice(const FText& Message);
	void StopObservingWorld();

	UFUNCTION()
	void HandleCombatStateChanged(ECombatRunState CombatState);

	UFUNCTION()
	void HandleCombatChoicesChanged(int32 PendingChoices);

	UPROPERTY(Config)
	TSoftObjectPtr<UWorld> LobbyMap;

	UPROPERTY(Config)
	TSoftObjectPtr<UWorld> CombatMap;

	UPROPERTY(Config)
	TSoftClassPtr<ULevelFlowNoticeWidget> NoticeWidgetClass;

	ELevelFlowState State = ELevelFlowState::Unavailable;
	bool bReturnToLobbyOnCombatEnd = false;
	bool bRetryLobbyUpgradesWhenReady = false;
	int64 EarnedCombatReward = 0;
	int64 PendingCombatReward = 0;
	TWeakObjectPtr<UGrowthComponent> CombatGrowth;
	TWeakObjectPtr<UWorld> ObservedWorld;
	TWeakObjectPtr<ACombatManager> ObservedCombatManager;
	TWeakObjectPtr<ULevelFlowNoticeWidget> NoticeWidget;
	FDelegateHandle ActorsInitializedHandle;
	FDelegateHandle WorldBeginPlayHandle;
	FDelegateHandle WorldTearDownHandle;
	FDelegateHandle TravelFailureHandle;
};
