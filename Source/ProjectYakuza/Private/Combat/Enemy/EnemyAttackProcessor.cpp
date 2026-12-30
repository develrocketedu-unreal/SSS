#include "Combat/Enemy/EnemyAttackProcessor.h"

#include "Combat/Enemy/EnemySimulationFragment.h"
#include "Combat/Enemy/MassEnemySubsystem.h"
#include "Character/ProjectYakuzaCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"
#include "MassExecutionContext.h"

UEnemyAttackProcessor::UEnemyAttackProcessor() : Query(*this)
{
	bAutoRegisterWithProcessingPhases = false;
	bRequiresGameThreadExecution = true;
}

void UEnemyAttackProcessor::ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager)
{
	Query.AddRequirement<FEnemySimulationFragment>(EMassFragmentAccess::ReadWrite);
}

bool EnemyAttack::TryAttack(FEnemySimulationFragment& Enemy, float DeltaTime, const FVector& Target,
	float Radius, float HalfHeight, TFunctionRef<bool()> HasLineOfSight, bool bHasTarget)
{
	if (!Enemy.bCanAttack || !FMath::IsFinite(Enemy.Health) || Enemy.Health <= 0.f
		|| !FMath::IsFinite(Enemy.AttackPower) || Enemy.AttackPower <= 0.f
		|| !FMath::IsFinite(Enemy.AttackInterval) || Enemy.AttackInterval < 0.01f
		|| !FMath::IsFinite(Enemy.AttackRange) || Enemy.AttackRange < 0.f
		|| !FMath::IsFinite(Enemy.RemainingAttackCooldown) || Enemy.RemainingAttackCooldown < 0.f
		|| !FMath::IsFinite(Enemy.Radius) || Enemy.Radius <= 0.f
		|| !FMath::IsFinite(Enemy.HalfHeight) || Enemy.HalfHeight < Enemy.Radius)
	{
		return false;
	}

	// 빗나가도 한 번 시작한 공격의 간격과 회복 시간은 그대로 소비한다.
	Enemy.RemainingAttackCooldown = FMath::Max(0.f, Enemy.RemainingAttackCooldown - DeltaTime);
	bool bImpact = false;
	if (Enemy.IsAttacking())
	{
		Enemy.AttackElapsed += DeltaTime;
		// 긴 프레임에 타격과 종료를 함께 지나도 판정은 한 번만 한다.
		if (Enemy.Action == EEnemyActionState::Windup && Enemy.AttackElapsed >= Enemy.HitTime)
		{
			Enemy.Action = EEnemyActionState::Recovery;
			bImpact = true;
		}
		if (Enemy.AttackElapsed >= Enemy.AttackDuration)
		{
			Enemy.Action = EEnemyActionState::Chase;
			Enemy.Repath = 0.f;
		}
	}
	if (!bHasTarget || (!bImpact && (Enemy.IsAttacking() || Enemy.RemainingAttackCooldown > 0.f)))
	{
		return false;
	}

	const FVector Location = Enemy.Transform.GetLocation();
	const double LimitSquared = FMath::Square(double(Radius) + Enemy.Radius + Enemy.AttackRange);
	const double HorizontalSquared = FVector::DistSquared2D(Location, Target);
	if (Location.ContainsNaN() || HorizontalSquared > LimitSquared)
	{
		return false;
	}
	// 수직 캡슐 두 중심축의 가장 가까운 점 사이 거리를 비교한다.
	const double Gap = FMath::Max(0., FMath::Abs(Location.Z - Target.Z)
		- (Enemy.HalfHeight - Enemy.Radius) - (HalfHeight - Radius));
	if (HorizontalSquared + FMath::Square(Gap) > LimitSquared)
	{
		return false;
	}

	const FVector Direction = (Target - Location).GetSafeNormal2D();
	if (bImpact)
	{
		// 타격 순간에는 시작 방향을 유지하고 사거리·방향·장애물을 다시 확인한다.
		const double Dot = FVector::DotProduct(Enemy.Transform.GetRotation().GetForwardVector(), Direction);
		return (Direction.IsNearlyZero() || Dot + UE_KINDA_SMALL_NUMBER >= Enemy.AttackFacingCos) && HasLineOfSight();
	}
	if (!HasLineOfSight())
	{
		return false;
	}

	Enemy.RemainingAttackCooldown = Enemy.AttackInterval;
	Enemy.AttackElapsed = 0.f;
	if (Enemy.AttackDuration <= 0.f)
	{
		return true;
	}
	if (!Direction.IsNearlyZero())
	{
		Enemy.Transform.SetRotation(Direction.Rotation().Quaternion());
	}
	Enemy.Velocity = FVector::ZeroVector;
	Enemy.Action = Enemy.HitTime > 0.f ? EEnemyActionState::Windup : EEnemyActionState::Recovery;
	return Enemy.Action == EEnemyActionState::Recovery;
}

void UEnemyAttackProcessor::Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context)
{
	UWorld* World = Context.GetWorld();
	const float Dt = Context.GetDeltaTimeSeconds();
	if (!IsValid(World) || !FMath::IsFinite(Dt) || Dt <= 0.f)
	{
		return;
	}
	auto* System = World->GetSubsystem<UMassEnemySubsystem>();
	if (!System)
	{
		return;
	}
	auto* Player = System->GetAttackTarget();
	const UCapsuleComponent* Capsule = Player && Player->CanReceiveEnemyDamage() ? Player->GetCapsuleComponent() : nullptr;
	FVector Target = FVector::ZeroVector;
	float Radius = 0.f;
	float HalfHeight = 0.f;
	if (IsValid(Capsule))
	{
		Target = Capsule->GetComponentLocation();
		Capsule->GetScaledCapsuleSize(Radius, HalfHeight);
	}
	const bool bHasTarget = !Target.ContainsNaN() && FMath::IsFinite(Radius) && Radius > 0.f
		&& FMath::IsFinite(HalfHeight) && HalfHeight >= Radius;
	FCollisionObjectQueryParams Obstacles(ECC_WorldStatic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MassEnemyAttack), false);
	if (Player)
	{
		Params.AddIgnoredActor(Player);
	}
	Query.ForEachEntityChunk(Context, [&](FMassExecutionContext& Chunk)
	{
		auto Enemies = Chunk.GetMutableFragmentView<FEnemySimulationFragment>();
		for (int32 I = 0; I < Chunk.GetNumEntities(); ++I)
		{
			auto& Enemy = Enemies[I];
			const FMassEntityHandle Entity = Chunk.GetEntity(I);
			if (!Enemy.bCanAttack || (!bHasTarget && !Enemy.IsAttacking()) || !System->Active.Contains(Entity))
			{
				continue;
			}
			const bool bHit = EnemyAttack::TryAttack(Enemy, Dt, Target, Radius, HalfHeight, [&]()
			{
				return !World->LineTraceTestByObjectType(Enemy.Transform.GetLocation(), Target, Obstacles, Params);
			}, bHasTarget);
			if (bHit)
			{
				System->QueuePlayerDamage(Entity, Player, Enemy.AttackPower);
			}
		}
	});
}
