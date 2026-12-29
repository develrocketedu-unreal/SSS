#pragma once

#include "CoreMinimal.h"
#include "Combat/Enemy/EnemyTarget.h"
#include "Combat/Enemy/EnemyMovementSettings.h"
#include "MassEntityQuery.h"
#include "MassProcessor.h"
#include "Subsystems/WorldSubsystem.h"
#include "MassEnemySubsystem.generated.h"

class AXPOrb;
class AEnemySpawner;
class ANavigationData;
class AMassVisualizer;
struct FMassEnemyDefinition;
struct FEnemyStatScaling;

// 일반 적의 위치·체력·이동 상태 원본이다. 표시용 메시에서 게임 상태를 역산하지 않는다.
USTRUCT()
struct FEnemySimulationFragment : public FMassFragment
{
	GENERATED_BODY()

	FTransform Transform;
	FVector Velocity = FVector::ZeroVector;
	FVector Waypoint = FVector::ZeroVector;
	float Repath = 0;
	float Health = 0;
	float MaxHealth = 0;
	float AttackPower = 0;
	float Speed = 0;
	float AcceptanceRadius = 0;
	float Radius = 0;
	float HalfHeight = 0;
	int32 XP = 0;
	TWeakObjectPtr<UClass> OrbClass;
	TWeakObjectPtr<const ANavigationData> Nav;
};

UCLASS()
class UEnemyChaseProcessor : public UMassProcessor
{
	GENERATED_BODY()
public:
	UEnemyChaseProcessor();
private:
	virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager) override;
	virtual void Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context) override;
	FMassEntityQuery Query;
};

UCLASS()
class UEnemyAnimationProcessor : public UMassProcessor
{
	GENERATED_BODY()
public:
	UEnemyAnimationProcessor();
private:
	virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager) override;
	virtual void Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context) override;
	FMassEntityQuery Query;
};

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
	int32 Count() const;
	bool Overlaps(const FVector& Point, float Radius, float HalfHeight) const;
	bool Location(const FEnemyTarget& Target, FVector& Out) const;
	void Visit(const FVector& Start, const FVector& End, float Radius,
		TFunctionRef<void(FMassEntityHandle, const FEnemySimulationFragment&)> Callback) const;
	FMassEntityHandle Sweep(const FVector& Start, const FVector& End, float Radius, double Before) const;
	void Damage(FMassEntityHandle Entity, float Amount);

private:
	friend class UEnemyChaseProcessor;
	friend class UEnemyAnimationProcessor;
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
	};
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
