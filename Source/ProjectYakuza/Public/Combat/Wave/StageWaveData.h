#pragma once

#include "CoreMinimal.h"
#include "Engine/DataAsset.h"
#include "StageWaveData.generated.h"

class AEnemyCharacter;

USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FEnemySpawnEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Spawn")
	TSubclassOf<AEnemyCharacter> EnemyClass;

	// 같은 웨이브 안에서의 상대 가중치다. 0이면 선택하지 않는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Spawn", meta=(ClampMin="0"))
	float SpawnWeight = 1.f;
};

USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FWaveDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wave")
	FName WaveName = NAME_None;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wave", meta=(ClampMin="0", Units="s"))
	float StartTime = 0.f;

	// 초당 생성할 일반 적 수다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wave", meta=(ClampMin="0"))
	float SpawnRate = 1.f;

	// 이전 웨이브에서 살아남은 일반 적도 포함한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wave", meta=(ClampMin="0", ClampMax="1000"))
	int32 MaxAliveEnemies = 50;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wave")
	TArray<FEnemySpawnEntry> EnemyEntries;

	// 0~1 사이의 난수로 항목을 고른다. 1이면 마지막 유효 항목을 사용한다.
	int32 SelectEntry(double Roll) const;
};

USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FBossSpawnEvent
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss", meta=(ClampMin="0", Units="s"))
	float SpawnTime = 300.f;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss")
	TSubclassOf<AEnemyCharacter> BossClass;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Boss")
	bool bIsFinalBoss = false;
};

UCLASS(BlueprintType)
class PROJECTYAKUZA_API UStageWaveData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Stage", meta=(Units="s"))
	float StageDuration = 1200.f;

	// 첫 웨이브는 0초에 시작하며 이후 시작 시각은 오름차순으로 지정한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Stage")
	TArray<FWaveDefinition> Waves;

	// 최종 보스가 있다면 마지막 이벤트의 시각을 StageDuration과 맞춘다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Stage")
	TArray<FBossSpawnEvent> BossEvents;

	FString GetValidationError() const;
};
