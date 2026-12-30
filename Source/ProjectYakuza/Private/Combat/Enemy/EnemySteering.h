#pragma once

#include "Combat/Enemy/EnemyMovementSettings.h"
#include "Combat/Enemy/EnemySimulationFragment.h"

namespace EnemySteering
{
	inline void ClearApproach(FEnemySimulationFragment& E)
	{
		E.ApproachOffset = FVector2D::ZeroVector;
		E.SlotRefresh = 0.f;
		E.StuckTime = 0.f;
		E.AvoidanceSide = 0;
	}

	inline void StopChase(FEnemySimulationFragment& E)
	{
		ClearApproach(E);
		E.Velocity = FVector::ZeroVector;
		E.bFacingMovement = false;
		E.bDirectPath = false;
		E.Repath = 0.f;
	}

	// 인접한 캡슐 중심 사이의 현 길이가 두 반경과 여유 거리의 합 이상이어야 한다.
	inline int32 SlotCount(double RingRadius, double Radius, const FEnemyMovementSettings& Settings)
	{
		const double Ratio = (Radius + Settings.SlotSpacing * 0.5) / RingRadius;
		if (Ratio > 1.)
		{
			return 1;
		}
		const double HalfAngle = FMath::Asin(Ratio);
		return HalfAngle > UE_SMALL_NUMBER
			? FMath::FloorToInt32(FMath::Min(double(Settings.MaxSlotCandidates), UE_DOUBLE_PI / HalfAngle))
			: Settings.MaxSlotCandidates;
	}

	// 이동 범위가 작을 때 정규화된 오차가 몸 방향이 되지 않도록 실제 속도와 회전을 분리한다.
	inline void UpdateFacing(FEnemySimulationFragment& E, const FVector& ToPlayer, bool bFacePlayer,
		const FEnemyMovementSettings& Settings, float Dt)
	{
		if (E.IsAttacking())
		{
			return;
		}
		const double Threshold = E.bFacingMovement ? Settings.FacingStopSpeed : Settings.FacingStartSpeed;
		E.bFacingMovement = E.Velocity.SizeSquared2D() > Threshold * Threshold;
		if (!bFacePlayer && !E.bFacingMovement)
		{
			return;
		}
		const FVector Target = (bFacePlayer ? ToPlayer : E.Velocity).GetSafeNormal2D();
		if (!Target.IsNearlyZero())
		{
			const double Yaw = FMath::FixedTurn(E.Transform.Rotator().Yaw, Target.Rotation().Yaw, double(Settings.TurnRate) * Dt);
			E.Transform.SetRotation(FRotator(0., Yaw, 0.).Quaternion());
		}
	}

	// 가까운 적이 뒤쪽 빈자리를 향해 플레이어를 가로지르지 않도록 원의 접선으로 진입한다.
	inline FVector ApproachDirection(const FVector& FromPlayer, const FVector2D& Slot, int32 Side)
	{
		const FVector Out = FromPlayer.GetSafeNormal2D();
		const FVector Target(Slot, 0.);
		const FVector Direct = (Target - FromPlayer).GetSafeNormal2D();
		const double Ring = Slot.Size();
		if (FVector::DotProduct(FromPlayer, Target) >= Ring * Ring)
		{
			return Direct;
		}
		const FVector Tangent(-Out.Y, Out.X, 0.);
		const double Cross = Tangent.Dot(Target);
		const double Sign = FMath::IsNearlyZero(Cross) ? Side : FMath::Sign(Cross);
		const double Sin = FMath::Min(1., Ring / FromPlayer.Size2D());
		return Sign * Sin * Tangent - FMath::Sqrt(1. - Sin * Sin) * Out;
	}
}
