#include "Combat/Enemy/MassEnemySubsystem.h"

#include "Combat/Enemy/EnemyAnimationProcessor.h"
#include "Combat/Enemy/EnemyAttackProcessor.h"
#include "Character/ProjectYakuzaCharacter.h"
#include "Combat/Wave/CombatManager.h"
#include "Kismet/GameplayStatics.h"
#include "Combat/Enemy/EnemyChaseProcessor.h"
#include "Combat/Enemy/EnemySimulationFragment.h"
#include "Combat/Enemy/EnemySpawner.h"
#include "Animation/AnimSequenceTransformProviderData.h"
#include "Animation/AnimSequence.h"
#include "Engine/SkeletalMesh.h"
#include "MassRepresentationFragments.h"
#include "MassVisualizationComponent.h"
#include "MassVisualizer.h"
#include "Combat/Wave/StageWaveData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Growth/XPOrb.h"
#include "MassEntityManager.h"
#include "MassEntitySubsystem.h"
#include "MassExecutor.h"
#include "MassProcessingContext.h"
#include "NavigationData.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "ProjectYakuza.h"
#include "Combat/Enemy/EnemySweep.h"

CSV_DEFINE_CATEGORY(EnemyMass, true);

FIntPoint UMassEnemySubsystem::CellOf(const FVector& P) const
{
	// 음수 좌표에서도 원점 양쪽의 셀 폭이 같도록 내림한다.
	return { FMath::FloorToInt32(P.X / MovementSettings.CellSize), FMath::FloorToInt32(P.Y / MovementSettings.CellSize) };
}

bool UMassEnemySubsystem::DoesSupportWorldType(EWorldType::Type Type) const
{
	return Type == EWorldType::Game || Type == EWorldType::PIE;
}

void UMassEnemySubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	UMassEntitySubsystem* Mass = Collection.InitializeDependency<UMassEntitySubsystem>();
	if (!ensure(Mass))
	{
		return;
	}
	Manager = Mass->GetMutableEntityManager().AsShared();
	const UScriptStruct* Fragments[] = { FEnemySimulationFragment::StaticStruct() };
	Archetype = Manager->CreateArchetype(Fragments);
	// 인스턴스 애니메이션을 쓰는 개체에만 레이어별 재생 상태를 추가한다.
	const UScriptStruct* AnimatedFragments[] = { FEnemySimulationFragment::StaticStruct(),
		FMassRepresentationAnimationFragment::StaticStruct(),
		FMassRepresentationAnimationBlendSpaceLayersFragment::StaticStruct() };
	AnimatedArchetype = Manager->CreateArchetype(AnimatedFragments);
	Animation = NewObject<UEnemyAnimationProcessor>(this);
	Animation->CallInitialize(this, Manager.ToSharedRef());
	Chase = NewObject<UEnemyChaseProcessor>(this);
	Chase->CallInitialize(this, Manager.ToSharedRef());
	Attack = NewObject<UEnemyAttackProcessor>(this);
	Attack->CallInitialize(this, Manager.ToSharedRef());
	PendingAttackRequests.Reserve(AEnemySpawner::HardMaxAliveEnemies);
}

void UMassEnemySubsystem::Deinitialize()
{
	Clear();
	Animation = nullptr;
	Chase = nullptr;
	Manager.Reset();
	Super::Deinitialize();
}

TStatId UMassEnemySubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UMassEnemySubsystem, STATGROUP_Tickables);
}

FEnemySimulationFragment* UMassEnemySubsystem::Find(FMassEntityHandle Entity) const
{
	if (!Manager || !Manager->IsEntityValid(Entity) || !Manager->IsEntityActive(Entity))
	{
		return nullptr;
	}
	auto* Enemy = Manager->GetFragmentDataPtr<FEnemySimulationFragment>(Entity);
	return Enemy && Enemy->Health > 0 ? Enemy : nullptr;
}

