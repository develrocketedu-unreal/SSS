#include "Combat/Projectile/ProjectileSubsystem.h"
#include "Combat/Projectile/ProjectileCollision.h"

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

	// 월드 종료 및 중첩 Tick 실행을 차단한다.
	if (!World || World->bIsTearingDown || !IsInitialized() || bProcessingProjectiles ||
		ActiveProjectiles.IsEmpty() || !FMath::IsFinite(DeltaTime) || DeltaTime <= 0.0f)
	{
		return;
	}

	// 현재 함수 실행 동안만 처리 상태를 유지한다.
	// 중간에 return하더라도 이전 값으로 자동 복구된다.
	TGuardValue<bool> ProcessingGuard(bProcessingProjectiles, true);

	FCollisionObjectQueryParams ObjectQueryParams;

	ObjectQueryParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectQueryParams.AddObjectTypesToQuery(ECC_Pawn);

#if ENABLE_DRAW_DEBUG

	const int32 DebugSegments = ProjectileDebugSegments.GetValueOnGameThread();

#endif

	// 현재 Tick에서 사용할 Mass 적 관리 시스템을 한 번 조회한다.
	UMassEnemySubsystem* Mass = World->GetSubsystem<UMassEnemySubsystem>();

	// 관통 탄환의 충돌 후보 저장 공간을 반복 사용한다.
	// 탄환마다 새로운 배열을 생성하지 않는다.
	ProjectileCollision::FMassHitList MassHits;
	ProjectileCollision::FWorldHits WorldHits;

	// Tick 시작 시점에 존재하던 탄환만 역순으로 처리한다.
	// 피해 적용 중 새로 생성된 탄환은 다음 Tick부터 처리한다.
	for (int32 Index = ActiveProjectiles.Num() - 1; Index >= 0; --Index)
	{
		// 이전 탄환의 피해 처리 과정에서 월드가 종료되거나
		// 투사체 배열이 정리된 경우 안전하게 중단한다.
		if (!IsInitialized() || World->bIsTearingDown || !ActiveProjectiles.IsValidIndex(Index))
		{
			return;
		}

		// 피해 적용 이전의 이동 정보 계산에만 사용하는 참조이다.
		// 관통 피해 적용 이후에는 기존 참조에 다시 접근하지 않는다.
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

		// 잔여 관통 횟수가 있거나 기존 피격 이력이 있는 탄환은
		// 다중 충돌 후보 탐색 경로를 사용한다.
		//
		// 관통 횟수를 모두 소비했더라도 기존 대상과 겹쳐 있는 동안
		// 동일한 적을 다시 피격하는 상황을 방지한다.
		if (Projectile.RemainingPierceCount > 0 || Projectile.HasHitHistory())
		{
			// 피해 적용 중 추가 탄환이 생성되면 ActiveProjectiles의
			// 내부 저장 공간이 재할당될 수 있다.
			//
			// 현재 탄환을 지역 변수로 이동하여 배열 참조와 분리한다.
			// 내부 피격 이력 배열의 불필요한 복사도 방지한다.
			FProjectileData LocalProjectile = MoveTemp(Projectile);

			bool bShouldRemove = false;

			// GAS 적과 월드 장애물의 충돌 정보를 먼저 수집한다.
			// 가장 가까운 장애물의 충돌 시각을 Mass 탐색에도 사용한다.
			ProjectileCollision::CollectWorldHits(*World, LocalProjectile, Start, End, WorldHits);

			// 기존 Mass 공간 Grid 및 충돌 계산을 재사용한다.
			if (IsValid(Mass))
			{
				ProjectileCollision::CollectMassHits(*Mass, LocalProjectile, Start, End, WorldHits.BlockTime, MassHits);
			}
			else
			{
				// Mass 서브시스템이 없는 월드에서는
				// 이전 탄환의 Mass 후보가 남지 않도록 초기화한다.
				MassHits.Reset();
			}

			// 현재 탄환의 이동 구간에서만 사용하는 탐색 위치이다.
			ProjectileCollision::FHitCursor Cursor;

			// Mass 및 GAS 통합 충돌 결과를 하나씩 저장한다.
			ProjectileCollision::FOrderedHit Hit;

			// 정렬된 두 후보 배열을 추가 복사 없이 순차적으로 탐색한다.
			while (ProjectileCollision::TryGetNextHit(MassHits, WorldHits, Cursor, Hit))
			{
				// 기존 GAS 및 Mass 피해 처리 기능을 재사용한다.
				const bool bDamageApplied = TryApplyPiercingDamage(LocalProjectile, Hit, WorldHits, Mass);

				// 피해 처리 과정에서 월드 종료 및 서브시스템 정리가
				// 발생했을 수 있으므로 배열 접근 전에 다시 확인한다.
				if (!IsInitialized() || World->bIsTearingDown || !ActiveProjectiles.IsValidIndex(Index))
				{
					return;
				}

				// 피해 적용 중 발사자가 제거되었다면
				// 기존 투사체 생명주기 정책에 따라 제거한다.
				if (!LocalProjectile.SourceActor.IsValid())
				{
					bShouldRemove = true;
					break;
				}

				// 이미 사망한 적이나 피해 적용에 실패한 대상은
				// 관통 횟수를 소비하지 않고 다음 후보를 확인한다.
				if (!bDamageApplied)
				{
					continue;
				}

				// 정상적인 피격 이후 잔여 관통 횟수를 처리한다.
				// 추가 관통이 불가능하면 현재 탄환을 제거한다.
				if (!TryContinuePierce(LocalProjectile, Hit.Target))
				{
					bShouldRemove = true;
					break;
				}
			}

			// 관통 횟수가 남아 있더라도
			// 월드 장애물과 충돌한 탄환은 제거한다.
			//
			// 이미 적에게 마지막 피해를 적용하고 종료된 탄환은
			// 뒤에 존재하는 벽까지 도달한 것으로 처리하지 않는다.
			if (!bShouldRemove &&
				WorldHits.BlockHitIndex != INDEX_NONE)
			{
#if ENABLE_DRAW_DEBUG
				// 기존 월드 충돌 디버그 표시 방식을 유지한다.
				if (DebugSegments > 0 && WorldHits.RawHits.IsValidIndex(WorldHits.BlockHitIndex))
				{
					const FHitResult& BlockHit = WorldHits.RawHits[WorldHits.BlockHitIndex];

					DrawDebugPoint(World, BlockHit.ImpactPoint, ImpactPointSize,
						FColor::Red, false, ImpactDisplaySeconds);
				}
#endif

				bShouldRemove = true;
			}

			// 관통 횟수 소진, 장애물 충돌 또는 발사자 제거로
			// 생명주기가 종료된 탄환을 배열에서 제거한다.
			if (bShouldRemove)
			{
				ActiveProjectiles.RemoveAtSwap(Index, 1, EAllowShrinking::No);

				continue;
			}

			// 피해 처리 중 배열 저장 공간이 재할당됐을 수 있으므로
			// 기존 Projectile 참조 대신 인덱스로 다시 접근한다.
			//
			// 관통 피격 이력을 포함한 탄환 상태를 복원한다.
			ActiveProjectiles[Index] = MoveTemp(LocalProjectile);
		}
		else
		{
			// 관통 기능과 피격 이력이 없는 일반 탄환은
			// 기존 단일 충돌 탐색 경로를 유지한다.

			FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ProjectileSweep), false);
			QueryParams.AddIgnoredActor(SourceActor);

			FHitResult HitResult;

			const bool bHit = World->SweepSingleByObjectType(HitResult, Start, End, FQuat::Identity,
				ObjectQueryParams, FCollisionShape::MakeSphere(Projectile.CollisionRadius), QueryParams);

			// 월드와 Mass의 첫 충돌 시각을 비교한다. 같은 시각이면 벽을 포함한 월드 충돌을 우선한다.
			if (IsValid(Mass))
			{
				const auto Entity = Mass->Sweep(Start, End, Projectile.CollisionRadius,
					bHit ? HitResult.Time : EnemySweep::NoHit);

				if (Entity.IsSet())
				{
					const auto HitProjectile = Projectile;
					ActiveProjectiles.RemoveAtSwap(Index, 1, EAllowShrinking::No);
					const auto* Source = Cast<IAbilitySystemInterface>(SourceActor);
					if (Source && IsValid(Source->GetAbilitySystemComponent()) &&
						HitProjectile.DamageEffectClass.IsValid())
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
					DrawDebugPoint(World, HitResult.ImpactPoint, ImpactPointSize, FColor::Red, false,
						ImpactDisplaySeconds);
				}
#endif
				const FProjectileData HitProjectile = Projectile;
				ActiveProjectiles.RemoveAtSwap(Index, 1, EAllowShrinking::No);
				ApplyProjectileDamage(HitProjectile, HitResult);

				continue;
			}
		}

		// 관통 피해 적용 과정에서 배열이 재할당됐을 수 있으므로
		// 현재 인덱스를 이용하여 새로운 참조를 획득한다.
		FProjectileData& UpdatedProjectile = ActiveProjectiles[Index];

		// 일반 탄환과 관통 탄환의 이동 및 수명 처리를 공유한다.
		UpdatedProjectile.Position = End;
		UpdatedProjectile.RemainingLifeTime -= SimulationTime;

		// 수명이 종료된 탄환은 기존 방식으로 제거한다.
		if (UpdatedProjectile.RemainingLifeTime <= 0.0f)
		{
			ActiveProjectiles.RemoveAtSwap(Index, 1, EAllowShrinking::No);

			continue;
		}

