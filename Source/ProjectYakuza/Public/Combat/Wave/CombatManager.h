#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "CombatManager.generated.h"

class AEnemyCharacter;
class AEnemySpawner;
class ABaseCharacter;
class UStageWaveData;

UENUM(BlueprintType)
enum class ECombatRunState : uint8
{
	Idle, Waiting, Running, BossBattle, Completed, Failed, Stopped
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FCombatStateChanged, ECombatRunState, NewState);
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FCombatWaveChanged, int32, WaveNumber, FName, WaveName);

// 한 스테이지의 웨이브 진행과 보스 등장, 전투 종료를 관리한다.
UCLASS(Blueprintable)
class PROJECTYAKUZA_API ACombatManager : public AActor
{
	GENERATED_BODY()

public:
	ACombatManager();

	UFUNCTION(BlueprintCallable, Category="Combat")
	bool StartCombat();

	UFUNCTION(BlueprintCallable, Category="Combat")
	void StopCombat();

	// 전투 중이며 스포너 제어권을 보유한 경우에만 처음 확정한 플레이어를 반환한다.
	ABaseCharacter* GetEnemyAttackTarget() const;

	UFUNCTION(BlueprintPure, Category="Combat")
	float GetElapsedCombatTime() const { return static_cast<float>(Elapsed); }

	// 시작 전에는 0, 첫 웨이브부터는 1을 기준으로 표시한다.
	UFUNCTION(BlueprintPure, Category="Combat")
	int32 GetCurrentWaveNumber() const { return WaveIndex + 1; }

	UFUNCTION(BlueprintPure, Category="Combat")
	FName GetCurrentWaveName() const;

	UFUNCTION(BlueprintPure, Category="Combat")
	ECombatRunState GetCombatState() const { return State; }

	UFUNCTION(BlueprintPure, Category="Combat")
	int32 GetAliveEnemyCount() const;

	UFUNCTION(BlueprintPure, Category="Combat")
	FString GetFailureReason() const { return FailureReason; }

	UPROPERTY(BlueprintAssignable, Category="Combat")
	FCombatStateChanged OnCombatStateChanged;

	UPROPERTY(BlueprintAssignable, Category="Combat")
	FCombatWaveChanged OnWaveChanged;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;

private:
	UPROPERTY(EditInstanceOnly, Category="Combat")
	TObjectPtr<AEnemySpawner> EnemySpawner;

	UPROPERTY(EditAnywhere, Category="Combat")
	TObjectPtr<UStageWaveData> StageData;

	UPROPERTY(EditAnywhere, Category="Combat")
	bool bAutoStartCombat = true;

	UPROPERTY(EditAnywhere, Category="Combat", meta=(ClampMin="0.01", Units="s"))
	float SpawnUpdateInterval = 0.1f;

	// 한 번 갱신할 때 보스와 일반 적이 공유하는 스폰 요청 횟수다.
	UPROPERTY(EditAnywhere, Category="Combat", meta=(ClampMin="1"))
	int32 MaxSpawnAttemptsPerUpdate = 3;

	// 위치 탐색 실패 등으로 이월할 수 있는 일반 적 수를 제한한다.
	UPROPERTY(EditAnywhere, Category="Combat", meta=(ClampMin="1"))
	float MaxSpawnBudget = 6.f;

	UPROPERTY(EditAnywhere, Category="Combat", meta=(ClampMin="0.01", Units="s"))
	float BossSpawnRetryTimeout = 10.f;

	UPROPERTY(EditAnywhere, Category="Combat", meta=(ClampMin="0.01", Units="s"))
	float PlayerReadyTimeout = 10.f;

	bool IsActive() const;
	FString ValidateSetup() const;
	void SetState(ECombatRunState NewState);
	void Fail(const FString& Reason);
	bool CheckPlayer(float DeltaSeconds);
	void UpdateSpawns(double UpdateDelta);
	void HandleBossDeath(AEnemyCharacter* Boss);
	void ClearBossBindings();

	ECombatRunState State = ECombatRunState::Idle;
	FString FailureReason;
	TWeakObjectPtr<ABaseCharacter> Player;
	TArray<TWeakObjectPtr<AEnemyCharacter>> ActiveBosses;
	TWeakObjectPtr<AEnemyCharacter> FinalBoss;
	bool bFinalBossKilled = false;
	int32 WaveIndex = INDEX_NONE;
	int32 NextBoss = 0;
	double WaitTime = 0;
	double Elapsed = 0;
	double UpdateAccumulator = 0;
	double SpawnBudget = 0;
	double BossRetryStart = -1;
};
