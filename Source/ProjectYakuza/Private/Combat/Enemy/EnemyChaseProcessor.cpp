#include "Combat/Enemy/EnemyChaseProcessor.h"

#include "Combat/Enemy/EnemySimulationFragment.h"
#include "Combat/Enemy/MassEnemySubsystem.h"

#include "Components/CapsuleComponent.h"
#include "Combat/Enemy/EnemyNavigation.h"
#include "GameFramework/Character.h"
#include "Kismet/GameplayStatics.h"
#include "MassExecutionContext.h"
#include "NavigationData.h"
#include "NavigationSystem.h"

UEnemyChaseProcessor::UEnemyChaseProcessor() : Query(*this)
{
	bAutoRegisterWithProcessingPhases = false;
	bRequiresGameThreadExecution = true;
}

void UEnemyChaseProcessor::ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager)
{
	Query.AddRequirement<FEnemySimulationFragment>(EMassFragmentAccess::ReadWrite);
}

namespace
{
	// 직선 이동과 경유점 갱신은 같은 프레임 경로 탐색 예산을 공유한다.
	bool UpdateWaypoint(const UObject* Querier, UNavigationSystemV1& Navigation,
		const ANavigationData& Nav, const FNavLocation& Target, const FVector& Feet,
		const FEnemyMovementSettings& Settings, FEnemySimulationFragment& E, int32& PathBudget, NavNodeRef& RecoveryNode)
	{
		FVector Hit;
		FNavLocation Recovery;
		bool bRecovering = false;
		if (E.Repath <= 0)
		{
			// 다음 경유점을 재사용하고, 직선 이동이 막혀 경로 탐색이 필요할 때만 프레임 예산을 쓴다.
			const bool bBlocked = Nav.Raycast(Feet, Target.Location, Hit, Nav.GetDefaultQueryFilter());
			FNavLocation Edge;
			bRecovering = bBlocked && EnemyNavigation::SameXY(Feet, Hit)
				&& Nav.ProjectPoint(Feet, Edge, EnemyNavigation::SearchExtent(Settings.EdgeSearchExtent, Settings))
				&& EnemyNavigation::SameXY(Feet, Edge.Location)
				&& EnemyNavigation::IsBlockedStart(Nav, Edge)
				&& EnemyNavigation::FindInset(Nav, Edge, Settings, Recovery);
			if (bRecovering)
			{
				// 경계 복구도 일반 이동으로 처리해 이웃과 월드 충돌 검사를 유지한다.
				E.Waypoint = Recovery.Location;
				RecoveryNode = Recovery.NodeRef;
				E.Repath = 0;
			}
			else if (bBlocked)
			{
				if (PathBudget <= 0)
				{
					return false;
				}
				--PathBudget;
				FPathFindingQuery Path(Querier, Nav, Feet, Target.Location);
				Path.SetAllowPartialPaths(false);
				const auto Result = Navigation.FindPathSync(Path);
				if (!Result.IsSuccessful() || !Result.Path || Result.Path->GetPathPoints().Num() < 2)
				{
					E.Waypoint = Feet;
					E.Repath = Settings.FailedPathRetryInterval;
					return false;
				}
				const auto& Points = Result.Path->GetPathPoints();
				E.Waypoint = Points[1].Location;
				// 경로 모서리가 실제 캡슐에 너무 좁을 수 있어 바깥쪽 경유점을 검사한다.
				if (Points.Num() > 2)
				{
					const FVector In = (E.Waypoint - Feet).GetSafeNormal2D();
					const FVector Out = (Points[2].Location - E.Waypoint).GetSafeNormal2D();
					const FVector Wider = E.Waypoint + (In - Out).GetSafeNormal2D() * (E.Radius * Settings.CornerClearanceRatio);
					FNavLocation Corner;
					if (Nav.ProjectPoint(Wider, Corner, EnemyNavigation::SearchExtent(Settings.CornerSearchExtent, Settings))
						&& !Nav.Raycast(Feet, Corner.Location, Hit, Nav.GetDefaultQueryFilter()))
					{
						E.Waypoint = Corner.Location;
					}
				}
				E.Repath = Settings.DetourRefreshInterval;
			}
			else
			{
				E.Waypoint = Target.Location;
				E.Repath = Settings.DirectRefreshInterval;
			}
		}

		return true;
	}

