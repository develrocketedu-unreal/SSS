#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Templates/SubclassOf.h"
#include "Combat/Enemy/EnemyTarget.h"
#include "EnemySpawner.generated.h"

class AEnemyCharacter;
class ACombatManager;
class APlayerController;
struct FEnemyStatScaling;
struct FEnemySpawnEntry;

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
	// 일반 적은 항목별로 Actor 또는 Mass로 생성한다. 실패하면 비어 있는 대상을 반환한다.
	FEnemyTarget TrySpawnEnemy(const FEnemySpawnEntry& Entry, ACombatManager* Requester,
		const FEnemyStatScaling& Scaling);
	bool ClaimForManager(ACombatManager* Manager);
	void ReleaseManager(ACombatManager* Manager);
	bool IsControlledBy(const ACombatManager* Manager) const;
	// 제어권을 가진 매니저가 웨이브 데이터에서 선택한 적만 생성한다.
	AEnemyCharacter* TrySpawnEnemyOfClass(TSubclassOf<AEnemyCharacter> InEnemyClass,
		ACombatManager* Requester, const FEnemyStatScaling& Scaling);
	
	UFUNCTION(BlueprintPure, Category = "Enemy Spawner")
	int32 GetAliveEnemyCount() const;

protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	bool HasValidLocationSettings() const;
	bool IsOutsidePlayerScreen(const APlayerController* PlayerController, const FVector& Location) const;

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

	TWeakObjectPtr<ACombatManager> ActiveManager;
	bool bSpawning = false;

	TArray<TWeakObjectPtr<AEnemyCharacter>> AliveEnemies;
};
