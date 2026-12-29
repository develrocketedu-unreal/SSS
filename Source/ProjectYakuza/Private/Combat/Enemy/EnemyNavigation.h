#pragma once

#include "NavigationData.h"
#include "Combat/Enemy/EnemyMovementSettings.h"
#include "NavMesh/RecastNavMesh.h"

namespace EnemyNavigation
{
	// 검사 예산이 부족하면 구간을 늘려 남은 거리 전체를 스윕한다.
	inline double NextStep(double DistanceLeft, int32 StepsLeft, const FEnemyMovementSettings& Settings)
	{
		const double Preferred = Settings.PreferredStepLength;
		return FMath::Min(DistanceLeft, FMath::Max(Preferred, DistanceLeft / StepsLeft));
	}

	// 재투영의 수평 오차만 허용한다. 이동 반경이나 경로 탐색 범위가 아니다.
	inline constexpr double ProjectionToleranceCm = 0.01;

	inline bool SameXY(const FVector& A, const FVector& B)
	{
		return FVector::DistSquared2D(A, B) <= FMath::Square(ProjectionToleranceCm);
	}

	inline FVector SearchExtent(float Horizontal, const FEnemyMovementSettings& Settings)
	{
		return FVector(Horizontal, Horizontal, Settings.ProjectionHalfHeight);
	}

	// 출발점 자체의 차단만 검사한다. 플레이어까지 직선이 막혀도 우회가 가능한 후보는 남긴다.
	inline bool IsBlockedStart(const ANavigationData& Nav, const FNavLocation& Point)
	{
		FVector Hit;
		return Nav.Raycast(Point.Location, Point.Location, Hit, Nav.GetDefaultQueryFilter());
	}

	// 같은 볼록 폴리곤 안에서만 보정한다. 경계에서 시작하는 검사가 실패하므로 안쪽에서 역방향으로 확인한다.
	inline bool FindInset(const ANavigationData& Nav, const FNavLocation& Edge,
		const FEnemyMovementSettings& Settings, FNavLocation& Inside)
	{
#if WITH_RECAST
		const auto* Mesh = Cast<ARecastNavMesh>(&Nav);
		FVector Center;
		if (!Mesh || !Edge.HasNodeRef() || !Mesh->GetPolyCenter(Edge.NodeRef, Center))
		{
			return false;
		}
		const FVector Probe = Edge.Location + (Center - Edge.Location).GetClampedToMaxSize(Settings.EdgeInset);
		FVector Hit;
		return Nav.ProjectPoint(Probe, Inside, SearchExtent(Settings.EdgeSearchExtent, Settings))
			&& Inside.NodeRef == Edge.NodeRef
			&& SameXY(Inside.Location, Probe)
			&& !Nav.Raycast(Inside.Location, Edge.Location, Hit, Nav.GetDefaultQueryFilter());
#else
		return false;
#endif
	}
}
