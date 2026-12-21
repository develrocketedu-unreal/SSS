#include "AI/EnemyAIController.h"

#include "Character/EnemyCharacter.h"
#include "Character/BaseCharacter.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "AbilitySystem/ProjectGameplayTags.h"

#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"
#include "Navigation/PathFollowingComponent.h"
#include "Engine/World.h"

void AEnemyAIController::OnPossess(APawn* InPawn)
{
	Super::OnPossess(InPawn);

	AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(InPawn);

	if (!IsValid(Enemy) || Enemy->IsDead())
	{
		return;
	}

	if (!GetWorld() || !FMath::IsFinite(ChaseRefreshInterval) || ChaseRefreshInterval <= 0.0f)
	{
		return;
	}

	// Start the chase refresh timer with a random initial delay to avoid synchronization issues between multiple AI controllers.
	const float InitialDelay = FMath::FRandRange(0.01f, ChaseRefreshInterval);

	GetWorld()->GetTimerManager().SetTimer(
		ChaseTimerHandle,
		this,
		&AEnemyAIController::RefreshChase,
		ChaseRefreshInterval,
		true,
		InitialDelay);
}

void AEnemyAIController::RefreshChase()
{
    AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(GetPawn());

    if (!IsValid(Enemy) || Enemy->IsDead())
    {
        StopChasing();

        return;
    }

    APawn* PlayerPawn = UGameplayStatics::GetPlayerPawn(this, 0);

    bool bValidTarget = IsValid(PlayerPawn);

    if (bValidTarget)
    {
	    if (const ABaseCharacter* PlayerCharacter = Cast<ABaseCharacter>(PlayerPawn))
        {
	        if (const UAbilitySystemComponent* PlayerASC = PlayerCharacter->GetAbilitySystemComponent())
            {
                bValidTarget =
                    !PlayerASC->HasMatchingGameplayTag(ProjectGameplayTags::State_Dead)
                    && PlayerASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute()) > 0.0f;
            }
        }
    }

    if (!bValidTarget)
    {
        if (GetMoveStatus() != EPathFollowingStatus::Idle)
        {
            StopMovement();
        }

        ChaseTarget.Reset();

        return;
    }

    if (ChaseTarget.Get() != PlayerPawn)
    {
        StopMovement();

        ChaseTarget = PlayerPawn;
    }

    // 기존 이동 요청이 진행 중이라면 유지한다.
    if (GetMoveStatus() != EPathFollowingStatus::Idle)
    {
        return;
    }

    const UPathFollowingComponent* PathFollowing =
        GetPathFollowingComponent();

    // 이미 목표에 도달했다면 이동 요청을 다시 생성하지 않는다.
    if (PathFollowing
        && PathFollowing->HasReached(
            *PlayerPawn,
            EPathFollowingReachMode::OverlapAgentAndGoal,
            AcceptanceRadius,
            true))
    {
        return;
    }

    MoveToActor(
        PlayerPawn,
        AcceptanceRadius, 
        true, 
        true, 
        false, 
        nullptr, 
        true);
}

void AEnemyAIController::StopChasing()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ChaseTimerHandle);
	}

	ChaseTimerHandle.Invalidate();

	StopMovement();

	ChaseTarget.Reset();
}

void AEnemyAIController::OnUnPossess()
{
	StopChasing();

	Super::OnUnPossess();
}

void AEnemyAIController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopChasing();

	Super::EndPlay(EndPlayReason);
}

