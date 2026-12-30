#include "Combat/Projectile/ProjectileCollision.h"

#include "Combat/Projectile/ProjectileTypes.h"
#include "Combat/Enemy/MassEnemySubsystem.h"
#include "Combat/Enemy/EnemySimulationFragment.h"
#include "Combat/Enemy/EnemySweep.h"
#include "Engine/World.h"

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
