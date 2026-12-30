#pragma once

#include "CoreMinimal.h"
#include "Combat/Enemy/MassEnemyData.h"
#include "Combat/Wave/EnemyStatScaling.h"
#include "Engine/DataAsset.h"
#include "StageWaveData.generated.h"

class AEnemyCharacter;


USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FEnemySpawnEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Spawn", meta=(EditCondition="!bUseMass", EditConditionHides))
	TSubclassOf<AEnemyCharacter> EnemyClass;

	// 같은 웨이브 안에서의 상대 가중치다. 0이면 선택하지 않는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Spawn", meta=(ClampMin="0"))
	float SpawnWeight = 1.f;

	// Mass를 선택하면 EnemyClass는 설정 전환용으로 보존한다. 잘못된 Mass 설정을 Actor로 자동 대체하지 않는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Spawn")
	bool bUseMass = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Spawn", meta=(EditCondition="bUseMass", EditConditionHides))
	TObjectPtr<UMassEnemyData> MassEnemyData;

	// -1이면 적 데이터의 기본 보상을 사용한다. 0이면 이 항목의 오브 지급을 끈다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, AdvancedDisplay, Category="Spawn", meta=(ClampMin="-1", EditCondition="bUseMass", EditConditionHides))
	int32 XPOverride = INDEX_NONE;

	bool ResolveMassEnemy(FMassEnemyDefinition& Out) const;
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

	// 웨이브 시작 시점의 배율. 다음 웨이브까지 전투 시간에 따라 선형 보간한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Wave")
	FEnemyStatScaling StatScaling;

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

	EEnemyRank GetSpawnRank() const { return bIsFinalBoss ? EEnemyRank::Boss : EEnemyRank::MiniBoss; }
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

	// 검증된 데이터의 현재 웨이브와 전투 경과 시간(초)을 사용한다.
	FEnemyStatScaling GetSpawnScaling(int32 WaveIndex, double Elapsed) const;
};