#if ENABLE_DRAW_DEBUG
		// 기존 투사체 디버그 표시를 유지한다.
		if (DebugSegments > 0)
		{
			DrawDebugSphere(World, UpdatedProjectile.Position, UpdatedProjectile.CollisionRadius,
				DebugSegments, FColor::Green, false, 0.0f);
		}
#endif
	}
}

bool UProjectileSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

bool UProjectileSubsystem::ApplyProjectileDamage(const FProjectileData& Projectile, const FHitResult& HitResult)
{
	AActor* SourceActor = Projectile.SourceActor.Get();
	AActor* TargetActor = HitResult.GetActor();

	if (!IsValid(SourceActor) || !IsValid(TargetActor) || SourceActor == TargetActor)
	{
		return false;
	}

	AEnemyCharacter* TargetEnemy = Cast<AEnemyCharacter>(TargetActor);

	if (!IsValid(TargetEnemy) || TargetEnemy->IsDead())
	{
		return false;
	}

	IAbilitySystemInterface* SourceInterface = Cast<IAbilitySystemInterface>(SourceActor);

	if (!SourceInterface)
	{
		return false;
	}

	UAbilitySystemComponent* SourceASC = SourceInterface->GetAbilitySystemComponent();
	UAbilitySystemComponent* TargetASC = TargetEnemy->GetAbilitySystemComponent();

	if (!IsValid(SourceASC) || !IsValid(TargetASC) || !Projectile.DamageEffectClass.IsValid()
		|| !FMath::IsFinite(Projectile.Damage) || Projectile.Damage <= 0.0f)
	{
		return false;
	}

	if (!TargetASC->HasAttributeSetForAttribute(UBaseAttributeSet::GetHealthAttribute()))
	{
		return false;
	}

	FGameplayEffectContextHandle EffectContext = SourceASC->MakeEffectContext();
	EffectContext.AddHitResult(HitResult, true);

	TSubclassOf<UGameplayEffect> EffectClass = Projectile.DamageEffectClass.Get();
	FGameplayEffectSpecHandle SpecHandle = SourceASC->MakeOutgoingSpec(EffectClass, 1.0f, EffectContext);

	if (!SpecHandle.IsValid())
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Failed to create projectile damage spec."));

		return false;
	}

	// 기존 SetByCaller 기반 기본 공격 피해 전달 방식을 유지한다.
	SpecHandle.Data->SetSetByCallerMagnitude(ProjectGameplayTags::Data_Damage, -Projectile.Damage);

	// 피해 적용 과정에서 사망 처리 및 추가 효과가
	// 발생할 수 있으므로 반환된 적용 결과를 사용한다.
	const FActiveGameplayEffectHandle AppliedHandle = SourceASC->ApplyGameplayEffectSpecToTarget(
		*SpecHandle.Data.Get(), TargetASC);

	// Instant GameplayEffect는 정상 실행되어도
	// 활성 상태의 핸들이 남지 않을 수 있다.
	return AppliedHandle.WasSuccessfullyApplied();
}

