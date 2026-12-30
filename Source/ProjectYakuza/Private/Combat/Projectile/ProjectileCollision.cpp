#include "Combat/Projectile/ProjectileCollision.h"

#include "Combat/Projectile/ProjectileTypes.h"
#include "Combat/Enemy/MassEnemySubsystem.h"
#include "Combat/Enemy/EnemySimulationFragment.h"
#include "Combat/Enemy/EnemySweep.h"
#include "Engine/World.h"

// GAS 적 식별 및 사망 여부 확인
#include "Character/EnemyCharacter.h"

// 기존 투사체의 충돌 질의 조건을 재사용한다.
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "GameFramework/Actor.h"
#include "Stats/Stats.h"

void ProjectileCollision::CollectMassHits(const UMassEnemySubsystem& Mass, const FProjectileData& Projectile,
		const FVector& Start, const FVector& End, double Before, FMassHitList& OutHits)
{
	// 이전 투사체의 탐색 결과를 제거한다.
	// 기존에 확보한 배열의 저장 공간은 재사용한다.
	OutHits.Reset();

	// 유효하지 않은 이동 구간과 충돌 반경을 차단한다.
	// 비정상적인 값이 공간 Grid 연산에 전달되지 않도록 한다.
	if (Start.ContainsNaN() || End.ContainsNaN() || !FMath::IsFinite(Projectile.CollisionRadius)
		|| Projectile.CollisionRadius <= 0.0f || !FMath::IsFinite(Before) || Before <= 0.0)
	{
		return;
	}

	// Mass 대상 식별에 필요한 소속 월드를 확인한다.
	UWorld* World = Mass.GetWorld();

	if (!IsValid(World))
	{
		return;
	}

	// 후보마다 반복해서 계산하지 않도록
	// 현재 투사체의 이동 벡터를 미리 계산한다.
	const FVector Delta = End - Start;

	// 좌표 차이 계산 과정에서 비정상적인 값이 발생하면 중단한다.
	if (Delta.ContainsNaN())
	{
		return;
	}

	// 기존 Mass 공간 분할 Grid를 활용하여
	// 투사체 이동 구간 주변의 적만 탐색한다.
	Mass.Visit(Start, End, Projectile.CollisionRadius, [&](FMassEntityHandle Entity, const FEnemySimulationFragment& Enemy)
	{
		// 유효하지 않은 엔티티와 사망한 적을 제외한다.
		if (!Entity.IsSet() || !FMath::IsFinite(Enemy.Health) || Enemy.Health <= 0.0f)
		{
			return;
		}

		// 기존 MassEnemySubsystem::Sweep과 동일한
		// 이동 구체 및 수직 캡슐의 교차 계산을 재사용한다.
		const double Time = EnemySweep::FirstHit(Start - Enemy.Transform.GetLocation(),
			Delta, Enemy.Radius + Projectile.CollisionRadius, Enemy.HalfHeight - Enemy.Radius);

		// 현재 이동 구간에 포함되지 않는 충돌을 제외한다.
		// Before와 동일한 시각의 충돌도 제외하여
		// 기존 월드 충돌 우선 규칙을 유지한다.
		if (!FMath::IsFinite(Time) || Time < 0.0 || Time > 1.0 || Time >= Before)
		{
			return;
		}

		// 기존 TargetingComponent와 동일한 규칙으로
		// Mass 적의 식별 정보를 구성한다.
		const FEnemyTarget Target{nullptr, World, Entity};

		// 해당 탄환이 이전에 관통한 적은 제외한다.
		// 관통 횟수 소진 이후에도 동일한 대상의
		// 반복 피격을 방지하기 위해 기존 이력을 검사한다.
		if (Projectile.HasHitTarget(Target))
		{
			return;
		}

		// 실제 충돌한 대상과 최초 충돌 시각만 저장한다.
		// 피해 적용 및 관통 횟수 차감은 이후에 수행한다.
		OutHits.Add(FMassHit{Target, Time});
	});

	// 충돌 후보가 없거나 하나뿐이면 정렬할 필요가 없다.
	if (OutHits.Num() <= 1)
	{
		return;
	}

	// 공간 Grid의 탐색 순서와 실제 충돌 순서는 다를 수 있으므로
	// 최초 충돌 시각이 빠른 순서로 후보를 정렬한다.
	OutHits.Sort([](const FMassHit& A, const FMassHit& B)
	{
		// 충돌 시각이 다르면 먼저 충돌한 대상을 우선한다.
		if (A.Time != B.Time)
		{
			return A.Time < B.Time;
		}

		// 동시에 충돌한 경우 엔티티 핸들의 인덱스와
		// 일련번호를 포함한 값을 보조 정렬 기준으로 사용한다.
		return A.Target.Entity.AsNumber() < B.Target.Entity.AsNumber();
	});
}

