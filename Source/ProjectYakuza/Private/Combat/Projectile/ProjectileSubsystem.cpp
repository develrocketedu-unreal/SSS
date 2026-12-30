#include "Combat/Projectile/ProjectileSubsystem.h"

#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "DrawDebugHelpers.h"
#include "Engine/World.h"
#include "Engine/HitResult.h"
#include "GameFramework/Actor.h"
#include "Stats/Stats.h"
#include "AbilitySystemInterface.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "AbilitySystem/ProjectGameplayTags.h"
#include "Character/EnemyCharacter.h"
#include "Combat/Enemy/MassEnemySubsystem.h"
#include "Combat/Enemy/EnemySweep.h"
#include "HAL/IConsoleManager.h"
#include "GameplayEffect.h"
#include "GameplayEffectTypes.h"
#include "ProjectYakuza.h"

namespace
{
	TAutoConsoleVariable<int32> ProjectileReserve(TEXT("Yakuza.Projectile.Reserve"), 256,
		TEXT("Initial projectile capacity for the next game world. Zero disables preallocation."));
#if ENABLE_DRAW_DEBUG
	TAutoConsoleVariable<int32> ProjectileDebugSegments(TEXT("Yakuza.Projectile.DebugSegments"), 8,
		TEXT("Projectile debug sphere segments. Zero disables projectile debug drawing."));
	constexpr float ImpactPointSize = 15.f;
	constexpr float ImpactDisplaySeconds = 0.5f;
#endif
}

void UProjectileSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	
	ActiveProjectiles.Reserve(FMath::Max(0, ProjectileReserve.GetValueOnGameThread()));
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
#if ENABLE_DRAW_DEBUG
	const int32 DebugSegments = ProjectileDebugSegments.GetValueOnGameThread();
#endif
	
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
		
		// 월드와 Mass의 첫 충돌 시각을 비교한다. 같은 시각이면 벽을 포함한 월드 충돌을 우선한다.
		if (auto* Mass = World->GetSubsystem<UMassEnemySubsystem>())
		{
			const auto Entity = Mass->Sweep(Start, End, Projectile.CollisionRadius, bHit ? HitResult.Time : EnemySweep::NoHit);
			if (Entity.IsSet())
			{
				const auto HitProjectile = Projectile;
				ActiveProjectiles.RemoveAtSwap(Index, 1, EAllowShrinking::No);
				const auto* Source = Cast<IAbilitySystemInterface>(SourceActor);
				if (Source && IsValid(Source->GetAbilitySystemComponent()) && HitProjectile.DamageEffectClass.IsValid())
				{
					// Mass 일반 적은 ASC가 없어 기본탄의 수치 피해만 적용한다.
					Mass->Damage(Entity, HitProjectile.Damage);
				}
				continue;
			}
		}

		if (bHit)
		{
#if ENABLE_DRAW_DEBUG
			if (DebugSegments > 0)
			{
				DrawDebugPoint(World, HitResult.ImpactPoint, ImpactPointSize, FColor::Red, false, ImpactDisplaySeconds);
			}
#endif
			const FProjectileData HitProjectile = Projectile;
			ActiveProjectiles.RemoveAtSwap(Index, 1, EAllowShrinking::No);
			ApplyProjectileDamage(HitProjectile, HitResult);
			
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
		if (DebugSegments > 0)
		{
			DrawDebugSphere(World, Projectile.Position, Projectile.CollisionRadius, DebugSegments, FColor::Green, false, 0.0f);
		}
#endif
	}
}

bool UProjectileSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UProjectileSubsystem::ApplyProjectileDamage(const FProjectileData& Projectile, const FHitResult& HitResult)
{
	AActor* SourceActor = Projectile.SourceActor.Get();
	AActor* TargetActor = HitResult.GetActor();

	if (!IsValid(SourceActor) || !IsValid(TargetActor) || SourceActor == TargetActor)
	{
		return;
	}
	
	AEnemyCharacter* TargetEnemy = Cast<AEnemyCharacter>(TargetActor);

	if (!IsValid(TargetEnemy) || TargetEnemy->IsDead())
	{
		return;
	}
	
	IAbilitySystemInterface* SourceInterface = Cast<IAbilitySystemInterface>(SourceActor);

	if (!SourceInterface)
	{
		return;
	}
	
	UAbilitySystemComponent* SourceASC = SourceInterface->GetAbilitySystemComponent();
	UAbilitySystemComponent* TargetASC = TargetEnemy->GetAbilitySystemComponent();

	if (!IsValid(SourceASC)
		|| !IsValid(TargetASC)
		|| !Projectile.DamageEffectClass.IsValid()
		|| !FMath::IsFinite(Projectile.Damage)
		|| Projectile.Damage <= 0.0f)
	{
		return;
	}
	
	if (!TargetASC->HasAttributeSetForAttribute(UBaseAttributeSet::GetHealthAttribute()))
	{
		return;
	}

	FGameplayEffectContextHandle EffectContext = SourceASC->MakeEffectContext();
	EffectContext.AddHitResult(HitResult, true);

	TSubclassOf<UGameplayEffect> EffectClass = Projectile.DamageEffectClass.Get();
	FGameplayEffectSpecHandle SpecHandle = SourceASC->MakeOutgoingSpec(EffectClass, 1.0f, EffectContext);

	if (!SpecHandle.IsValid())
	{
		UE_LOG(
			LogProjectYakuza,
			Warning,
			TEXT("Failed to create projectile damage spec."));

		return;
	}
	
	SpecHandle.Data->SetSetByCallerMagnitude(ProjectGameplayTags::Data_Damage, -Projectile.Damage);
	SourceASC->ApplyGameplayEffectSpecToTarget(*SpecHandle.Data.Get(), TargetASC);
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
		|| !FMath::IsFinite(Params.Damage)
		|| Params.Speed <= 0.0f
		|| Params.LifeTime <= 0.0f
		|| Params.CollisionRadius <= 0.0f
		|| Params.Damage <= 0.0f
		// 관통 횟수가 음수인 잘못된 발사 요청을 차단한다.
		|| Params.PierceCount < 0
		|| !Params.DamageEffectClass)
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

	// 발사 시 확정된 관통 횟수를 각 투사체의 독립적인 상태로 저장한다.
	Projectile.RemainingPierceCount = Params.PierceCount;

	Projectile.SourceActor = Params.SourceActor;
	
	Projectile.Damage = Params.Damage;
	Projectile.DamageEffectClass = Params.DamageEffectClass.Get();

	return true;
}
