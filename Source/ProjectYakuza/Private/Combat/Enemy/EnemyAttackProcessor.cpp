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
	float Radius, float HalfHeight, TFunctionRef<bool()> TryQueue)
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

	// 사거리 밖에서도 시간이 흐른다. 긴 프레임의 밀린 공격을 한꺼번에 적용하지 않는다.
	Enemy.RemainingAttackCooldown = FMath::Max(0.f, Enemy.RemainingAttackCooldown - DeltaTime);
	if (Enemy.RemainingAttackCooldown > 0.f)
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
	if (HorizontalSquared + FMath::Square(Gap) > LimitSquared || !TryQueue())
	{
		return false;
	}
	Enemy.RemainingAttackCooldown = Enemy.AttackInterval;
	return true;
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
	auto* Player = System ? System->GetAttackTarget() : nullptr;
	if (!Player || !Player->CanReceiveEnemyDamage() || !IsValid(Player->GetCapsuleComponent()))
	{
		return;
	}
	const UCapsuleComponent* Capsule = Player->GetCapsuleComponent();
	const FVector Target = Capsule->GetComponentLocation();
	float Radius, HalfHeight;
	Capsule->GetScaledCapsuleSize(Radius, HalfHeight);
	if (Target.ContainsNaN() || !FMath::IsFinite(Radius) || Radius <= 0.f
		|| !FMath::IsFinite(HalfHeight) || HalfHeight < Radius)
	{
		return;
	}
	FCollisionObjectQueryParams Obstacles(ECC_WorldStatic);
	FCollisionQueryParams Params(SCENE_QUERY_STAT(MassEnemyAttack), false);
	Params.AddIgnoredActor(Player);
	Query.ForEachEntityChunk(Context, [&](FMassExecutionContext& Chunk)
	{
		auto Enemies = Chunk.GetMutableFragmentView<FEnemySimulationFragment>();
		for (int32 I = 0; I < Chunk.GetNumEntities(); ++I)
		{
			auto& Enemy = Enemies[I];
			const FMassEntityHandle Entity = Chunk.GetEntity(I);
			if (!Enemy.bCanAttack || !System->Active.Contains(Entity))
			{
				continue;
			}
			EnemyAttack::TryAttack(Enemy, Dt, Target, Radius, HalfHeight, [&]()
			{
				return !World->LineTraceTestByObjectType(Enemy.Transform.GetLocation(), Target, Obstacles, Params)
					&& System->QueuePlayerDamage(Entity, Player, Enemy.AttackPower);
			});
		}
	});
}
