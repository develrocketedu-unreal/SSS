#include "Combat/Enemy/EnemyChaseProcessor.h"

#include "Combat/Enemy/EnemySimulationFragment.h"
#include "Combat/Enemy/EnemySteering.h"
#include "Combat/Enemy/MassEnemySubsystem.h"

#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "Character/ProjectYakuzaCharacter.h"
#include "Components/CapsuleComponent.h"
#include "Combat/Enemy/EnemyNavigation.h"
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
			E.bDirectPath = !bBlocked;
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

	// 접근 방향에서 가까운 순으로 양쪽을 확인한다. 플레이어의 시선은 배치에 사용하지 않는다.
	FVector2D SelectApproach(UWorld& World, const ANavigationData& Nav, const UMassEnemySubsystem& System,
		FMassEntityHandle Entity, const FEnemySimulationFragment& E, const FEnemyMovementSettings& Settings,
		const FVector& Goal, const FVector& Feet, double Ring, int32 Side)
	{
		struct FClaim
		{
			FVector2D Offset;
			double SeparationSquared;
		};
		TArray<FClaim, TInlineAllocator<16>> Claims;
		System.Visit(Goal, Goal, Settings.SurroundRadius, [&](auto Other, const auto& Neighbor)
		{
			const FVector Relative = Neighbor.Transform.GetLocation() - Goal;
			if (Other == Entity || FMath::Abs(Relative.Z - Neighbor.HalfHeight - Settings.GroundClearance) > Neighbor.HalfHeight
				|| Relative.SizeSquared2D() > FMath::Square(double(Settings.SurroundRadius)))
			{
				return;
			}
			const double Separation = E.Radius + Neighbor.Radius + Settings.SlotSpacing;
			if (Neighbor.IsAttacking() || Relative.Size2D() <= Ring + Neighbor.Radius - E.Radius + Settings.SlotSpacing)
			{
				Claims.Add({FVector2D(Relative), Separation * Separation});
			}
			else if (!Neighbor.ApproachOffset.IsZero())
			{
				Claims.Add({Neighbor.ApproachOffset, Separation * Separation});
			}
		});

		const int32 Count = EnemySteering::SlotCount(Ring, E.Radius, Settings);
		const double Arc = 2. * UE_DOUBLE_PI / Count;
		const FVector Relative = Feet - Goal;
		const int32 Nearest = FMath::RoundToInt(FMath::Atan2(Relative.Y, Relative.X) / Arc);
		// 유효한 예약은 재사용한다. 플레이어가 지나쳐 반대편이 된 예약은 해제한다.
		const bool bKeep = !E.ApproachOffset.IsZero() && FVector2D::DotProduct(E.ApproachOffset, FVector2D(Relative)) > 0.;
		for (int32 I = bKeep ? -1 : 0; I < Count; ++I)
		{
			const int32 Shift = ((I + 1) / 2) * (I % 2 ? Side : -Side);
			const double Angle = (Nearest + Shift) * Arc;
			const FVector2D Candidate = I < 0 ? E.ApproachOffset : FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Ring;
			if (Claims.ContainsByPredicate([&](const FClaim& Claim)
				{ return (Claim.Offset - Candidate).SizeSquared() < Claim.SeparationSquared; }))
			{
				continue;
			}
			const FVector Point = Goal + FVector(Candidate, 0.);
			FNavLocation Slot;
			FVector Hit;
			if (Nav.ProjectPoint(Point, Slot, EnemyNavigation::SearchExtent(Settings.StepSearchExtent, Settings))
				&& EnemyNavigation::SameXY(Point, Slot.Location)
				&& !Nav.Raycast(Feet, Slot.Location, Hit, Nav.GetDefaultQueryFilter())
				&& !World.LineTraceTestByObjectType(Slot.Location + FVector::UpVector * E.HalfHeight,
					Goal + FVector::UpVector * E.HalfHeight, FCollisionObjectQueryParams(ECC_WorldStatic)))
			{
				return Candidate;
			}
		}
		return FVector2D::ZeroVector;
	}

	bool TryMoveStep(UWorld& World, const ANavigationData& Nav, const UMassEnemySubsystem& System,
		FMassEntityHandle Entity, FEnemySimulationFragment& E, const FEnemyMovementSettings& Settings,
		const FVector& Offset, const FVector& Direction, bool bQueued, double Step, NavNodeRef RecoveryNode, FVector& Destination)
	{
		const FVector P = E.Transform.GetLocation();
		const FVector Feet = P - Offset;
		FVector Hit;
		const FVector Right(-Direction.Y, Direction.X, 0.);
		// 빈자리가 없는 후열은 좌우로 추월을 시도하지 않고 접촉면을 따라 간격만 좁힌다.
		const double LookAhead = E.bDirectPath && !bQueued ? Settings.AvoidanceLookAhead : 0.;
		double Pressure = 0.;
		double PreferredSide = 0.;
		struct FPlaneLimit
		{
			FVector Normal;
			double Gap;
		};
		// 인라인 용량은 할당 최적화일 뿐 이웃 수를 제한하지 않는다.
		TArray<FPlaneLimit, TInlineAllocator<12>> Limits;
		System.Visit(P, P, E.Radius + FMath::Max(Step, LookAhead), [&](auto Other, const auto& Neighbor)
		{
			const FVector Gap = P - Neighbor.Transform.GetLocation();
			if (Other == Entity || FMath::Abs(Gap.Z) > E.HalfHeight + Neighbor.HalfHeight)
			{
				return;
			}
			const double Width = E.Radius + Neighbor.Radius;
			const double Clearance = Gap.Size2D() - Width;
			if (LookAhead > 0. && Clearance < LookAhead && Gap.Dot(Direction) < 0.)
			{
				const double Lateral = Gap.Dot(Right) / Width;
				const double Weight = (1. - FMath::Abs(Lateral)) * (1. - FMath::Max(0., Clearance) / LookAhead);
				if (Weight > Pressure)
				{
					Pressure = Weight;
					PreferredSide = Lateral;
				}
			}
			if (Clearance < Step)
			{
				const FVector Normal = Gap.GetSafeNormal2D();
				Limits.Add({ Normal, FMath::Max(0., Clearance) });
			}
		});
		// 같은 장애물 앞에서 매 프레임 좌우가 뒤집히지 않도록 진행 가능한 동안 선택을 유지한다.
		if (Pressure > 0. && E.AvoidanceSide == 0)
		{
			E.AvoidanceSide = FMath::IsNearlyZero(PreferredSide) ? (Entity.Index % 2 ? 1 : -1) : FMath::Sign(PreferredSide);
		}
		else if (Pressure == 0.)
		{
			E.AvoidanceSide = 0;
		}
		FVector Delta = (Direction + Right * (Pressure * E.AvoidanceSide * Settings.AvoidanceWeight)).GetSafeNormal2D() * Step;
		for (const auto& Limit : Limits)
		{
			Delta += Limit.Normal * FMath::Max(0., -Delta.Dot(Limit.Normal) - Limit.Gap);
		}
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
	auto* System = World->GetSubsystem<UMassEnemySubsystem>();
	auto* Player = System->GetAttackTarget();
	auto* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!Player || !Navigation || !Player->GetBaseAttributeSet() || Player->GetBaseAttributeSet()->GetHealth() <= 0.f
		|| Context.GetDeltaTimeSeconds() <= 0.f)
	{
		Query.ForEachEntityChunk(Context, [](FMassExecutionContext& Chunk)
		{
			for (auto& Enemy : Chunk.GetMutableFragmentView<FEnemySimulationFragment>())
			{
				EnemySteering::StopChase(Enemy);
			}
		});
		return;
	}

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
				EnemySteering::StopChase(E);
				continue;
			}
			const ANavigationData* Nav = E.Nav.Get();
			if (!Nav || E.Health <= 0)
			{
				EnemySteering::StopChase(E);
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
				EnemySteering::StopChase(E);
				continue;
			}
			const FVector Start = E.Transform.GetLocation();
			const FVector Offset(0, 0, E.HalfHeight + Settings.GroundClearance);
			const double StopDistance = PlayerRadius + E.Radius + E.AcceptanceRadius;
			E.Repath -= Dt;
			E.SlotRefresh -= Dt;
			bool bWaiting = false;
			bool bQueued = false;
			FVector Intended = FVector::ZeroVector;
			double DistanceLeft = double(E.Speed) * Dt;
			for (int32 StepsLeft = Settings.MaxMovementSteps; StepsLeft > 0 && DistanceLeft > UE_SMALL_NUMBER; --StepsLeft)
			{
				const FVector Feet = E.Transform.GetLocation() - Offset;
				const double Gap = FVector::Dist2D(Feet, Goal) - StopDistance;
				const bool bSameFloor = FMath::Abs(Feet.Z - Goal.Z) < E.HalfHeight;
				if (bSameFloor && Gap <= UE_KINDA_SMALL_NUMBER)
				{
					EnemySteering::ClearApproach(E);
					bWaiting = true;
					break;
				}

				NavNodeRef RecoveryNode = FNavLocation().NodeRef;
				if (!UpdateWaypoint(this, *Navigation, *Nav, Target, Feet, Settings, E, PathBudget, RecoveryNode))
				{
					EnemySteering::ClearApproach(E);
					break;
				}

				const double ToWaypoint = FVector::Dist2D(Feet, E.Waypoint);
				Intended = (E.Waypoint - Feet).GetSafeNormal2D();
				bQueued = false;
				if (E.bDirectPath && bSameFloor && Gap + StopDistance <= Settings.SurroundRadius)
				{
					const int32 Side = E.AvoidanceSide ? E.AvoidanceSide : (Entity.Index % 2 ? 1 : -1);
					if (E.SlotRefresh <= 0.f)
					{
						E.ApproachOffset = SelectApproach(*World, *Nav, *System, Entity, E, Settings, Goal, Feet, StopDistance, Side);
						E.SlotRefresh = Settings.SlotRefreshInterval;
					}
					if (!E.ApproachOffset.IsZero())
					{
						Intended = EnemySteering::ApproachDirection(Feet - Goal, E.ApproachOffset, Side);
					}
					else
					{
						bQueued = true;
						Intended = (Goal - Feet).GetSafeNormal2D();
					}
				}
				else
				{
					E.ApproachOffset = FVector2D::ZeroVector;
					E.SlotRefresh = 0.f;
				}
				double Step = FMath::Min(EnemyNavigation::NextStep(DistanceLeft, StepsLeft, Settings), ToWaypoint);
				if (bQueued)
				{
					Step = FMath::Min(Step, Gap - E.Radius * 2. - Settings.SlotSpacing);
				}
				if (bSameFloor && EnemyNavigation::SameXY(E.Waypoint, Target.Location))
				{
					Step = FMath::Min(Step, Gap);
				}
				FVector Destination;
				if (Step <= UE_SMALL_NUMBER || !TryMoveStep(*World, *Nav, *System, Entity, E, Settings,
					Offset, Intended, bQueued, Step, RecoveryNode, Destination))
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
			if (!bWaiting && !bQueued && !Intended.IsNearlyZero() && E.Velocity.Dot(Intended) < E.Speed * Settings.MinProgressRatio)
			{
				E.StuckTime += Dt;
				if (E.StuckTime >= Settings.StuckRetryInterval)
				{
					const int8 PreviousSide = E.AvoidanceSide;
					EnemySteering::ClearApproach(E);
					E.AvoidanceSide = -PreviousSide;
					E.Repath = 0.f;
				}
			}
			else
			{
				E.StuckTime = 0.f;
			}
			EnemySteering::UpdateFacing(E, Goal - E.Transform.GetLocation(), bWaiting || bQueued, Settings, Dt);
		}
	});
}
