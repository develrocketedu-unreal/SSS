#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Templates/SubclassOf.h"
#include "TimerManager.h"
#include "EnemySpawner.generated.h"

class AEnemyCharacter;
class APlayerController;

UCLASS(Blueprintable)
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
	bool IsOutsidePlayerScreen(const APlayerController* PlayerController, const FVector& Location) const;

	UPROPERTY(EditAnywhere, Category = "Enemy Spawner")
	TSubclassOf<AEnemyCharacter> EnemyClass;

	UPROPERTY(EditAnywhere, Category = "Enemy Spawner", meta = (ClampMin = "0.01"))
	float SpawnInterval = 1.0f;

	UPROPERTY(EditAnywhere, Category = "Enemy Spawner", meta = (ClampMin = "1"))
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

	TArray<TWeakObjectPtr<AEnemyCharacter>> AliveEnemies;
};