	bool TryMoveStep(UWorld& World, const ANavigationData& Nav, const UMassEnemySubsystem& System,
		FMassEntityHandle Entity, FEnemySimulationFragment& E, const FEnemyMovementSettings& Settings,
		const FVector& Offset, double Step, NavNodeRef RecoveryNode, FVector& Destination)
	{
		const FVector P = E.Transform.GetLocation();
		const FVector Feet = P - Offset;
		const FVector Direction = (E.Waypoint - Feet).GetSafeNormal2D();
		FVector Hit;
		// 이웃을 파고드는 이동 성분만 줄이고 접선 방향은 남긴다.
		FVector Delta = Direction * Step;
		struct FPlaneLimit
		{
			FVector Normal;
			double Gap;
		};
		// 인라인 용량은 할당 최적화일 뿐 이웃 수를 제한하지 않는다.
		TArray<FPlaneLimit, TInlineAllocator<12>> Limits;
		System.Visit(P, P, E.Radius + Step, [&](auto Other, const auto& Neighbor)
		{
			const FVector Gap = P - Neighbor.Transform.GetLocation();
			if (Other == Entity || FMath::Abs(Gap.Z) > E.HalfHeight + Neighbor.HalfHeight)
			{
				return;
			}
			const double Clearance = Gap.Size2D() - E.Radius - Neighbor.Radius;
			if (Clearance < Step)
			{
				const FVector Normal = Gap.GetSafeNormal2D();
				Limits.Add({ Normal, FMath::Max(0., Clearance) });
				Delta += Normal * FMath::Max(0., -Delta.Dot(Normal) - Limits.Last().Gap);
			}
		});
		// 다음 이웃을 피하면서 앞선 제한을 넘을 수 있어 전체 이동을 다시 모든 제한에 맞춘다.
		double Fraction = 1;
		for (const auto& Limit : Limits)
		{
			const double Closing = -Delta.Dot(Limit.Normal);
			if (Closing > Limit.Gap)
			{
				Fraction = FMath::Min(Fraction, Limit.Gap / Closing);
			}
		}
		Delta *= Fraction;
		if (Delta.IsNearlyZero(UE_KINDA_SMALL_NUMBER))
		{
			return false;
		}
		const FVector StepExtent = EnemyNavigation::SearchExtent(Settings.StepSearchExtent, Settings);
		FNavLocation Next;
		if (!Nav.ProjectPoint(Feet + Delta, Next, StepExtent)
			|| !EnemyNavigation::SameXY(Feet + Delta, Next.Location)
			|| (RecoveryNode != FNavLocation().NodeRef
				? Next.NodeRef != RecoveryNode || Nav.Raycast(Next.Location, Feet, Hit, Nav.GetDefaultQueryFilter())
				: Nav.Raycast(Feet, Next.Location, Hit, Nav.GetDefaultQueryFilter())))
		{
			E.Repath = 0;
			return false;
		}
		Destination = FVector(P.X + Delta.X, P.Y + Delta.Y, Next.Location.Z + Offset.Z);
		const FCollisionShape Shape = FCollisionShape::MakeCapsule(E.Radius, E.HalfHeight);
		FHitResult Block;
		if (World.SweepSingleByChannel(Block, P, Destination, FQuat::Identity, ECC_Pawn, Shape))
		{
			// 벽을 따라 바뀐 이동 경로도 내비게이션과 이웃의 허용 범위를 벗어나면 안 된다.
			const FVector Slide = FVector::VectorPlaneProject(Delta, Block.Normal.GetSafeNormal2D());
			FNavLocation Along;
			if (Block.bStartPenetrating || Slide.IsNearlyZero(UE_KINDA_SMALL_NUMBER)
				|| !Nav.ProjectPoint(Feet + Slide, Along, StepExtent)
				|| !EnemyNavigation::SameXY(Feet + Slide, Along.Location)
				|| Nav.Raycast(Feet, Along.Location, Hit, Nav.GetDefaultQueryFilter()))
			{
				return false;
			}
			Destination = Along.Location + Offset;
			if (Limits.ContainsByPredicate([&](const FPlaneLimit& Limit)
				{ return -Slide.Dot(Limit.Normal) > Limit.Gap; })
				|| World.SweepTestByChannel(P, Destination, FQuat::Identity, ECC_Pawn, Shape))
			{
				return false;
			}
		}
		return true;
	}
}

