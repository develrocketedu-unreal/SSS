#include "Combat/Projectile/ProjectileSubsystem.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Engine/HitResult.h"
#include "GameFramework/Actor.h"
#include "Stats/Stats.h"

void UProjectileSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	
	ActiveProjectiles.Reserve(256);
}

void UProjectileSubsystem::Deinitialize()
{
	ActiveProjectiles.Empty();

	Super::Deinitialize();
}

void UProjectileSubsystem::Tick(float DeltaTime)
{
	UWorld* World = GetWorld();
	
	if (!World || ActiveProjectiles.IsEmpty() || DeltaTime <= 0.0f)
	{
		return;
	}
	
	FCollisionObjectQueryParams ObjectQueryParams;
	
	ObjectQueryParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectQueryParams.AddObjectTypesToQuery(ECC_Pawn);
	
	for (int32 Index = ActiveProjectiles.Num() - 1; Index >= 0; --Index)
	{
		FProjectileData& Projectile = ActiveProjectiles[Index];
		
		AActor* SourceActor = Projectile.SourceActor.Get();
		
		if (!IsValid(SourceActor))
		{
			ActiveProjectiles.RemoveAtSwap(Index, 1, EAllowShrinking::No);
			continue;
		}
		
		const float SimulationTime = FMath::Min(DeltaTime, Projectile.RemainingLifeTime);
		
		const FVector Start = Projectile.Position;
		const FVector End = Start + Projectile.Velocity * SimulationTime;
		
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ProjectileSweep), false);
		QueryParams.AddIgnoredActor(SourceActor);
		
		FHitResult HitResult;
		
		const bool bHit = World->SweepSingleByObjectType(
			HitResult,
			Start,
			End,
			FQuat::Identity,
			ObjectQueryParams,
			FCollisionShape::MakeSphere(Projectile.CollisionRadius),
			QueryParams);
		
		if (bHit)
		{
#if ENABLE_DRAW_DEBUG
			DrawDebugPoint(World, HitResult.ImpactPoint, 15.0f, FColor::Red, false, 0.5f);
#endif
			
			ActiveProjectiles.RemoveAtSwap(Index, 1, EAllowShrinking::No);
			continue;
		}
		
		Projectile.Position = End;
		Projectile.RemainingLifeTime -= SimulationTime;
		
		if (Projectile.RemainingLifeTime <= 0.0f)
		{
			ActiveProjectiles.RemoveAtSwap(Index, 1, EAllowShrinking::No);
			continue;
		}
		
#if ENABLE_DRAW_DEBUG
		DrawDebugSphere(World, Projectile.Position, Projectile.CollisionRadius, 8, FColor::Green, false, 0.0f);
#endif
	}
}

bool UProjectileSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UProjectileSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UProjectileSubsystem, STATGROUP_Tickables);
}

bool UProjectileSubsystem::SpawnProjectile(const FProjectileSpawnParams& Params)
{
	if (!IsInitialized() || !IsValid(Params.SourceActor) || Params.SourceActor->GetWorld() != GetWorld())
	{
		return false;
	}
	
	if (Params.Position.ContainsNaN()
		|| Params.Direction.ContainsNaN()
		|| !FMath::IsFinite(Params.Speed)
		|| !FMath::IsFinite(Params.LifeTime)
		|| !FMath::IsFinite(Params.CollisionRadius)
		|| Params.Speed <= 0.0f
		|| Params.LifeTime <= 0.0f
		|| Params.CollisionRadius <= 0.0f)
	{
		return false;
	}
	
	const FVector Direction = Params.Direction.GetSafeNormal();
	
	if (Direction.IsNearlyZero())
	{
		return false;
	}
	
	FProjectileData& Projectile = ActiveProjectiles.AddDefaulted_GetRef();
	
	Projectile.Position = Params.Position;
	Projectile.Velocity = Direction * Params.Speed;

	Projectile.RemainingLifeTime = Params.LifeTime;
	Projectile.CollisionRadius = Params.CollisionRadius;

	Projectile.SourceActor = Params.SourceActor;

	return true;
}
