#pragma once

#include "CoreMinimal.h"
#include "Combat/Wave/EnemyStatScaling.h"
#include "Engine/DataAsset.h"
#include "StageWaveData.generated.h"

class AEnemyCharacter;
class AXPOrb;
class USkeletalMesh;
class UAnimInstance;
class UAnimSequence;
class UAnimSequenceTransformProviderData;

// Actor 클래스 없이도 생성할 수 있는 일반 적의 기본값이다.
USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FMassEnemyDefinition
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, Category="Stats")
	float MaxHealth = 100.f;

	UPROPERTY(EditAnywhere, Category="Stats")
	float AttackPower = 10.f;

	UPROPERTY(EditAnywhere, Category="Movement")
	float Speed = 180.f;

	UPROPERTY(EditAnywhere, Category="Movement")
	float AcceptanceRadius = 30.f;

	UPROPERTY(EditAnywhere, Category="Movement")
	float Radius = 42.f;

	UPROPERTY(EditAnywhere, Category="Movement")
	float HalfHeight = 96.f;

	UPROPERTY(EditAnywhere, Category="Movement")
	float WalkableFloorZ = 0.71f;

	UPROPERTY(EditAnywhere, Category = "Combat")
	bool bCanAttack = false;

	// 양쪽 캡슐 표면 사이의 최대 공격 거리.
	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "0.0", Units = "cm"))
	float AttackRange = 50.f;

	UPROPERTY(EditAnywhere, Category = "Combat", meta = (ClampMin = "0.01", Units = "s"))
	float AttackInterval = 1.f;

	UPROPERTY(EditAnywhere, Category="Reward")
	TSubclassOf<AXPOrb> OrbClass;

	UPROPERTY(EditAnywhere, Category="Reward")
	int32 XP = 0;

	UPROPERTY(EditAnywhere, Category="Display")
	TObjectPtr<USkeletalMesh> Mesh;

	UPROPERTY(EditAnywhere, Category="Display")
	TSubclassOf<UAnimInstance> AnimClass;

	// 지정하면 개별 AnimBP 대신 레이어 0의 기본 시퀀스와 레이어 1의 이동 Blend Space를 사용한다.
	UPROPERTY(EditAnywhere, Category="Display")
	TObjectPtr<UAnimSequenceTransformProviderData> MovementProvider;

	// 같은 Provider에 등록된 비루트 모션 시퀀스. 비워 두면 이동 표현만 사용한다.
	UPROPERTY(EditAnywhere, Category="Display", meta=(EditCondition="MovementProvider != nullptr"))
	TObjectPtr<UAnimSequence> AttackAnimation;

	// 공격 시작과 종료 양쪽에서 이동 자세와 섞는 시간.
	UPROPERTY(EditAnywhere, Category="Display", meta=(ClampMin="0", Units="s", EditCondition="AttackAnimation != nullptr"))
	float AttackBlendTime = 0.08f;

	static constexpr uint8 AttackLayer = 2;
	int32 FindAttackSequence() const;

	/** 인스턴스 애니메이션의 최소 화면 크기. 음수 기본값은 기존 설정을 유지한다. */
	UPROPERTY(EditAnywhere, Category="Display", meta=(ClampMin="-1", ClampMax="1"))
	float AnimationMinScreenSize = -1.f;

	UPROPERTY(EditAnywhere, Category="Display")
	bool bCastInstanceShadows = true;

	// 캡슐 중심 기준의 로컬 표시 보정값이다. 충돌 및 조준 위치에는 적용하지 않는다.
	UPROPERTY(EditAnywhere, Category="Display")
	FTransform MeshOffset;

	bool IsConfigured() const;
};

USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FEnemySpawnEntry
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Spawn")
	TSubclassOf<AEnemyCharacter> EnemyClass;

	// 같은 웨이브 안에서의 상대 가중치다. 0이면 선택하지 않는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Spawn", meta=(ClampMin="0"))
	float SpawnWeight = 1.f;

	// Mass를 선택하면 EnemyClass는 설정 전환용으로 보존한다. 잘못된 Mass 설정을 Actor로 자동 대체하지 않는다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Spawn")
	bool bUseMass = false;

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Spawn", meta=(EditCondition="bUseMass"))
	FMassEnemyDefinition MassEnemy;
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