FEnemyTarget UMassEnemySubsystem::Spawn(AEnemySpawner& Owner, const FMassEnemyDefinition& Def,
	const FEnemyStatScaling& Scaling, const FVector& Location, const ANavigationData& Nav)
{
	const float Health = Def.MaxHealth * Scaling.HealthMultiplier;
	const float Power = Def.AttackPower * Scaling.AttackPowerMultiplier;
	if (!Manager || Manager->IsProcessing() || !Def.IsConfigured() || !Scaling.IsValid()
		|| !FMath::IsFinite(Health) || !FMath::IsFinite(Power) || Owner.GetWorld() != GetWorld())
	{
		return {};
	}

	USkeletalMeshComponent* Mesh = nullptr;
	if (Active.IsEmpty())
	{
		// 등록된 셀이 남아 있는 동안에는 같은 좌표계를 유지한다.
		MovementSettings = Owner.GetMovementSettings();
		GoalProjectionExtent = Owner.GetNavProjectionExtent();
		MaxRadius = 0;
	}
	int32 VisualIndex = INDEX_NONE;
	if (Def.MovementProvider)
	{
		VisualIndex = RegisterVisual(Def);
		if (VisualIndex == INDEX_NONE)
		{
			UE_LOG(LogProjectYakuza, Warning, TEXT("Mass visualization unavailable for %s"), *GetNameSafe(Def.Mesh));
			return {};
		}
	}
	else
	{
		Mesh = NewObject<USkeletalMeshComponent>(&Owner);
		Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		Mesh->SetGenerateOverlapEvents(false);
		Mesh->SetCanEverAffectNavigation(false);
		Mesh->SetSkeletalMeshAsset(Def.Mesh);
		Mesh->SetWorldTransform(Def.MeshOffset * FTransform(Location));
		if (Def.AnimClass)
		{
			Mesh->SetAnimInstanceClass(Def.AnimClass);
		}
		Mesh->RegisterComponent();
		if (!Mesh->IsRegistered())
		{
			Mesh->DestroyComponent();
			return {};
		}
	}

	// 표시 자원 준비가 실패했을 때 보이지 않는 적이 생존 수에 남지 않도록 생성 순서를 지킨다.
	const FMassEntityHandle Entity = Manager->CreateEntity(Def.MovementProvider ? AnimatedArchetype : Archetype);
	auto& Enemy = Manager->GetFragmentDataChecked<FEnemySimulationFragment>(Entity);
	Enemy.Transform = FTransform(Location);
	Enemy.EnemyRank = Def.EnemyRank;
	Enemy.Health = Enemy.MaxHealth = FMath::Max(1.f, Health);
	Enemy.AttackPower = Power;
	Enemy.bCanAttack = Def.bCanAttack;
	Enemy.AttackRange = Def.AttackRange;
	Enemy.AttackInterval = Def.AttackInterval;
	const float Length = Def.AttackAnimation ? Def.AttackAnimation->GetPlayLength() : Def.UnanimatedAttackDuration;
	Enemy.AttackDuration = FMath::Min(Length, Def.AttackInterval);
	Enemy.HitTime = Enemy.AttackDuration * Def.AttackHitTimeRatio;
	Enemy.AttackFacingCos = FMath::Cos(FMath::DegreesToRadians(Def.AttackHalfAngle));
	Enemy.RemainingAttackCooldown = 0.f;
	Enemy.Radius = Def.Radius;
	Enemy.HalfHeight = Def.HalfHeight;
	Enemy.Speed = Def.Speed;
	Enemy.AcceptanceRadius = Def.AcceptanceRadius;
	Enemy.XP = Def.XP;
	Enemy.OrbClass = Def.OrbClass.Get();
	Enemy.Nav = &Nav;
	const FIntPoint Cell = CellOf(Location);
	auto& Item = Active.Add(Entity, FPresentation{ Cell, Mesh, Def.MeshOffset, VisualIndex });
	if (Def.AttackAnimation)
	{
		Item.Playback.SequenceIndex = Def.FindAttackSequence();
		Item.Playback.Length = Length;
		Item.Playback.BlendTime = Def.AttackBlendTime;
	}
	Grid.FindOrAdd(Cell).Add(Entity);
	MaxRadius = FMath::Max(MaxRadius, Def.Radius);
	return { nullptr, GetWorld(), Entity };
}

void UMassEnemySubsystem::MoveCell(FMassEntityHandle Entity, const FVector& Position)
{
	const FIntPoint Cell = CellOf(Position);
	FPresentation& Item = Active.FindChecked(Entity);
	if (Item.Cell != Cell)
	{
		auto& Bucket = Grid.FindChecked(Item.Cell);
		Bucket.RemoveSingleSwap(Entity, EAllowShrinking::No);
		if (Bucket.IsEmpty())
		{
			Grid.Remove(Item.Cell);
		}
		Grid.FindOrAdd(Cell).Add(Entity);
		Item.Cell = Cell;
	}
}

