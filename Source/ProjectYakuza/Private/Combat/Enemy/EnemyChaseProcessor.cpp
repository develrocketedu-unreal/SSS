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

void UEnemyChaseProcessor::Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context)
{
	UWorld* World = Context.GetWorld();
	ACharacter* Player = UGameplayStatics::GetPlayerCharacter(World, 0);
	auto* Navigation = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	if (!IsValid(Player) || !Navigation)
	{
		return;
	}

	auto* System = World->GetSubsystem<UMassEnemySubsystem>();
	const FVector Goal = Player->GetActorLocation() - FVector(0, 0, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
	const float PlayerRadius = Player->GetCapsuleComponent()->GetScaledCapsuleRadius();
	const float Dt = Context.GetDeltaTimeSeconds();
	int32 PathBudget = 8;
	// 같은 내비게이션 데이터를 쓰는 적끼리 이번 실행의 플레이어 투영 위치를 공유한다.
	TMap<const ANavigationData*, FNavLocation> Goals;
	Query.ForEachEntityChunk(Context, [&](FMassExecutionContext& Chunk)
	{
		auto Enemies = Chunk.GetMutableFragmentView<FEnemySimulationFragment>();
		for (int32 I = 0; I < Chunk.GetNumEntities(); ++I)
		{
			auto& E = Enemies[I];
			E.Velocity = FVector::ZeroVector;
			const ANavigationData* Nav = E.Nav.Get();
			if (!Nav || E.Health <= 0)
			{
				continue;
			}
			const auto Entity = Chunk.GetEntity(I);
			const FVector P = E.Transform.GetLocation();
			const FVector Offset(0, 0, E.HalfHeight + 2.);
			const FVector Feet = P - Offset;
			// 도착 여유는 두 캡슐 표면 사이의 거리다. 플레이어 쪽 이동 차단은 별도로 처리한다.
			const double Remaining = FVector::Dist2D(Feet, Goal) - PlayerRadius - E.Radius - E.AcceptanceRadius;
			if (Remaining <= 0.1 && FMath::Abs(Feet.Z - Goal.Z) < E.HalfHeight)
			{
				continue;
			}

			if (!Goals.Contains(Nav))
			{
				FNavLocation Projected;
				Nav->ProjectPoint(Goal, Projected, FVector(100,100,200));
				Goals.Add(Nav, Projected);
			}
			const FNavLocation& Target = Goals.FindChecked(Nav);
			if (!Target.HasNodeRef())
			{
				continue;
			}
			FVector Hit;
			FNavLocation Recovery;
			bool bRecovering = false;
			E.Repath -= Dt;
			if (E.Repath <= 0)
			{
				// 다음 경유점을 재사용하고, 직선 이동이 막혀 경로 탐색이 필요할 때만 프레임 예산을 쓴다.
				const bool bBlocked = Nav->Raycast(Feet, Target.Location, Hit, Nav->GetDefaultQueryFilter());
				FNavLocation Edge;
				bRecovering = bBlocked && FVector::DistSquared2D(Feet, Hit) <= 0.0001
					&& Nav->ProjectPoint(Feet, Edge, FVector(1, 1, 45))
					&& FVector::DistSquared2D(Feet, Edge.Location) <= 0.0001
					&& EnemyNavigation::IsBlockedStart(*Nav, Edge)
					&& EnemyNavigation::FindInset(*Nav, Edge, Recovery);
				if (bRecovering)
				{
					// 경계 복구도 일반 이동으로 처리해 이웃과 월드 충돌 검사를 유지한다.
					E.Waypoint = Recovery.Location;
					E.Repath = 0;
				}
				else if (bBlocked)
				{
					if (PathBudget <= 0)
					{
						continue;
					}
					--PathBudget;
					FPathFindingQuery Path(this, *Nav, Feet, Target.Location);
					Path.SetAllowPartialPaths(false);
					const auto Result = Navigation->FindPathSync(Path);
					if (!Result.IsSuccessful() || !Result.Path || Result.Path->GetPathPoints().Num() < 2)
					{
						E.Waypoint = Feet;
						E.Repath = 0.5f;
						continue;
					}
					const auto& Points = Result.Path->GetPathPoints();
					E.Waypoint = Points[1].Location;
					// 경로 모서리가 실제 캡슐에 너무 좁을 수 있어 바깥쪽 경유점을 검사한다.
					if (Points.Num() > 2)
					{
						const FVector In = (E.Waypoint - Feet).GetSafeNormal2D();
						const FVector Out = (Points[2].Location - E.Waypoint).GetSafeNormal2D();
						const FVector Wider = E.Waypoint + (In - Out).GetSafeNormal2D() * (E.Radius * 0.5f);
						FNavLocation Corner;
						if (Nav->ProjectPoint(Wider, Corner, FVector(4,4,45))
							&& !Nav->Raycast(Feet, Corner.Location, Hit, Nav->GetDefaultQueryFilter()))
						{
							E.Waypoint = Corner.Location;
						}
					}
					E.Repath = 0.6f;
				}
				else
				{
					E.Waypoint = Target.Location;
					E.Repath = 0.12f;
				}
			}

			const FVector Direction = (E.Waypoint - Feet).GetSafeNormal2D();
			const double Step = FMath::Min3(double(E.Speed * Dt), FVector::Dist2D(Feet, E.Waypoint), double(E.Radius * 0.5f));
			// 이웃을 파고드는 이동 성분만 줄이고 접선 방향은 남긴다.
			FVector Delta = Direction * Step;
			struct FPlaneLimit
			{
				FVector Normal;
				double Gap;
			};
			TArray<FPlaneLimit, TInlineAllocator<12>> Limits;
			System->Visit(P, P, E.Radius + Step, [&](auto Other, const auto& Neighbor)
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
			if (Delta.IsNearlyZero(0.01))
			{
				continue;
			}
			FNavLocation Next;
			if (!Nav->ProjectPoint(Feet + Delta, Next, FVector(3,3,45))
				|| FVector::DistSquared2D(Feet + Delta, Next.Location) > 0.0001
				|| (bRecovering
					? Next.NodeRef != Recovery.NodeRef || Nav->Raycast(Next.Location, Feet, Hit, Nav->GetDefaultQueryFilter())
					: Nav->Raycast(Feet, Next.Location, Hit, Nav->GetDefaultQueryFilter())))
			{
				E.Repath = 0;
				continue;
			}
			FVector Destination(P.X + Delta.X, P.Y + Delta.Y, Next.Location.Z + Offset.Z);
			const FCollisionShape Shape = FCollisionShape::MakeCapsule(E.Radius, E.HalfHeight);
			FHitResult Block;
			if (World->SweepSingleByChannel(Block, P, Destination, FQuat::Identity, ECC_Pawn, Shape))
			{
				// 벽을 따라 바뀐 이동 경로도 내비게이션과 이웃의 허용 범위를 벗어나면 안 된다.
				const FVector Slide = FVector::VectorPlaneProject(Delta, Block.Normal.GetSafeNormal2D());
				FNavLocation Along;
				if (Block.bStartPenetrating || Slide.IsNearlyZero(0.01)
					|| !Nav->ProjectPoint(Feet + Slide, Along, FVector(3,3,45))
					|| FVector::DistSquared2D(Feet + Slide, Along.Location) > 0.0001
					|| Nav->Raycast(Feet, Along.Location, Hit, Nav->GetDefaultQueryFilter()))
				{
					continue;
				}
				Destination = Along.Location + Offset;
				if (Limits.ContainsByPredicate([&](const FPlaneLimit& Limit)
					{ return -Slide.Dot(Limit.Normal) > Limit.Gap; })
					|| World->SweepTestByChannel(P, Destination, FQuat::Identity, ECC_Pawn, Shape))
				{
					continue;
				}
			}
			E.Velocity = (Destination - P) / Dt;
			E.Transform.SetLocation(Destination);
			E.Transform.SetRotation(E.Velocity.GetSafeNormal2D().Rotation().Quaternion());
			// 뒤에서 처리하는 적은 방금 확정한 새 위치를 기준으로 이웃을 찾는다.
			System->MoveCell(Entity, Destination);
		}
	});
}
