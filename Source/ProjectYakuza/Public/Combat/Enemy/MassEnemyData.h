#pragma once

#include "CoreMinimal.h"
#include "Combat/Enemy/EnemyRank.h"
#include "Engine/DataAsset.h"
#include "MassEnemyData.generated.h"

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

	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Stats")
	EEnemyRank EnemyRank = EEnemyRank::Normal;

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

	// 실제 재생 구간에서 타격할 위치. 0은 시작, 1은 종료다.
	UPROPERTY(EditAnywhere, Category="Combat", meta=(ClampMin="0", ClampMax="1", EditCondition="bCanAttack"))
	float AttackHitTimeRatio = 0.5f;

	// 공격 시작 방향을 기준으로 양쪽에 허용할 각도.
	UPROPERTY(EditAnywhere, Category="Combat", meta=(ClampMin="0", ClampMax="180", Units="deg", EditCondition="bCanAttack"))
	float AttackHalfAngle = 60.f;

	// 클립이 없는 적의 공격 준비와 회복을 합한 시간. 0이면 즉시 공격한다.
	UPROPERTY(EditAnywhere, Category="Combat", meta=(ClampMin="0", Units="s", EditCondition="bCanAttack && AttackAnimation == nullptr", EditConditionHides))
	float UnanimatedAttackDuration = 0.f;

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

UCLASS(BlueprintType)
class PROJECTYAKUZA_API UMassEnemyData : public UDataAsset
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Enemy", meta=(ShowOnlyInnerProperties))
	FMassEnemyDefinition Definition;
};
