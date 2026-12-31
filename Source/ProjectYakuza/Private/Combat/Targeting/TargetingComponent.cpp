#include "Combat/Targeting/TargetingComponent.h"

#include "Character/BaseCharacter.h"
#include "Combat/Enemy/EnemySimulationFragment.h"
#include "Combat/Enemy/MassEnemySubsystem.h"
#include "Character/EnemyCharacter.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "AbilitySystem/ProjectGameplayTags.h"
#include "Components/CapsuleComponent.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"

UTargetingComponent::UTargetingComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

bool UTargetingComponent::StartTargeting(float InSearchRadius, float InProjectileRadius, bool bInRequireClearShot)
{
	UWorld* World = GetWorld();

	if (bTargetingActive
		|| !World
		|| !IsValid(GetOwner())
		|| !FMath::IsFinite(InSearchRadius)
		|| InSearchRadius <= 0.0f
		|| !FMath::IsFinite(InProjectileRadius)
		|| InProjectileRadius <= 0.0f
		|| !FMath::IsFinite(TargetRefreshInterval)
		|| TargetRefreshInterval <= 0.0f
		|| !FMath::IsFinite(TargetSwitchDistanceRatio)
		|| TargetSwitchDistanceRatio <= 0.0f
		|| TargetSwitchDistanceRatio > 1.0f)
	{
		return false;
	}

	SearchRadius = InSearchRadius;
	ProjectileRadius = InProjectileRadius;
	bRequireClearShot = bInRequireClearShot;

	bTargetingActive = true;

	RefreshTarget();

	World->GetTimerManager().SetTimer(
		TargetRefreshTimerHandle,
		this,
		&UTargetingComponent::RefreshTarget,
		TargetRefreshInterval,
		true);

	return true;
}

void UTargetingComponent::StopTargeting()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TargetRefreshTimerHandle);
	}

	TargetRefreshTimerHandle.Invalidate();

	CurrentTarget = {};

	bTargetingActive = false;

	SearchRadius = 0.0f;
	ProjectileRadius = 0.0f;
}

bool UTargetingComponent::UpdateSearchRadius(float InSearchRadius)
{
	// 타기팅이 종료된 상태에서는 탐색 반경을 변경하지 않는다.
	if (!bTargetingActive)
	{
		return false;
	}

	// 비정상적인 탐색 반경이 기존 설정을 덮어쓰지 않도록 한다.
	if (!FMath::IsFinite(InSearchRadius)
		|| InSearchRadius <= 0.0f)
	{
		return false;
	}

	// 사거리와 무관한 증강 획득 시 불필요한 적 탐색을 방지한다.
	if (SearchRadius == InSearchRadius)
	{
		return true;
	}

	// 기존 타기팅 상태와 탐색 타이머를 유지하면서
	// 변경된 탐색 반경만 적용한다.
	SearchRadius = InSearchRadius;

	// 기존 GAS 및 Mass 적 탐색 로직을 재사용한다.
	// 사거리 감소로 기존 대상이 범위를 벗어난 경우도 처리한다.
	RefreshTarget();

	return true;
}

AEnemyCharacter* UTargetingComponent::GetCurrentTarget() const
{
	FVector Point;
	return GetTargetLocation(Point) ? CurrentTarget.Actor.Get() : nullptr;
}

bool UTargetingComponent::Resolve(const FEnemyTarget& Target, FVector& Out) const
{
	if (Target.Entity.IsSet())
	{
		const auto* Mass = GetWorld()->GetSubsystem<UMassEnemySubsystem>();
		if (!Mass || !Mass->Location(Target, Out))
		{
			return false;
		}
		const FVector Offset = Out - GetOwner()->GetActorLocation();
		return !Offset.IsNearlyZero() && Offset.SizeSquared() <= FMath::Square(double(SearchRadius));
	}
	const auto* Enemy = Target.Actor.Get();
	if (!IsCandidateValid(Enemy))
	{
		return false;
	}
	Out = Enemy->GetActorLocation();
	return true;
}

bool UTargetingComponent::GetTargetLocation(FVector& Out) const
{
	return CanTarget() && GetWorld() && Resolve(CurrentTarget, Out);
}

bool UTargetingComponent::GetTargetForShot(FVector& Out)
{
	// 주기 탐색 이후 대상이 죽거나 사선이 막혔으면 발사 직전에 한 번만 다시 탐색한다.
	if (GetTargetLocation(Out) && HasClearShot(Out))
	{
		return true;
	}
	RefreshTarget();
	return GetTargetLocation(Out) && HasClearShot(Out);
}

void UTargetingComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopTargeting();

	Super::EndPlay(EndPlayReason);
}

