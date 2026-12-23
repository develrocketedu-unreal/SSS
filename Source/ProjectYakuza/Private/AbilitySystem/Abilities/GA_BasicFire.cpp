#include "AbilitySystem/Abilities/GA_BasicFire.h"

#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbilityTypes.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "AbilitySystem/ProjectGameplayTags.h"
#include "Combat/Projectile/ProjectileSubsystem.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "GameplayEffect.h"
#include "Character/EnemyCharacter.h"
#include "CollisionQueryParams.h"
#include "CollisionShape.h"
#include "Engine/OverlapResult.h"
#include "ProjectYakuza.h"

UGA_BasicFire::UGA_BasicFire()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	
	FGameplayTagContainer AssetTags;
	AssetTags.AddTag(ProjectGameplayTags::Ability_Attack_BasicFire);
	
	SetAssetTags(AssetTags);
	
	ActivationBlockedTags.AddTag(ProjectGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ProjectGameplayTags::State_Stunned);
}

void UGA_BasicFire::ActivateAbility(
	const FGameplayAbilitySpecHandle Handle, 
	const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, 
	const FGameplayEventData* TriggerEventData)
{
	UAbilitySystemComponent* ASC = ActorInfo ? ActorInfo->AbilitySystemComponent.Get() : nullptr;
	AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	APlayerController* PlayerController = ActorInfo ? ActorInfo->PlayerController.Get() : nullptr;
	UWorld* World = IsValid(AvatarActor) ? AvatarActor->GetWorld() : nullptr;
	
	if (!IsValid(ASC)
		|| !IsValid(AvatarActor)
		|| !IsValid(PlayerController)
		|| !PlayerController->IsLocalController()
		|| !World
		|| !World->GetSubsystem<UProjectileSubsystem>())
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		
		return;
	}
	
	if (!ASC->HasAttributeSetForAttribute(UBaseAttributeSet::GetAttackSpeedAttribute()))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		
		return;
	}
	
	if (!DamageEffectClass || !FMath::IsFinite(ProjectileDamage) || ProjectileDamage <= 0.0f)
	{
		UE_LOG(
			LogProjectYakuza,
			Error,
			TEXT("BasicFire has invalid damage settings."));

		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);

		return;
	}
	
	if (!CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		
		return;
	}
	
	if (!IsActive())
	{
		return;
	}
	
	BoundASC = ASC;
	AttackWorld = World;
	
	AttackSpeedChangedHandle = ASC->GetGameplayAttributeValueChangeDelegate(
		UBaseAttributeSet::GetAttackSpeedAttribute())
		.AddUObject(this, &UGA_BasicFire::OnAttackSpeedChanged);
	
	FireAndScheduleNext();
}

void UGA_BasicFire::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	StopAttackLoop();
	
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UGA_BasicFire::FireAndScheduleNext()
{
	if (!IsActive())
	{
		return;
	}
	
	UAbilitySystemComponent* ASC = BoundASC.Get();
	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();
	AActor* AvatarActor = ActorInfo ? ActorInfo->AvatarActor.Get() : nullptr;
	
	if (!IsValid(ASC) || !IsValid(AvatarActor) || !AttackWorld.IsValid())
	{
		EndAbility(
			GetCurrentAbilitySpecHandle(), 
			ActorInfo,
			GetCurrentActivationInfo(), 
			false, 
			true);
		
		return;
	}
	
	const bool bIsDead = 
		ASC->HasMatchingGameplayTag(ProjectGameplayTags::State_Dead) 
	|| ASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute()) <= 0.0;
	
	if (bIsDead)
	{
		EndAbility(
			GetCurrentAbilitySpecHandle(),
			ActorInfo,
			GetCurrentActivationInfo(),
			false,
			true);
		
		return;
	}
	
	const bool bIsStunned = 
		ASC->HasMatchingGameplayTag(ProjectGameplayTags::State_Stunned);
	
	if (!bIsStunned)
	{
		FireProjectile();
	}
	
	ScheduleNextAttack();
}

