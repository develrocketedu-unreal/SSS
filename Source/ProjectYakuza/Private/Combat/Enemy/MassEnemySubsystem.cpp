#include "Combat/Enemy/MassEnemySubsystem.h"

#include "Combat/Enemy/EnemySpawner.h"
#include "Animation/AnimSequenceTransformProviderData.h"
#include "Engine/SkeletalMesh.h"
#include "MassRepresentationFragments.h"
#include "MassVisualizationComponent.h"
#include "MassVisualizer.h"
#include "Combat/Wave/StageWaveData.h"
#include "Components/SkeletalMeshComponent.h"
#include "Growth/XPOrb.h"
#include "MassEntitySubsystem.h"
#include "MassExecutor.h"
#include "MassProcessingContext.h"
#include "NavigationData.h"
#include "ProfilingDebugging/CsvProfiler.h"
#include "ProjectYakuza.h"
#include "Combat/Enemy/EnemySweep.h"

CSV_DEFINE_CATEGORY(EnemyMass, true);

namespace
{
	FIntPoint CellOf(const FVector& P)
	{
		return { FMath::FloorToInt32(P.X / 200.), FMath::FloorToInt32(P.Y / 200.) };
	}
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
	const UScriptStruct* AnimatedFragments[] = { FEnemySimulationFragment::StaticStruct(),
		FMassRepresentationAnimationFragment::StaticStruct(),
		FMassRepresentationAnimationBlendSpaceLayersFragment::StaticStruct() };
	AnimatedArchetype = Manager->CreateArchetype(AnimatedFragments);
	Animation = NewObject<UEnemyAnimationProcessor>(this);
	Animation->CallInitialize(this, Manager.ToSharedRef());
	Chase = NewObject<UEnemyChaseProcessor>(this);
	Chase->CallInitialize(this, Manager.ToSharedRef());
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

	const FMassEntityHandle Entity = Manager->CreateEntity(Def.MovementProvider ? AnimatedArchetype : Archetype);
	auto& Enemy = Manager->GetFragmentDataChecked<FEnemySimulationFragment>(Entity);
	Enemy.Transform = FTransform(Location);
	Enemy.Health = Enemy.MaxHealth = FMath::Max(1.f, Health);
	Enemy.AttackPower = Power;
	Enemy.Radius = Def.Radius;
	Enemy.HalfHeight = Def.HalfHeight;
	Enemy.Speed = Def.Speed;
	Enemy.AcceptanceRadius = Def.AcceptanceRadius;
	Enemy.XP = Def.XP;
	Enemy.OrbClass = Def.OrbClass.Get();
	Enemy.Nav = &Nav;
	const FIntPoint Cell = CellOf(Location);
	Active.Add(Entity, FPresentation{ Cell, Mesh, Def.MeshOffset, VisualIndex });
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
		// Explicit removal releases the animation track as well as the instance ID.
		auto Infos = Visualizer->GetVisualizationComponent().GetMutableInstanceVisualInfos();
		Infos[Item.VisualIndex].RemoveInstance(Entity, 0.f);
		bPendingRemoval = true;
	}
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
	// Long diagonal shots may span more empty cells than there are occupied cells.
	if ((double(High.X) - Low.X + 1.) * (double(High.Y) - Low.Y + 1.) > Grid.Num() * 4.)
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

void UMassEnemySubsystem::Damage(FMassEntityHandle Entity, float Amount)
{
	auto* Enemy = Find(Entity);
	if (!Enemy || !Active.Contains(Entity) || !FMath::IsFinite(Amount) || Amount <= 0)
	{
		return;
	}
	Enemy->Health = FMath::Clamp(Enemy->Health - Amount, 0.f, Enemy->MaxHealth);
	if (Enemy->Health > 0)
	{
		return;
	}

	// Remove first. Orb BeginPlay may immediately award XP and invoke game callbacks.
	const FVector Location = Enemy->Transform.GetLocation();
	const int32 XP = Enemy->XP;
	UClass* Orb = Enemy->OrbClass.Get();
	Remove(Entity);
	if (Orb && XP > 0 && !GetWorld()->bIsTearingDown)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Params.CustomPreSpawnInitialization = [XP](AActor* Actor) { CastChecked<AXPOrb>(Actor)->XPAmount = XP; };
		if (!GetWorld()->SpawnActor<AXPOrb>(Orb, Location, FRotator::ZeroRotator, Params))
		{
			UE_LOG(LogProjectYakuza, Warning, TEXT("Failed to spawn XP orb %s"), *Orb->GetName());
		}
	}
}

void UMassEnemySubsystem::Tick(float DeltaTime)
{
	if ((Active.IsEmpty() && !bPendingRemoval) || DeltaTime <= 0 || GetWorld()->IsPaused() || GetWorld()->bIsTearingDown)
	{
		return;
	}
	// Synchronous game-thread execution keeps navigation and the spatial index in one phase.
	{
		CSV_SCOPED_TIMING_STAT(EnemyMass, Chase);
		UE::Mass::FProcessingContext Context(*Manager, DeltaTime);
		UE::Mass::Executor::Run(*Chase, Context);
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
		else if (Pair.Value.Mesh.IsValid() && !Enemy->Velocity.IsZero())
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
