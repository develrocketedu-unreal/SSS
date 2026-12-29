#pragma once

#include "NavigationData.h"
#include "NavMesh/RecastNavMesh.h"

namespace EnemyNavigation
{
	// 출발점 자체의 차단만 검사한다. 플레이어까지 직선이 막혀도 우회가 가능한 후보는 남긴다.
	inline bool IsBlockedStart(const ANavigationData& Nav, const FNavLocation& Point)
	{
		FVector Hit;
		return Nav.Raycast(Point.Location, Point.Location, Hit, Nav.GetDefaultQueryFilter());
	}

	// 같은 볼록 폴리곤 안에서만 보정한다. 경계에서 시작하는 검사가 실패하므로 안쪽에서 역방향으로 확인한다.
	inline bool FindInset(const ANavigationData& Nav, const FNavLocation& Edge, FNavLocation& Inside)
	{
#if WITH_RECAST
		const auto* Mesh = Cast<ARecastNavMesh>(&Nav);
		FVector Center;
		if (!Mesh || !Edge.HasNodeRef() || !Mesh->GetPolyCenter(Edge.NodeRef, Center))
		{
			return false;
		}
		constexpr double InsetCm = 2.;
		const FVector Probe = Edge.Location + (Center - Edge.Location).GetClampedToMaxSize(InsetCm);
		FVector Hit;
		return Nav.ProjectPoint(Probe, Inside, FVector(1, 1, 45))
			&& Inside.NodeRef == Edge.NodeRef
			&& FVector::DistSquared2D(Inside.Location, Probe) <= 0.0001
			&& !Nav.Raycast(Inside.Location, Edge.Location, Hit, Nav.GetDefaultQueryFilter());
#else
		return false;
#endif
	}
}