bool UGA_BasicFire::FireProjectile()
{
	UWorld* World = AttackWorld.Get();
	
	if (!World)
	{
		return false;
	}
	
	UProjectileSubsystem* ProjectileSubsystem = World->GetSubsystem<UProjectileSubsystem>();
	
	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();
	
	if (!ProjectileSubsystem || !ActorInfo)
	{
		return false;
	}
	
	AActor* AvatarActor = ActorInfo->AvatarActor.Get();
	
	if (!IsValid(AvatarActor))
	{
		return false;
	}
	
	FVector SpawnPosition;
	FVector FireDirection;
	
	if (!CalculateAimDirection(SpawnPosition, FireDirection))
	{
		return false;
	}
	
	FProjectileSpawnParams Params;
	
	Params.SourceActor = AvatarActor;
	Params.Position = SpawnPosition;
	Params.Direction = FireDirection;

	Params.Speed = ProjectileSpeed;
	Params.LifeTime = ProjectileLifeTime;
	Params.CollisionRadius = ProjectileCollisionRadius;
	
	Params.Damage = ProjectileDamage;
	Params.DamageEffectClass = DamageEffectClass;

	return ProjectileSubsystem->SpawnProjectile(Params);
}

bool UGA_BasicFire::CalculateAimDirection(FVector& OutPosition, FVector& OutDirection) const
{
	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();

    if (!ActorInfo)
    {
        return false;
    }

    AActor* AvatarActor = ActorInfo->AvatarActor.Get();
    UWorld* World = AttackWorld.Get();

    if (!IsValid(AvatarActor) || !World)
    {
        return false;
    }

    const float MaxTravelDistance = ProjectileSpeed * ProjectileLifeTime;

    if (!FMath::IsFinite(TargetSearchRadius)
        || !FMath::IsFinite(MaxTravelDistance)
        || !FMath::IsFinite(ProjectileCollisionRadius)
        || ProjectileCollisionRadius <= 0.0f)
    {
        return false;
    }

    const float SearchRadius = FMath::Min(TargetSearchRadius, MaxTravelDistance);

    if (SearchRadius <= 0.0f)
    {
        return false;
    }

    OutPosition = AvatarActor->GetActorLocation();
    OutDirection = FVector::ZeroVector;

    // Pawn 타입의 충돌 객체만 탐색한다.
    FCollisionObjectQueryParams ObjectQueryParams;
    ObjectQueryParams.AddObjectTypesToQuery(ECC_Pawn);
	
    FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(BasicFireTargeting), false);
    QueryParams.AddIgnoredActor(AvatarActor);

    TArray<FOverlapResult> Overlaps;
    World->OverlapMultiByObjectType(
        Overlaps,
        OutPosition,
        FQuat::Identity,
        ObjectQueryParams,
        FCollisionShape::MakeSphere(SearchRadius),
        QueryParams);

    FCollisionObjectQueryParams ObstacleQueryParams;
    ObstacleQueryParams.AddObjectTypesToQuery(ECC_WorldStatic);

    AEnemyCharacter* BestTarget = nullptr;

    double BestDistanceSquared = FMath::Square(static_cast<double>(SearchRadius));

    for (const FOverlapResult& Overlap : Overlaps)
    {
        AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(Overlap.GetActor());

        if (!IsValid(Enemy) || Enemy == AvatarActor || Enemy->IsDead())
        {
            continue;
        }

        const FVector TargetPosition = Enemy->GetActorLocation();

        const FVector ToTarget = TargetPosition - OutPosition;

        if (ToTarget.ContainsNaN() || ToTarget.IsNearlyZero())
        {
            continue;
        }

        const double DistanceSquared = ToTarget.SizeSquared();

        if (DistanceSquared > BestDistanceSquared || (BestTarget && DistanceSquared >= BestDistanceSquared))
        {
            continue;
        }

        if (bRequireClearShot
            && World->SweepTestByObjectType(
                OutPosition,
                TargetPosition,
                FQuat::Identity,
                ObstacleQueryParams,
                FCollisionShape::MakeSphere(
                    ProjectileCollisionRadius),
                QueryParams))
        {
            continue;
        }

        BestTarget = Enemy;
        BestDistanceSquared = DistanceSquared;
    }

    if (!IsValid(BestTarget))
    {
        return false;
    }

    OutDirection = (BestTarget->GetActorLocation() - OutPosition).GetSafeNormal();

    return !OutDirection.IsNearlyZero() && !OutDirection.ContainsNaN();
}