bool UProjectileSubsystem::TryApplyPiercingDamage(const FProjectileData& Projectile,
                                                  const ProjectileCollision::FOrderedHit& Hit,
                                                  const ProjectileCollision::FWorldHits& WorldHits,
                                                  UMassEnemySubsystem* Mass)
{
	// 피해 처리 전에 발사자와 피해 데이터를 다시 확인한다.
	// 이전 대상의 피격 처리 중 발사자가 제거될 수도 있다.
	AActor* SourceActor = Projectile.SourceActor.Get();

	if (!IsValid(SourceActor) || !Projectile.DamageEffectClass.IsValid() || !FMath::IsFinite(Projectile.Damage) ||
		Projectile.Damage <= 0.0f)
	{
		return false;
	}

	// 충돌 탐색 이후 대상이 제거되었거나
	// 이미 관통한 대상이라면 추가 피해를 차단한다.
	if (!Hit.Target.IsSet() || Projectile.HasHitTarget(Hit.Target))
	{
		return false;
	}

	// Mass 일반 적은 기존 Mass 피해 처리 방식을 재사용한다.
	if (Hit.Target.Entity.IsSet())
	{
		// 다른 월드의 엔티티 핸들을 잘못 사용하는 상황을 차단한다.
		if (!IsValid(Mass) || Hit.Target.World.Get() != Mass->GetWorld())
		{
			return false;
		}

		// 기존 일반 탄환과 동일하게 발사자의 ASC를 확인한다.
		IAbilitySystemInterface* SourceInterface = Cast<IAbilitySystemInterface>(SourceActor);

		if (!SourceInterface || !IsValid(SourceInterface->GetAbilitySystemComponent()))
		{
			return false;
		}

		// Damage 내부에서 실제 활성 엔티티 및 체력을 재검증한다.
		// 별도의 Location 조회를 추가하지 않아 중복 탐색을 피한다.
		return Mass->Damage(Hit.Target.Entity, Projectile.Damage);
	}

	// GAS 대상의 액터와 원본 충돌 정보가 유효해야 한다.
	if (!Hit.Target.Actor.IsValid() || !WorldHits.RawHits.IsValidIndex(Hit.HitIndex))
	{
		return false;
	}

	const FHitResult& HitResult = WorldHits.RawHits[Hit.HitIndex];

	// 정렬된 후보와 원본 충돌 결과가 같은 대상을 가리키는지 확인한다.
	if (HitResult.GetActor() != Hit.Target.Actor.Get())
	{
		return false;
	}

	// 기존 GameplayEffectSpec 생성, SetByCaller 피해 전달,
	// 사망 여부 검증 및 GameplayEffect 적용 기능을 재사용한다.
	return ApplyProjectileDamage(Projectile, HitResult);
}

bool UProjectileSubsystem::TryContinuePierce(FProjectileData& Projectile, const FEnemyTarget& Target) const
{
	// 현재 피격은 이미 정상적으로 처리된 상태이다.
	// 추가 관통 횟수가 없다면 해당 탄환의 이동을 종료한다.
	if (Projectile.RemainingPierceCount <= 0)
	{
		return false;
	}

	// 피해 적용 과정에서 GAS 적이 즉시 제거될 수 있다.
	// 더 이상 충돌할 수 없는 대상은 이력에 저장하지 않고
	// 정상적으로 소비된 관통 횟수만 반영한다.
	if (!Target.IsSet())
	{
		--Projectile.RemainingPierceCount;
		return true;
	}

	// 기존 피격 이력 기록 및 관통 횟수 차감 기능을 재사용한다.
	return Projectile.TryRecordPierce(Target);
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
