#pragma once

#include "CoreMinimal.h"
#include "Combat/Enemy/EnemyTarget.h"
#include "Combat/Enemy/EnemyAttackPlayback.h"
#include "Combat/Enemy/EnemyMovementSettings.h"
#include "MassArchetypeTypes.h"
#include "Subsystems/WorldSubsystem.h"
#include "MassEnemySubsystem.generated.h"

class AEnemySpawner;
class ACombatManager;
class AProjectYakuzaCharacter;
class UEnemyAttackProcessor;
class AMassVisualizer;
class ANavigationData;
class UEnemyAnimationProcessor;
class UEnemyChaseProcessor;
class USkeletalMeshComponent;
struct FEnemySimulationFragment;
struct FEnemyStatScaling;
struct FMassEnemyDefinition;
struct FMassEntityManager;

UCLASS()
class UMassEnemySubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()
public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(EWorldType::Type Type) const override;

	FEnemyTarget Spawn(AEnemySpawner& Owner, const FMassEnemyDefinition& Def, const FEnemyStatScaling& Scaling,
		const FVector& Location, const ANavigationData& Nav);
	void Clear();
	void UpdateAttackOwner(ACombatManager& Requester);
	int32 Count() const;
	bool Overlaps(const FVector& Point, float Radius, float HalfHeight) const;
	bool Location(const FEnemyTarget& Target, FVector& Out) const;
	void Visit(const FVector& Start, const FVector& End, float Radius,
		TFunctionRef<void(FMassEntityHandle, const FEnemySimulationFragment&)> Callback) const;
	FMassEntityHandle Sweep(const FVector& Start, const FVector& End, float Radius, double Before) const;

	/**
	 * 활성 상태인 Mass 적에게 피해를 적용한다.
	 *
	 * 실제 체력이 감소한 경우에만 성공을 반환한다.
	 * 사망 처리 및 경험치 오브 생성은 기존 방식을 유지한다.
	 *
	 * @return 피해 적용 성공 여부
	 */
	bool Damage(FMassEntityHandle Entity, float Amount);

private:
	friend class UEnemyChaseProcessor;
	friend class UEnemyAttackProcessor;
	friend class UEnemyAnimationProcessor;

	struct FEnemyAttackRequest
	{
		FMassEntityHandle Attacker;
		TWeakObjectPtr<AProjectYakuzaCharacter> Player;
		float Damage;
	};

	AProjectYakuzaCharacter* GetAttackTarget() const;
	bool QueuePlayerDamage(FMassEntityHandle Attacker, AProjectYakuzaCharacter* Player, float Damage);
	void FlushPlayerDamageRequests();
	TWeakObjectPtr<ACombatManager> AttackOwner;
	TArray<FEnemyAttackRequest> PendingAttackRequests;
	bool bFlushingDamage = false;

	UPROPERTY(Transient)
	TObjectPtr<UEnemyAttackProcessor> Attack;

	FIntPoint CellOf(const FVector& Position) const;
	FEnemyMovementSettings MovementSettings;
	FVector GoalProjectionExtent = FVector::ZeroVector;
	int32 RegisterVisual(const FMassEnemyDefinition& Def);
	void UpdateInstances(float DeltaTime);
	FEnemySimulationFragment* Find(FMassEntityHandle Entity) const;
	void Remove(FMassEntityHandle Entity);
	void MoveCell(FMassEntityHandle Entity, const FVector& Position);
	// 엔티티별 표시 자원과 공간 인덱스다. 개별 메시와 인스턴스 중 하나만 사용한다.
	struct FPresentation
	{
		FIntPoint Cell;
		TWeakObjectPtr<USkeletalMeshComponent> Mesh;
		FTransform Offset;
		int32 VisualIndex = INDEX_NONE;
		FTransform Previous = FTransform::Identity;
		FEnemyAttackPlayback Playback;
	};
	// 트랙 번호는 EndVisualChanges에서 배정되므로 가중치 적용은 그 뒤에 처리한다.
	struct FAttackLayerWeight
	{
		FMassEntityHandle Entity;
		float Weight;
	};
	TArray<FAttackLayerWeight> AttackLayerWeights;
	TMap<FMassEntityHandle, FPresentation> Active;
	TMap<FIntPoint, TArray<FMassEntityHandle>> Grid;
	// 중심점만 저장한 셀에서도 큰 적을 놓치지 않도록 조회 범위를 넓히는 보수적 상한이다.
	float MaxRadius = 0;
	TSharedPtr<FMassEntityManager> Manager;
	FMassArchetypeHandle Archetype;
	FMassArchetypeHandle AnimatedArchetype;
	TWeakObjectPtr<AMassVisualizer> Visualizer;
	bool bPendingRemoval = false;

	UPROPERTY(Transient)
	TObjectPtr<UEnemyAnimationProcessor> Animation;

	UPROPERTY(Transient)
	TObjectPtr<UEnemyChaseProcessor> Chase;
};
