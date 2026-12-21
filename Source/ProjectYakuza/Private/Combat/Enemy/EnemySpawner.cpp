#include "Combat/Enemy/EnemySpawner.h"

#include "Character/EnemyCharacter.h"
#include "Components/SceneComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "NavigationSystem.h"
#include "NavigationData.h"
#include "NavigationSystemTypes.h"
#include "CollisionQueryParams.h"
#include "Engine/HitResult.h"
#include "Engine/World.h"
#include "ProjectYakuza.h"

AEnemySpawner::AEnemySpawner()
{
	PrimaryActorTick.bCanEverTick = false;

	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
}

void AEnemySpawner::StartSpawning()
{
	UWorld* World = GetWorld();

	if (!HasAuthority() || !World)
	{
		return;
	}

	if (World->GetTimerManager().IsTimerActive(SpawnTimerHandle))
	{
		return;
	}

	if (!EnemyClass
		|| EnemyClass->HasAnyClassFlags(CLASS_Abstract)
		|| !FMath::IsFinite(SpawnInterval)
		|| SpawnInterval <= 0.0f
		|| MaxAliveEnemies <= 0
		|| !FMath::IsFinite(MinSpawnRadius)
		|| !FMath::IsFinite(MaxSpawnRadius)
		|| MinSpawnRadius < 0.0f
		|| MaxSpawnRadius <= MinSpawnRadius
		|| MaxSpawnAttempts <= 0
		|| MaxSpawnAttempts > 100
		|| NavProjectionExtent.ContainsNaN()
		|| NavProjectionExtent.X <= 0.0
		|| NavProjectionExtent.Y <= 0.0
		|| NavProjectionExtent.Z <= 0.0
		|| !FMath::IsFinite(ScreenMargin)
		|| ScreenMargin < 0.0f)
	{
		UE_LOG(
			LogProjectYakuza,
			Warning,
			TEXT("EnemySpawner '%s' has invalid settings."),
			*GetName());

		return;
	}

	World->GetTimerManager().SetTimer(
		SpawnTimerHandle,
		this,
		&AEnemySpawner::TrySpawnEnemy,
		SpawnInterval,
		true);
}

void AEnemySpawner::StopSpawning()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SpawnTimerHandle);
	}

	SpawnTimerHandle.Invalidate();
}

int32 AEnemySpawner::GetAliveEnemyCount() const
{
	int32 Count = 0;

	for (const TWeakObjectPtr<AEnemyCharacter>& Enemy : AliveEnemies)
	{
		if (Enemy.IsValid() && !Enemy->IsDead())
		{
			++Count;
		}
	}

	return Count;
}

void AEnemySpawner::BeginPlay()
{
	Super::BeginPlay();
	
	if (bAutoStartSpawning)
	{
		StartSpawning();
	}
}

void AEnemySpawner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	StopSpawning();
	AliveEnemies.Reset();
	
	Super::EndPlay(EndPlayReason);
}

