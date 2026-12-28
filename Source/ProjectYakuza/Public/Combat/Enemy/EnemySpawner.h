#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Templates/SubclassOf.h"
#include "TimerManager.h"
#include "EnemySpawner.generated.h"

class AEnemyCharacter;
class ACombatManager;
class APlayerController;

UCLASS(Blueprintable)
class PROJECTYAKUZA_API AEnemySpawner : public AActor
{
	GENERATED_BODY()

public:
	AEnemySpawner();
	// 일반 적과 보스를 합산한 동시 생존 상한이다.
	static constexpr int32 HardMaxAliveEnemies = 1000;

	// 사망하거나 제거된 적을 목록에서 정리하고 생존 수를 반환한다.
	int32 RefreshAliveEnemyCount();
	bool ClaimForManager(ACombatManager* Manager);
	void ReleaseManager(ACombatManager* Manager);
	bool IsControlledBy(const ACombatManager* Manager) const;
	AEnemyCharacter* TrySpawnEnemyOfClass(TSubclassOf<AEnemyCharacter> InEnemyClass, ACombatManager* Requester);
	
	UFUNCTION(BlueprintCallable, Category = "Enemy Spawner")
	void StartSpawning();

	UFUNCTION(BlueprintCallable, Category = "Enemy Spawner")
	void StopSpawning();

	UFUNCTION(BlueprintPure, Category = "Enemy Spawner")
	int32 GetAliveEnemyCount() const;

protected:
	// 독립 모드의 자동 스폰 타이머는 이 액터의 수명에 맞춰 관리한다.
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void TrySpawnEnemy();
	bool HasValidLocationSettings() const;
	AEnemyCharacter* SpawnEnemyInternal(TSubclassOf<AEnemyCharacter> InEnemyClass);
	bool IsOutsidePlayerScreen(const APlayerController* PlayerController, const FVector& Location) const;

	UPROPERTY(EditAnywhere, Category = "Enemy Spawner")
	TSubclassOf<AEnemyCharacter> EnemyClass;

	UPROPERTY(EditAnywhere, Category = "Enemy Spawner", meta = (ClampMin = "0.01"))
	float SpawnInterval = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Enemy Spawner", meta = (ClampMin = "1", ClampMax = "1000"))
	int32 MaxAliveEnemies = 10;

	UPROPERTY(EditAnywhere, Category = "Enemy Spawner")
	bool bAutoStartSpawning = true;
	
	UPROPERTY(EditAnywhere, Category = "Enemy Spawner|Location", meta = (ClampMin = "0.0"))
	float MinSpawnRadius = 1000.0f;

	UPROPERTY(EditAnywhere, Category = "Enemy Spawner|Location", meta = (ClampMin = "1.0"))
	float MaxSpawnRadius = 1800.0f;
	
	UPROPERTY(EditAnywhere, Category = "Enemy Spawner|Location", meta = (ClampMin = "1", ClampMax = "100"))
	int32 MaxSpawnAttempts = 20;
	
	UPROPERTY(EditAnywhere, Category = "Enemy Spawner|Location")
	bool bSpawnOutsideScreen = false;

	UPROPERTY(EditAnywhere, Category = "Enemy Spawner|Location", meta = (ClampMin = "0.0"))
	float ScreenMargin = 150.0f;
	
	UPROPERTY(EditAnywhere, Category = "Enemy Spawner|Navigation")
	FVector NavProjectionExtent = FVector(100.0f, 100.0f, 200.0f);

	FTimerHandle SpawnTimerHandle;
	TWeakObjectPtr<ACombatManager> ActiveManager;
	bool bSpawning = false;

	TArray<TWeakObjectPtr<AEnemyCharacter>> AliveEnemies;
};