void UTargetingComponent::RefreshTarget()
{
	UWorld* World = GetWorld();
    AActor* Owner = GetOwner();

    if (!World || !CanTarget())
    {
        CurrentTarget = {};

        return;
    }

    const FVector Origin = Owner->GetActorLocation();

    FCollisionObjectQueryParams ObjectQueryParams;
    ObjectQueryParams.AddObjectTypesToQuery(ECC_Pawn);

    FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RefreshCombatTarget), false);
    QueryParams.AddIgnoredActor(Owner);

    TArray<FOverlapResult> Overlaps;

    World->OverlapMultiByObjectType(
        Overlaps,
        Origin,
        FQuat::Identity,
        ObjectQueryParams,
        FCollisionShape::MakeSphere(SearchRadius),
        QueryParams);

    // 기존 대상이 유효하면 전환 비율만큼 더 가까운 후보만 허용해 잦은 조준 전환을 줄인다.
    const FEnemyTarget Existing = CurrentTarget;
    FEnemyTarget Best;
    double Limit = FMath::Square(double(SearchRadius));
    FVector Previous;
    if (Resolve(Existing, Previous) && HasClearShot(Previous))
    {
        Best = Existing;
        Limit = FVector::DistSquared(Origin, Previous) * FMath::Square(double(TargetSwitchDistanceRatio));
    }

    // Pawn 오버랩과 Mass 공간 조회의 후보를 같은 거리·시야 기준으로 비교한다.
    auto Consider = [&](const FEnemyTarget& Candidate, const FVector& Point)
    {
        const double Distance = FVector::DistSquared(Origin, Point);
        if (Candidate != Existing && Distance <= Limit && !(Point - Origin).IsNearlyZero() && HasClearShot(Point))
        {
            Best = Candidate;
            Limit = Distance;
        }
    };
    for (const FOverlapResult& Overlap : Overlaps)
    {
        auto* Enemy = Cast<AEnemyCharacter>(Overlap.GetActor());
        if (IsCandidateValid(Enemy))
        {
            Consider({Enemy, nullptr, {}}, Enemy->GetActorLocation());
        }
    }
    if (const auto* Mass = World->GetSubsystem<UMassEnemySubsystem>())
    {
        Mass->Visit(Origin, Origin, SearchRadius, [&](auto Entity, const auto& Enemy)
        {
            Consider({nullptr, World, Entity}, Enemy.Transform.GetLocation());
        });
    }
    CurrentTarget = Best;
    if (Best.IsSet() && Best != Existing)
    {
        TargetAcquired.Broadcast();
    }
}

bool UTargetingComponent::CanTarget() const
{
	if (!bTargetingActive)
	{
		return false;
	}

	const ABaseCharacter* Character = Cast<ABaseCharacter>(GetOwner());

	if (!IsValid(Character) || !Character->IsLocallyControlled())
	{
		return false;
	}

	const UAbilitySystemComponent* ASC = Character->GetAbilitySystemComponent();

	if (!IsValid(ASC))
	{
		return false;
	}

	return !ASC->HasMatchingGameplayTag(
				ProjectGameplayTags::State_Dead)
		&& !ASC->HasMatchingGameplayTag(
				ProjectGameplayTags::State_Stunned)
		&& ASC->GetNumericAttribute(
				UBaseAttributeSet::GetHealthAttribute()) > 0.0f;
}

bool UTargetingComponent::IsCandidateValid(const AEnemyCharacter* Enemy) const
{
	const AActor* Owner = GetOwner();

	if (!IsValid(Owner)
		|| !IsValid(Enemy)
		|| Enemy == Owner
		|| Enemy->GetWorld() != GetWorld()
		|| Enemy->IsDead()
		|| !Enemy->GetActorEnableCollision())
	{
		return false;
	}

	const UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();

	if (!IsValid(Capsule) || !Capsule->IsQueryCollisionEnabled())
	{
		return false;
	}

	const FVector ToTarget = Enemy->GetActorLocation() - Owner->GetActorLocation();

	if (ToTarget.ContainsNaN() || ToTarget.IsNearlyZero())
	{
		return false;
	}

	const double DistanceSquared = ToTarget.SizeSquared();

	return DistanceSquared <= FMath::Square(static_cast<double>(SearchRadius));
}

bool UTargetingComponent::HasClearShot(const FVector& Point) const
{
	if (!bRequireClearShot)
	{
		return true;
	}

	UWorld* World = GetWorld();
	const AActor* Owner = GetOwner();

	if (!World || !IsValid(Owner))
	{
		return false;
	}

	FCollisionObjectQueryParams ObjectQueryParams;
	ObjectQueryParams.AddObjectTypesToQuery(ECC_WorldStatic);

	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(TargetingClearShot), false);
	QueryParams.AddIgnoredActor(Owner);

	const bool bBlocked =
		World->SweepTestByObjectType(
			Owner->GetActorLocation(),
			Point,
			FQuat::Identity,
			ObjectQueryParams,
			FCollisionShape::MakeSphere(
				ProjectileRadius),
			QueryParams);

	return !bBlocked;
}