void AEnemySpawner::TrySpawnEnemy()
{
	UWorld* World = GetWorld();

    if (!HasAuthority() || !World || !EnemyClass)
    {
        return;
    }

    RemoveInvalidEnemies();

    if (AliveEnemies.Num() >= MaxAliveEnemies)
    {
        return;
    }

    APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);

    if (!IsValid(PlayerController))
    {
        return;
    }

    ACharacter* Player = Cast<ACharacter>(PlayerController->GetPawn());

    if (!IsValid(Player))
    {
        return;
    }

    UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);

    if (!NavSystem)
    {
        return;
    }

    const AEnemyCharacter* EnemyCDO = EnemyClass.GetDefaultObject();

    if (!IsValid(EnemyCDO))
    {
        return;
    }

    const UCapsuleComponent* EnemyCapsule = EnemyCDO->GetCapsuleComponent();
    const UCharacterMovementComponent* EnemyMovement = EnemyCDO->GetCharacterMovement();

    if (!EnemyCapsule || !EnemyMovement)
    {
        return;
    }

    const float CapsuleHalfHeight = EnemyCapsule->GetScaledCapsuleHalfHeight();
    const float CapsuleRadius = EnemyCapsule->GetScaledCapsuleRadius();

    FNavAgentProperties AgentProps = EnemyMovement->GetNavAgentPropertiesRef();

    AgentProps.AgentRadius = CapsuleRadius;
    AgentProps.AgentHeight = CapsuleHalfHeight * 2.0f;

    const ANavigationData* NavData = NavSystem->GetNavDataForProps(AgentProps);

    if (!NavData)
    {
        return;
    }

    const FVector PlayerLocation = Player->GetActorLocation();
    const FVector PlayerFeet =
        PlayerLocation - FVector(0.0f, 0.0f, Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight());

    // 플레이어 위치도 동일한 NavData에 투영한다.
    FNavLocation PlayerNavLocation;

    if (!NavSystem->ProjectPointToNavigation(
        PlayerFeet,
        PlayerNavLocation,
        NavProjectionExtent,
        NavData))
    {
        return;
    }

    FActorSpawnParameters SpawnParams;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;

    for (int32 Attempt = 0; Attempt < MaxSpawnAttempts; ++Attempt)
    {
        const float Angle = FMath::FRandRange(0.0f, 2.0f * PI);
        const float SpawnRadius = FMath::Sqrt(
            FMath::Lerp(
                FMath::Square(MinSpawnRadius),
                FMath::Square(MaxSpawnRadius),
                FMath::FRand()));

        const FVector Direction(
            FMath::Cos(Angle),
            FMath::Sin(Angle),
            0.0f);

        const FVector CandidateLocation = PlayerFeet + Direction * SpawnRadius;

        // 1. 랜덤 후보 좌표를 NavMesh에 투영
        FNavLocation CandidateNavLocation;

        if (!NavSystem->ProjectPointToNavigation(
            CandidateLocation,
            CandidateNavLocation,
            NavProjectionExtent,
            NavData))
        {
            continue;
        }

        // 2. NavMesh 보정 후 스폰 거리 재검사
        const double DistanceSquared = FVector::DistSquared2D(PlayerLocation, CandidateNavLocation.Location);

        if (DistanceSquared < FMath::Square(MinSpawnRadius) || DistanceSquared > FMath::Square(MaxSpawnRadius))
        {
            continue;
        }

        // 3. 실제 바닥 위치 검사
        const FVector TraceStart = CandidateNavLocation.Location + FVector(0.0f, 0.0f, 100.0f);
        const FVector TraceEnd = CandidateNavLocation.Location - FVector(0.0f, 0.0f, 100.0f);

        FCollisionObjectQueryParams ObjectQueryParams;
        ObjectQueryParams.AddObjectTypesToQuery(ECC_WorldStatic);

        FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(EnemySpawnGround), false);
        FHitResult GroundHit;

        if (!World->LineTraceSingleByObjectType(
            GroundHit,
            TraceStart,
            TraceEnd,
            ObjectQueryParams,
            QueryParams))
        {
            continue;
        }

        if (GroundHit.ImpactNormal.Z < EnemyMovement->GetWalkableFloorZ())
        {
            continue;
        }

        if (FMath::Abs(GroundHit.ImpactPoint.Z - CandidateNavLocation.Location.Z) > 50.0)
        {
            continue;
        }

        const FVector SpawnLocation = GroundHit.ImpactPoint + FVector(0.0f, 0.0f, CapsuleHalfHeight + 2.0f);

        // 4. 화면 외부 검사
        if (bSpawnOutsideScreen && !IsOutsidePlayerScreen(PlayerController, SpawnLocation))
        {
            continue;
        }

        // 5. 플레이어까지 완전한 경로가 존재하는지 확인
        FPathFindingQuery PathQuery(
            this,
            *NavData,
            CandidateNavLocation.Location,
            PlayerNavLocation.Location);

        PathQuery.SetAllowPartialPaths(false);

        if (!NavSystem->TestPathSync(PathQuery, EPathFindingMode::Regular))
        {
            continue;
        }

        // 6. 충돌하지 않는 경우에만 실제 스폰
        AEnemyCharacter* Enemy =
            World->SpawnActor<AEnemyCharacter>(
                EnemyClass,
                SpawnLocation,
                FRotator::ZeroRotator,
                SpawnParams);

        if (!IsValid(Enemy))
        {
            continue;
        }

        if (!Enemy->IsDead())
        {
            AliveEnemies.Add(Enemy);
        }

        UE_LOG(
            LogProjectYakuza,
            Log,
            TEXT("Enemy spawned. Alive: %d / %d"),
            AliveEnemies.Num(),
            MaxAliveEnemies);

        return;
    }
}

void AEnemySpawner::RemoveInvalidEnemies()
{
	AliveEnemies.RemoveAllSwap(
		[](const TWeakObjectPtr<AEnemyCharacter>& Enemy)
		{
			return !Enemy.IsValid() || Enemy->IsDead();
		});
}

bool AEnemySpawner::IsOutsidePlayerScreen(const APlayerController* PlayerController, const FVector& Location) const
{
	if (!IsValid(PlayerController))
	{
		return false;
	}

	int32 ViewportWidth = 0;
	int32 ViewportHeight = 0;

	PlayerController->GetViewportSize(ViewportWidth, ViewportHeight);

	if (ViewportWidth <= 0 || ViewportHeight <= 0)
	{
		return false;
	}

	FVector2D ScreenPosition;

	const bool bProjected =
		PlayerController->ProjectWorldLocationToScreen(Location, ScreenPosition, false);

	if (!bProjected)
	{
		return false;
	}

	return ScreenPosition.X < -ScreenMargin
		|| ScreenPosition.Y < -ScreenMargin
		|| ScreenPosition.X > ViewportWidth + ScreenMargin
		|| ScreenPosition.Y > ViewportHeight + ScreenMargin;
}