void UEnemyChaseProcessor::Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context)
{
	UWorld* World = Context.GetWorld();
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(World, 0);
	auto* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!IsValid(Player) || !Navigation || Context.GetDeltaTimeSeconds() <= 0.f)
	{
		return;
	}

	auto* System = World->GetSubsystem<UMassEnemySubsystem>();
	const FVector Goal = Player->GetActorLocation() - FVector(0, 0, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const float PlayerRadius = Player->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const float Dt = Context.GetDeltaTimeSeconds();
	const FEnemyMovementSettings& Settings = System->MovementSettings;
	int32 PathBudget = Settings.MaxPathQueriesPerFrame;
	// 같은 내비게이션 데이터를 쓰는 적끼리 이번 실행의 플레이어 투영 위치를 공유한다.
	TMap<const ANavigationData*, FNavLocation> Goals;
	Query.ForEachEntityChunk(Context, [&](FMassExecutionContext& Chunk)
	{
		auto Enemies = Chunk.GetMutableFragmentView<FEnemySimulationFragment>();
		for (int32 I = 0; I < Chunk.GetNumEntities(); ++I)
		{
			auto& E = Enemies[I];
			E.Velocity = FVector::ZeroVector;
			// 준비와 회복 중에는 경로 탐색, 이웃 회피, 위치와 방향 갱신을 모두 보류한다.
			if (E.IsAttacking())
			{
				continue;
			}
			const ANavigationData* Nav = E.Nav.Get();
			if (!Nav || E.Health <= 0)
			{
				continue;
			}
			const auto Entity = Chunk.GetEntity(I);
			if (!Goals.Contains(Nav))
			{
				FNavLocation Projected;
				Nav->ProjectPoint(Goal, Projected, System->GoalProjectionExtent);
				Goals.Add(Nav, Projected);
			}
			const FNavLocation& Target = Goals.FindChecked(Nav);
			if (!Target.HasNodeRef())
			{
				continue;
			}
			const FVector Start = E.Transform.GetLocation();
			const FVector Offset(0, 0, E.HalfHeight + Settings.GroundClearance);
			const double StopDistance = PlayerRadius + E.Radius + E.AcceptanceRadius;
			E.Repath -= Dt;
			double DistanceLeft = double(E.Speed) * Dt;
			for (int32 StepsLeft = Settings.MaxMovementSteps; StepsLeft > 0 && DistanceLeft > UE_SMALL_NUMBER; --StepsLeft)
			{
				const FVector Feet = E.Transform.GetLocation() - Offset;
				const double Gap = FVector::Dist2D(Feet, Goal) - StopDistance;
				const bool bSameFloor = FMath::Abs(Feet.Z - Goal.Z) < E.HalfHeight;
				if (bSameFloor && Gap <= UE_KINDA_SMALL_NUMBER)
				{
					break;
				}

				NavNodeRef RecoveryNode = FNavLocation().NodeRef;
				if (!UpdateWaypoint(this, *Navigation, *Nav, Target, Feet, Settings, E, PathBudget, RecoveryNode))
				{
					break;
				}

				const double ToWaypoint = FVector::Dist2D(Feet, E.Waypoint);
				double Step = FMath::Min(EnemyNavigation::NextStep(DistanceLeft, StepsLeft, Settings), ToWaypoint);
				if (bSameFloor && EnemyNavigation::SameXY(E.Waypoint, Target.Location))
				{
					Step = FMath::Min(Step, Gap);
				}
				FVector Destination;
				if (Step <= UE_SMALL_NUMBER || !TryMoveStep(*World, *Nav, *System, Entity, E, Settings, Offset, Step, RecoveryNode, Destination))
				{
					break;
				}

				E.Transform.SetLocation(Destination);
				// 다음 구간의 이웃 조회와 뒤에서 처리할 적 모두 새 위치를 사용한다.
				System->MoveCell(Entity, Destination);
				DistanceLeft -= Step;
				if (EnemyNavigation::SameXY(Destination, E.Waypoint))
				{
					E.Repath = 0;
				}
			}

			// 애니메이션에는 마지막 구간이 아닌 프레임 전체의 실제 변위를 전달한다.
			E.Velocity = (E.Transform.GetLocation() - Start) / Dt;
			if (!E.Velocity.IsNearlyZero())
			{
				E.Transform.SetRotation(E.Velocity.GetSafeNormal2D().Rotation().Quaternion());
			}
		}
	});
}
