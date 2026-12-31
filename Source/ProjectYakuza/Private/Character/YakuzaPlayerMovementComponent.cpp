#include "Character/YakuzaPlayerMovementComponent.h"

#include "Combat/Enemy/EnemySimulationFragment.h"
#include "Combat/Enemy/EnemySweep.h"
#include "Combat/Enemy/MassEnemySubsystem.h"
#include "Components/CapsuleComponent.h"
#include "Engine/World.h"

bool UYakuzaPlayerMovementComponent::MoveUpdatedComponentImpl(const FVector& Delta, const FQuat& NewRotation,
	bool bSweep, FHitResult* OutHit, ETeleportType Teleport)
{
	const auto* Capsule = Cast<UCapsuleComponent>(UpdatedComponent.Get());
	if (!bSweep || Teleport != ETeleportType::None || Delta.IsNearlyZero() || !Capsule
		|| !Capsule->IsQueryCollisionEnabled() || Capsule->GetCollisionResponseToChannel(ECC_Pawn) != ECR_Block)
	{
		return Super::MoveUpdatedComponentImpl(Delta, NewRotation, bSweep, OutHit, Teleport);
	}

	FVector Remaining = ConstrainDirectionToPlane(Delta);
	const auto* Enemies = GetWorld()->GetSubsystem<UMassEnemySubsystem>();
	if (!Enemies || Remaining.SizeSquared2D() < UE_SMALL_NUMBER)
	{
		return Super::MoveUpdatedComponentImpl(Delta, NewRotation, bSweep, OutHit, Teleport);
	}

	float Radius, HalfHeight;
	Capsule->GetScaledCapsuleSize(Radius, HalfHeight);
	// Mass는 물리 바디가 없으므로 Actor 캡슐과 동일한 이동 필터를 직접 적용한다.
	const bool bPassNormals = (Capsule->GetMoveIgnoreMask() & EnemyCollision::DodgePassMask) != 0;
	bool bMoved = false;
	double TimeLeft = 1.;
	// 밀집 구간에서 반복을 제한하고, 미끄러질 때마다 바뀐 경로로 이웃과 월드를 다시 검사한다.
	const int32 Iterations = FMath::Max(1, MaxMassCollisionIterations);
	for (int32 Pass = 0; Pass < Iterations; ++Pass)
	{
		const FVector Start = Capsule->GetComponentLocation();
		EnemySweep::FPlayerContact Contact;
		Enemies->Visit(Start, Start + Remaining, Radius, [&](auto, const FEnemySimulationFragment& Enemy)
		{
			if (Enemy.Health > 0 && !(bPassNormals && EnemyCollision::CanDodgeThrough(Enemy.EnemyRank)))
			{
				Contact.Consider(Start - Enemy.Transform.GetLocation(), Remaining,
					Radius + Enemy.Radius, HalfHeight + Enemy.HalfHeight);
			}
		});

		// 적과 닿기 전에 벽이 있으면 엔진의 충돌 처리를 우선한다. Mass 적은 올라설 수 있는 컴포넌트가 없다.
		FHitResult WorldHit(1.f);
		bMoved |= Super::MoveUpdatedComponentImpl(Remaining * Contact.Time, NewRotation, true, &WorldHit, Teleport);
		if (WorldHit.bBlockingHit)
		{
			// 부분 경로에서 나온 충돌 시각을 원래 이동 전체의 시간 비율로 환산한다.
			WorldHit.Time = 1. - TimeLeft + TimeLeft * Contact.Time * WorldHit.Time;
		}
		if (OutHit)
		{
			*OutHit = WorldHit;
		}
		if (WorldHit.bBlockingHit || Contact.Time >= 1. || !HasValidData() || UpdatedComponent != Capsule)
		{
			break;
		}
		TimeLeft *= 1. - Contact.Time;
		Remaining = FVector::VectorPlaneProject(Remaining, Contact.Normal) * (1. - Contact.Time);
		if (Remaining.IsNearlyZero())
		{
			break;
		}
	}
	return bMoved;
}
