#include "Combat/Targeting/TargetingComponent.h"

#include "Character/BaseCharacter.h"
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

	CurrentTarget.Reset();

	bTargetingActive = false;

	SearchRadius = 0.0f;
	ProjectileRadius = 0.0f;
}

AEnemyCharacter* UTargetingComponent::GetCurrentTarget() const
{
	if (!CanTarget())
	{
		return nullptr;
	}

	AEnemyCharacter* Enemy = CurrentTarget.Get();

	return IsCandidateValid(Enemy) ? Enemy : nullptr;
}

AEnemyCharacter* UTargetingComponent::GetTargetForShot()
{
	AEnemyCharacter* Enemy = GetCurrentTarget();

	if (Enemy && HasClearShot(Enemy))
	{
		return Enemy;
	}

	RefreshTarget();

	return GetCurrentTarget();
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
        CurrentTarget.Reset();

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

    AEnemyCharacter* BestTarget = nullptr;
    double BestDistanceSquared = FMath::Square(static_cast<double>(SearchRadius));
    AEnemyCharacter* ExistingTarget = CurrentTarget.Get();

    if (IsCandidateValid(ExistingTarget) && HasClearShot(ExistingTarget))
    {
        BestTarget = ExistingTarget;

        const double CurrentDistanceSquared = FVector::DistSquared(Origin, ExistingTarget->GetActorLocation());

        // 현재 타겟보다 충분히 가까운 적만 선택한다.
        BestDistanceSquared = CurrentDistanceSquared * FMath::Square(static_cast<double>(TargetSwitchDistanceRatio));
    }

    for (const FOverlapResult& Overlap : Overlaps)
    {
        AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(Overlap.GetActor());

        if (!IsCandidateValid(Enemy) || Enemy == ExistingTarget)
        {
            continue;
        }

        const double DistanceSquared = FVector::DistSquared(Origin, Enemy->GetActorLocation());

        if (DistanceSquared > BestDistanceSquared)
        {
            continue;
        }

        if (!HasClearShot(Enemy))
        {
            continue;
        }

        BestTarget = Enemy;
        BestDistanceSquared = DistanceSquared;
    }

    CurrentTarget = BestTarget;
    if (BestTarget && BestTarget != ExistingTarget)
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

bool UTargetingComponent::HasClearShot(const AEnemyCharacter* Enemy) const
{
	if (!bRequireClearShot)
	{
		return true;
	}

	UWorld* World = GetWorld();
	const AActor* Owner = GetOwner();

	if (!World || !IsValid(Owner) || !IsValid(Enemy))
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
			Enemy->GetActorLocation(),
			FQuat::Identity,
			ObjectQueryParams,
			FCollisionShape::MakeSphere(
				ProjectileRadius),
			QueryParams);

	return !bBlocked;
}