float UGA_BasicFire::GetAttackInterval() const
{
	const UAbilitySystemComponent* ASC = BoundASC.Get();
	
	if (!ASC)
	{
		return 0.0f;
	}

	const float AttackSpeed = ASC->GetNumericAttribute(UBaseAttributeSet::GetAttackSpeedAttribute());
	
	if (!FMath::IsFinite(AttackSpeed) || AttackSpeed <= 0.0f)
	{
		return 0.0f;
	}
	
	return 1.0f / AttackSpeed;
}

void UGA_BasicFire::ScheduleNextAttack()
{
	if (!IsActive())
	{
		return;
	}
	
	UWorld* World = AttackWorld.Get();
	
	const float AttackInterval = GetAttackInterval();
	
	if (!World || AttackInterval <= 0.0f)
	{
		EndAbility(
			GetCurrentAbilitySpecHandle(),
			GetCurrentActorInfo(),
			GetCurrentActivationInfo(),
			false,
			true);

		return;
	}
	
	ScheduledInterval = AttackInterval;

	World->GetTimerManager().SetTimer(
		AttackTimerHandle,
		this,
		&UGA_BasicFire::FireAndScheduleNext,
		AttackInterval,
		false);
}

void UGA_BasicFire::OnAttackSpeedChanged(const FOnAttributeChangeData& ChangeData)
{
	if (!IsActive())
	{
		return;
	}
	
	UWorld* World = AttackWorld.Get();
	
	if (!World || ScheduledInterval <= 0.0f)
	{
		return;
	}
	
	FTimerManager& TimerManager = World->GetTimerManager();
	
	const float RemainingTime = TimerManager.GetTimerRemaining(AttackTimerHandle);
	
	if (RemainingTime < 0.0f)
	{
		return;
	}
	
	if (FMath::IsNearlyEqual(ChangeData.OldValue, ChangeData.NewValue))
	{
		return;
	}
	
	const float NewInterval = GetAttackInterval();
	
	if (NewInterval <= 0.0f)
	{
		EndAbility(
			GetCurrentAbilitySpecHandle(),
			GetCurrentActorInfo(),
			GetCurrentActivationInfo(),
			false,
			true);

		return;
	}
	
	const float RemainingRatio = FMath::Clamp(RemainingTime / ScheduledInterval, 0.0f, 1.0f);
	const float NewRemainingTime = NewInterval * RemainingRatio;
	
	ScheduledInterval = NewInterval;
	
	TimerManager.SetTimer(
		AttackTimerHandle,
		this,
		&UGA_BasicFire::FireAndScheduleNext,
		NewInterval,
		false,
		FMath::Max(NewRemainingTime, 0.001f));
}

void UGA_BasicFire::StopAttackLoop()
{
	if (UWorld* World = AttackWorld.Get())
	{
		World->GetTimerManager().ClearTimer(AttackTimerHandle);
	}
	
	if (UAbilitySystemComponent* ASC = BoundASC.Get())
	{
		if (AttackSpeedChangedHandle.IsValid())
		{
			ASC->GetGameplayAttributeValueChangeDelegate(
				UBaseAttributeSet::GetAttackSpeedAttribute())
			.Remove(AttackSpeedChangedHandle);
		}
	}
	
	AttackTimerHandle.Invalidate();
	AttackSpeedChangedHandle.Reset();
	
	BoundASC.Reset();
	AttackWorld.Reset();
	
	ScheduledInterval = 0.0f;
}