void ProjectileCollision::CollectWorldHits(UWorld& World, const FProjectileData& Projectile, const FVector& Start,
	const FVector& End, FWorldHits& OutHits)
{
	// 이전 투사체의 충돌 결과를 제거하고
	// 기존 배열 저장 공간은 재사용한다.
	OutHits.Reset();

	// 비정상적인 좌표와 충돌 반경이
	// 엔진 물리 질의에 전달되지 않도록 차단한다.
	if (Start.ContainsNaN() || End.ContainsNaN() || !FMath::IsFinite(Projectile.CollisionRadius) ||
		Projectile.CollisionRadius <= 0.0f)
	{
		return;
	}

	// 기존 ProjectileSubsystem과 동일하게
	// 발사자가 유효하지 않으면 탐색하지 않는다.
	AActor* SourceActor = Projectile.SourceActor.Get();

	if (!IsValid(SourceActor))
	{
		return;
	}

	// 기존 기본 공격의 충돌 대상 설정을 유지한다.
	FCollisionObjectQueryParams ObjectQueryParams;

	ObjectQueryParams.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectQueryParams.AddObjectTypesToQuery(ECC_Pawn);

	// 복잡한 메시 충돌 대신 기존 단순 충돌 설정을 사용한다.
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(ProjectilePierceSweep), false);

	// 발사자 자신의 충돌 컴포넌트는 무시한다.
	QueryParams.AddIgnoredActor(SourceActor);

	// 이동 구간 전체에서 GAS 적과 월드 충돌을 함께 탐색한다.
	// 관통 대상마다 별도의 Sweep을 반복하지 않는다.
	World.SweepMultiByObjectType(OutHits.RawHits, Start, End, FQuat::Identity, ObjectQueryParams,
		FCollisionShape::MakeSphere(Projectile.CollisionRadius), QueryParams);

	// 월드 충돌이 없으면 후속 분류 및 정렬을 생략한다.
	if (OutHits.RawHits.IsEmpty())
	{
		return;
	}

	// 엔진에서 반환한 충돌 결과를 순회하며
	// GAS 적과 탄환을 차단하는 월드 충돌을 구분한다.
	for (int32 Index = 0; Index < OutHits.RawHits.Num(); ++Index)
	{
		const FHitResult& Hit = OutHits.RawHits[Index];

		// 이동 구간 밖의 비정상적인 충돌 결과를 제외한다.
		if (!FMath::IsFinite(Hit.Time) || Hit.Time < 0.0f || Hit.Time > 1.0f)
		{
			continue;
		}

		AActor* HitActor = Hit.GetActor();

		// 발사자는 충돌 후보에서 제외한다.
		if (HitActor == SourceActor)
		{
			continue;
		}

		AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(HitActor);

		// 기존 기본 공격에서 적으로 처리하지 않는 대상은
		// 탄환을 차단하는 월드 충돌로 분류한다.
		if (!Enemy)
		{
			// 여러 지형과 충돌했다면 가장 가까운 충돌만 유지한다.
			if (Hit.Time < OutHits.BlockTime)
			{
				OutHits.BlockTime = Hit.Time;
				OutHits.BlockHitIndex = Index;
			}

			continue;
		}

		// 이미 사망했거나 제거 중인 적은 관통 대상에서 제외한다.
		if (!IsValid(Enemy) || Enemy->IsDead())
		{
			continue;
		}

		// 기존 GAS 및 Mass 공통 대상 식별 규칙을 재사용한다.
		const FEnemyTarget Target{Enemy, nullptr, {}};

		// 이전 프레임에서 이미 관통한 적은 제외한다.
		if (Projectile.HasHitTarget(Target))
		{
			continue;
		}

		// 동일 액터의 여러 충돌 컴포넌트가 검출되더라도
		// 하나의 관통 대상으로 처리한다.
		FActorHit* ExistingHit =
			OutHits.ActorHits.FindByPredicate([&Target](const FActorHit& Candidate)
			{
				return Candidate.Target == Target;
			});

		if (ExistingHit)
		{
			// 동일한 적의 여러 충돌 중 최초 접촉 정보만 유지한다.
			if (Hit.Time < ExistingHit->Time)
			{
				ExistingHit->Time = Hit.Time;
				ExistingHit->HitIndex = Index;
			}

			continue;
		}

		// 실제 FHitResult를 복사하지 않고
		// 대상 식별자와 원본 배열 인덱스를 저장한다.
		OutHits.ActorHits.Add(FActorHit{Target, Index, Hit.Time});
	}

	// 가장 가까운 월드 충돌과 동일하거나
	// 이후에 충돌한 GAS 적은 관통 후보에서 제외한다.
	//
	// 탐색 순서에 의존하지 않도록 모든 충돌을 분류한 뒤 처리한다.
	if (OutHits.BlockHitIndex != INDEX_NONE)
	{
		OutHits.ActorHits.RemoveAllSwap(
			[BlockTime = OutHits.BlockTime](const FActorHit& Candidate)
			{
				return Candidate.Time >= BlockTime;
			}, EAllowShrinking::No);
	}

	// 충돌 후보가 하나 이하라면 정렬을 생략한다.
	if (OutHits.ActorHits.Num() <= 1)
	{
		return;
	}

	// 가장 먼저 충돌한 적부터 피해를 처리할 수 있도록 정렬한다.
	OutHits.ActorHits.Sort(
		[](const FActorHit& A, const FActorHit& B)
		{
			if (A.Time != B.Time)
			{
				return A.Time < B.Time;
			}

			// 동일 시각에 충돌한 적은 현재 실행 중인
			// 액터의 고유 ID를 기준으로 순서를 결정한다.
			const AActor* ActorA = A.Target.Actor.Get();
			const AActor* ActorB = B.Target.Actor.Get();

			const uint32 IdA = ActorA ? ActorA->GetUniqueID() : MAX_uint32;
			const uint32 IdB = ActorB ? ActorB->GetUniqueID() : MAX_uint32;

			return IdA < IdB;
		});
}