void UMassEnemySubsystem::Remove(FMassEntityHandle Entity)
{
	FPresentation Item;
	if (!Active.RemoveAndCopyValue(Entity, Item))
	{
		return;
	}
	auto& Bucket = Grid.FindChecked(Item.Cell);
	Bucket.RemoveSingleSwap(Entity, EAllowShrinking::No);
	if (Bucket.IsEmpty())
	{
		Grid.Remove(Item.Cell);
	}
	if (Item.Mesh.IsValid())
	{
		Item.Mesh->DestroyComponent();
	}
	if (Item.VisualIndex != INDEX_NONE && Visualizer.IsValid())
	{
		// 인스턴스와 연결된 애니메이션 트랙도 함께 반납한다.
		auto Infos = Visualizer->GetVisualizationComponent().GetMutableInstanceVisualInfos();
		Infos[Item.VisualIndex].RemoveInstance(Entity, 0.f);
		bPendingRemoval = true;
	}
	// 처리 중에는 실제 파괴만 지연한다. 이 시점에는 생존 목록과 공간 인덱스에서 이미 빠져 있다.
	if (Manager->IsEntityValid(Entity))
	{
		if (Manager->IsProcessing())
		{
			Manager->Defer().DestroyEntity(Entity);
		}
		else
		{
			Manager->DestroyEntity(Entity);
		}
	}
}

void UMassEnemySubsystem::Clear()
{
	AttackOwner.Reset();
	PendingAttackRequests.Reset();
	AttackLayerWeights.Reset();
	Attack = nullptr;
	TArray<FMassEntityHandle> Keys;
	Active.GenerateKeyArray(Keys);
	for (auto Entity : Keys)
	{
		Remove(Entity);
	}
	MaxRadius = 0;
	if (Visualizer.IsValid() && !GetWorld()->bIsTearingDown)
	{
		Visualizer->Destroy();
	}
	Visualizer.Reset();
	bPendingRemoval = false;
}

int32 UMassEnemySubsystem::Count() const
{
	int32 Alive = 0;
	for (const auto& Pair : Active)
	{
		Alive += Find(Pair.Key) != nullptr;
	}
	return Alive;
}

bool UMassEnemySubsystem::Location(const FEnemyTarget& Target, FVector& Out) const
{
	if (Target.World.Get() == GetWorld() && Active.Contains(Target.Entity))
	{
		if (const auto* Enemy = Find(Target.Entity))
		{
			Out = Enemy->Transform.GetLocation();
			return true;
		}
	}
	return false;
}

void UMassEnemySubsystem::Visit(const FVector& Start, const FVector& End, float Radius,
	TFunctionRef<void(FMassEntityHandle, const FEnemySimulationFragment&)> Callback) const
{
	if (Grid.IsEmpty())
	{
		return;
	}
	const FVector Extent(Radius + MaxRadius);
	const FIntPoint Low = CellOf(Start.ComponentMin(End) - Extent);
	const FIntPoint High = CellOf(Start.ComponentMax(End) + Extent);
	auto VisitCell = [&](const TArray<FMassEntityHandle>& Bucket)
	{
		for (auto Entity : Bucket)
		{
			if (const auto* Enemy = Find(Entity))
			{
				Callback(Entity, *Enemy);
			}
		}
	};
	// 긴 대각선 이동으로 후보 영역이 커지면 빈 셀을 순회하는 대신 사용 중인 셀을 걸러낸다.
	if ((double(High.X) - Low.X + 1.) * (double(High.Y) - Low.Y + 1.) > Grid.Num() * MovementSettings.OccupiedCellScanRatio)
	{
		for (const auto& Pair : Grid)
		{
			if (FMath::IsWithinInclusive(Pair.Key.X, Low.X, High.X)
				&& FMath::IsWithinInclusive(Pair.Key.Y, Low.Y, High.Y))
			{
				VisitCell(Pair.Value);
			}
		}
		return;
	}
	for (int32 X = Low.X; X <= High.X; ++X)
	{
		for (int32 Y = Low.Y; Y <= High.Y; ++Y)
		{
			if (const auto* Bucket = Grid.Find({X,Y}))
			{
				VisitCell(*Bucket);
			}
		}
	}
}

bool UMassEnemySubsystem::Overlaps(const FVector& Point, float Radius, float HalfHeight) const
{
	bool bOccupied = false;
	Visit(Point, Point, Radius, [&](auto, const auto& Enemy)
	{
		const FVector D = Point - Enemy.Transform.GetLocation();
		const double Z = FMath::Max(0., FMath::Abs(D.Z) - (HalfHeight - Radius + Enemy.HalfHeight - Enemy.Radius));
		bOccupied |= D.SizeSquared2D() + Z * Z < FMath::Square(Radius + Enemy.Radius);
	});
	return bOccupied;
}

