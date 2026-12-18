#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Templates/SubclassOf.h"
#include "TimerManager.h"
#include "EnemySpawner.generated.h"

class AEnemyCharacter;
class ATargetPoint;

UCLASS()
class PROJECTYAKUZA_API AEnemySpawner : public AActor
{
	GENERATED_BODY()

public:
	AEnemySpawner();
	
	UFUNCTION(BlueprintCallable, Category = "Enemy Spawner")
	void StartSpawning();

	UFUNCTION(BlueprintCallable, Category = "Enemy Spawner")
	void StopSpawning();

	UFUNCTION(BlueprintPure, Category = "Enemy Spawner")
	int32 GetAliveEnemyCount() const;

protected:
	// Called when the game starts or when spawned
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	void TrySpawnEnemy();
	void RemoveInvalidEnemies();

	UPROPERTY(EditAnywhere, Category = "Enemy Spawner")
	TSubclassOf<AEnemyCharacter> EnemyClass;

	UPROPERTY(EditInstanceOnly, Category = "Enemy Spawner")
	TArray<TObjectPtr<ATargetPoint>> SpawnPoints;

	UPROPERTY(EditAnywhere, Category = "Enemy Spawner", meta = (ClampMin = "0.01"))
	float SpawnInterval = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Enemy Spawner", meta = (ClampMin = "1"))
	int32 MaxAliveEnemies = 10;

	UPROPERTY(EditAnywhere, Category = "Enemy Spawner")
	bool bAutoStartSpawning = true;

	FTimerHandle SpawnTimerHandle;

	TArray<TWeakObjectPtr<AEnemyCharacter>> AliveEnemies;
};