bool ProjectileCollision::TryGetNextHit(const FMassHitList& MassHits,
	const FWorldHits& WorldHits, FHitCursor& Cursor, FOrderedHit& OutHit)
{
	// 기존 GAS 충돌 후보 배열을 참조한다.
	// 배열 전체를 복사하지 않는다.
	const FActorHitList& ActorHits = WorldHits.ActorHits;

	// 배열의 마지막 위치와 동일한 인덱스는
	// 해당 배열의 모든 후보를 소비한 정상적인 상태이다.
	//
	// 음수 또는 배열 크기를 초과한 탐색 위치만 차단한다.
	if (Cursor.MassIndex < 0 || Cursor.MassIndex > MassHits.Num() ||
		Cursor.ActorIndex < 0 || Cursor.ActorIndex > ActorHits.Num())
	{
		return false;
	}

	// 현재 탐색 위치에 남아 있는 Mass 후보를 조회한다.
	// 모든 후보를 소비한 경우 nullptr을 사용한다.
	const FMassHit* MassHit = MassHits.IsValidIndex(Cursor.MassIndex) ? &MassHits[Cursor.MassIndex] : nullptr;

	// 현재 탐색 위치에 남아 있는 GAS 후보를 조회한다.
	const FActorHit* ActorHit = ActorHits.IsValidIndex(Cursor.ActorIndex) ? &ActorHits[Cursor.ActorIndex] : nullptr;

	// 양쪽 배열의 충돌 후보를 모두 소비했다.
	if (!MassHit && !ActorHit)
	{
		return false;
	}

	// 비정상적인 월드 충돌 시각은 처리하지 않는다.
	// 기존 EnemySweep::NoHit은 정상적인 충돌 없음 값이다.
	if (!FMath::IsFinite(WorldHits.BlockTime) || WorldHits.BlockTime <= 0.0)
	{
		return false;
	}

	// 기존 투사체의 월드 충돌 우선 규칙을 유지한다.
	//
	// Mass 후보만 남아 있거나
	// Mass 대상이 GAS 대상보다 먼저 충돌할 때만
	// Mass 후보를 선택한다.
	//
	// 충돌 시각이 동일하면 GAS 후보를 우선한다.
	const bool bSelectMass = MassHit && (!ActorHit || MassHit->Time < ActorHit->Time);

	// 실제 선택한 후보의 충돌 시각을 조회한다.
	const double HitTime = bSelectMass ? MassHit->Time : ActorHit->Time;

	// 비정상적인 충돌 시각 및 이동 구간 외부의 후보를 차단한다.
	if (!FMath::IsFinite(HitTime) || HitTime < 0.0 || HitTime > 1.0)
	{
		return false;
	}

	// 벽과 동일하거나 이후에 충돌하는 적은 반환하지 않는다.
	// 정렬된 배열이므로 이후 후보도 모두 확인할 필요가 없다.
	if (HitTime >= WorldHits.BlockTime)
	{
		return false;
	}

	// Mass 대상은 엔진의 FHitResult를 사용하지 않는다.
	if (bSelectMass)
	{
		OutHit = FOrderedHit{MassHit->Target, MassHit->Time, INDEX_NONE};

		// 실제 선택한 Mass 후보의 탐색 위치만 증가시킨다.
		++Cursor.MassIndex;

		return true;
	}

	// GAS 피해 적용에 필요한 원본 충돌 정보가
	// 유효한 배열 인덱스를 가리키는지 확인한다.
	if (!WorldHits.RawHits.IsValidIndex(ActorHit->HitIndex))
	{
		return false;
	}

	// GAS 대상은 원본 FHitResult 인덱스를 함께 전달한다.
	OutHit = FOrderedHit{ActorHit->Target, ActorHit->Time, ActorHit->HitIndex};

	// 실제 선택한 GAS 후보의 탐색 위치만 증가시킨다.
	++Cursor.ActorIndex;

	return true;
}