FMassEntityHandle UMassEnemySubsystem::Sweep(const FVector& Start, const FVector& End, float Radius, double Before) const
{
	FMassEntityHandle Hit;
	Visit(Start, End, Radius, [&](auto Entity, const auto& Enemy)
	{
		const double Time = EnemySweep::FirstHit(Start - Enemy.Transform.GetLocation(), End - Start,
			Enemy.Radius + Radius, Enemy.HalfHeight - Enemy.Radius);
		if (Time <= 1. && Time < Before)
		{
			Before = Time;
			Hit = Entity;
		}
	});
	return Hit;
}

bool UMassEnemySubsystem::Damage(FMassEntityHandle Entity, float Amount)
{
	auto* Enemy = Find(Entity);

	// 제거된 엔티티 및 비정상적인 피해 요청을 차단한다.
	if (!Enemy || !Active.Contains(Entity) || !FMath::IsFinite(Amount) || Amount <= 0.0f)
	{
		return false;
	}

	// 이미 사망했거나 체력 데이터가 유효하지 않은 경우
	// 관통 횟수를 소비하지 않도록 실패를 반환한다.
	if (!FMath::IsFinite(Enemy->Health) || !FMath::IsFinite(Enemy->MaxHealth) || Enemy->Health <= 0.0f || Enemy->MaxHealth <= 0.0f)
	{
		return false;
	}

	// 실제 체력 감소 여부를 확인하기 위해 이전 체력을 보관한다.
	const float PreviousHealth = Enemy->Health;

	// 기존 Mass 적 피해 계산 방식을 유지한다.
	Enemy->Health = FMath::Clamp(Enemy->Health - Amount, 0.0f, Enemy->MaxHealth);

	// 부동소수점 정밀도 등의 이유로 실제 체력이 감소하지 않았다면
	// 유효한 피해로 처리하지 않는다.
	if (Enemy->Health >= PreviousHealth)
	{
		return false;
	}

	// 적이 생존한 경우 피해 적용 성공을 반환한다.
	if (Enemy->Health > 0.0f)
	{
		return true;
	}

	// 오브의 BeginPlay에서 즉시 XP 지급과 후속 호출이
	// 일어날 수 있어 적을 먼저 제거한다.
	const FVector Location = Enemy->Transform.GetLocation();
	const int32 XP = Enemy->XP;
	UClass* Orb = Enemy->OrbClass.Get();

	Remove(Entity);

	// 엔티티 제거 이후에는 Enemy 포인터에 접근하지 않는다.
	if (Orb && XP > 0 && !GetWorld()->bIsTearingDown)
	{
		if (!AXPOrb::TrySpawn(GetWorld(), Orb, Location, XP))
		{
			UE_LOG(LogProjectYakuza, Warning, TEXT("Failed to spawn XP orb %s"), *Orb->GetName());
		}
	}

	// 경험치 오브 생성 결과와 무관하게
	// 적에게 피해를 적용하고 처치한 사실은 유지된다.
	return true;
}

void UMassEnemySubsystem::UpdateAttackOwner(ACombatManager& Requester)
{
	if (Requester.GetWorld() != GetWorld() || (AttackOwner.IsValid() && AttackOwner.Get() != &Requester))
	{
		return;
	}
	if (!Manager || !Requester.GetEnemyAttackTarget())
	{
		AttackOwner.Reset();
		PendingAttackRequests.Reset();
		return;
	}
	// 같은 월드에서 스포너가 교체되어 Clear 이후 새 전투가 시작될 수 있다.
	if (!Attack)
	{
		Attack = NewObject<UEnemyAttackProcessor>(this);
		Attack->CallInitialize(this, Manager.ToSharedRef());
	}
	AttackOwner = &Requester;
}

AProjectYakuzaCharacter* UMassEnemySubsystem::GetAttackTarget() const
{
	UWorld* World = GetWorld();
	const ACombatManager* Owner = AttackOwner.Get();
	if (!Owner || !Manager || !IsValid(World) || World->bIsTearingDown || World->IsPaused())
	{
		return nullptr;
	}
	auto* Player = Cast<AProjectYakuzaCharacter>(Owner->GetEnemyAttackTarget());
	return IsValid(Player) && Player->GetWorld() == World
		&& UGameplayStatics::GetPlayerCharacter(World, 0) == Player ? Player : nullptr;
}

bool UMassEnemySubsystem::QueuePlayerDamage(FMassEntityHandle Attacker, AProjectYakuzaCharacter* Player, float Damage)
{
	if (!IsValid(Player) || !FMath::IsFinite(Damage) || Damage <= 0.f
		|| !Active.Contains(Attacker) || GetAttackTarget() != Player)
	{
		return false;
	}
	if (!ensureMsgf(PendingAttackRequests.Num() < AEnemySpawner::HardMaxAliveEnemies,
		TEXT("Mass attack requests exceeded the alive enemy limit")))
	{
		return false;
	}
	PendingAttackRequests.Add(FEnemyAttackRequest{ Attacker, Player, Damage });
	return true;
}

void UMassEnemySubsystem::FlushPlayerDamageRequests()
{
	CSV_SCOPED_TIMING_STAT(EnemyMass, AttackDamage);
	TGuardValue<bool> Guard(bFlushingDamage, true);
	// GAS 콜백이 전투나 월드를 정리해도 순회 중인 배열은 유지한다.
	TArray<FEnemyAttackRequest> Batch = MoveTemp(PendingAttackRequests);
	const TWeakObjectPtr<ACombatManager> Owner = AttackOwner;
	for (const FEnemyAttackRequest& Request : Batch)
	{
		AProjectYakuzaCharacter* Player = Request.Player.Get();
		if (!IsValid(this) || !Manager || Manager->IsProcessing() || Owner != AttackOwner
			|| !Player || GetAttackTarget() != Player || !Player->CanReceiveEnemyDamage())
		{
			break;
		}
		if (Active.Contains(Request.Attacker) && Find(Request.Attacker))
		{
			Player->ReceiveEnemyDamage(Request.Damage);
		}
	}
	Batch.Reset();
	PendingAttackRequests = MoveTemp(Batch);
}

void UMassEnemySubsystem::Tick(float DeltaTime)
{
	// 마지막 적이 사라져도 인스턴스 삭제 요청을 반영할 때까지 표시 단계를 한 번 더 실행한다.
	if (bFlushingDamage || !Manager || (Active.IsEmpty() && !bPendingRemoval)
		|| !FMath::IsFinite(DeltaTime) || DeltaTime <= 0 || GetWorld()->IsPaused() || GetWorld()->bIsTearingDown)
	{
		return;
	}
	// 추적이 갱신한 위치와 공간 인덱스를 같은 프레임의 표시 단계에서 사용한다.
	{
		CSV_SCOPED_TIMING_STAT(EnemyMass, Chase);
		UE::Mass::FProcessingContext Context(*Manager, DeltaTime);
		UE::Mass::Executor::Run(*Chase, Context);
	}
	// 전투 종료 후에도 이미 시작한 모션은 타격 없이 끝내고 이동 잠금을 해제한다.
	if (!Active.IsEmpty() && IsValid(Attack))
	{
		PendingAttackRequests.Reset();
		{
			CSV_SCOPED_TIMING_STAT(EnemyMass, Attack);
			UE::Mass::FProcessingContext Context(*Manager, DeltaTime);
			UE::Mass::Executor::Run(*Attack, Context);
		}
		CSV_CUSTOM_STAT(EnemyMass, AttackRequests, PendingAttackRequests.Num(), ECsvCustomStatOp::Set);
		FlushPlayerDamageRequests();
		if (!IsValid(this) || !Manager || !IsValid(GetWorld()) || GetWorld()->bIsTearingDown
			|| (Active.IsEmpty() && !bPendingRemoval))
		{
			return;
		}
	}
	CSV_SCOPED_TIMING_STAT(EnemyMass, Presentation);
	TArray<FMassEntityHandle, TInlineAllocator<4>> Deleted;
	for (auto& Pair : Active)
	{
		const auto* Enemy = Find(Pair.Key);
		if (!Enemy)
		{
			Deleted.Add(Pair.Key);
		}
		else if (Pair.Value.Mesh.IsValid() && (!Enemy->Velocity.IsZero() || Enemy->IsAttacking()))
		{
			Pair.Value.Mesh->SetWorldTransform(Pair.Value.Offset * Enemy->Transform);
		}
	}
	for (auto Entity : Deleted)
	{
		Remove(Entity);
	}
	UpdateInstances(DeltaTime);
}
