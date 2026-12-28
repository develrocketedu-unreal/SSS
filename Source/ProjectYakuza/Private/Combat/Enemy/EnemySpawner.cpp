#include "Combat/Enemy/EnemySpawner.h"

#include "Character/EnemyCharacter.h"
#include "Combat/Wave/CombatManager.h"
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

bool AEnemySpawner::HasValidLocationSettings() const
{
	return FMath::IsFinite(MinSpawnRadius) && FMath::IsFinite(MaxSpawnRadius)
		&& MinSpawnRadius >= 0.f && MaxSpawnRadius > MinSpawnRadius
		&& FMath::IsWithinInclusive(MaxSpawnAttempts, 1, 100)
		&& !NavProjectionExtent.ContainsNaN() && NavProjectionExtent.GetMin() > 0.0
		&& FMath::IsFinite(ScreenMargin) && ScreenMargin >= 0.f;
}

bool AEnemySpawner::ClaimForManager(ACombatManager* Manager)
{
	if (!HasAuthority() || !IsValid(Manager) || Manager->GetWorld() != GetWorld()
		|| !Manager->HasAuthority() || !ActiveManager.IsExplicitlyNull() || bSpawning
		|| !HasValidLocationSettings() || RefreshAliveEnemyCount() != 0)
	{
		return false;
	}

	StopSpawning();
	// 제어권을 반납해도 독립 스폰 타이머는 자동으로 재개하지 않는다.
	ActiveManager = Manager;
	AliveEnemies.Reserve(HardMaxAliveEnemies);
	return true;
}

bool AEnemySpawner::IsControlledBy(const ACombatManager* Manager) const
{
	return IsValid(Manager) && ActiveManager.Get() == Manager;
}

void AEnemySpawner::ReleaseManager(ACombatManager* Manager)
{
	if (ActiveManager == Manager)
	{
		ActiveManager.Reset();
	}
}

void AEnemySpawner::StartSpawning()
{
	UWorld* World = GetWorld();
	if (!HasAuthority() || !World || !ActiveManager.IsExplicitlyNull()
		|| World->GetTimerManager().IsTimerActive(SpawnTimerHandle))
	{
		return;
	}

	if (!EnemyClass || EnemyClass->HasAnyClassFlags(CLASS_Abstract)
		|| !FMath::IsFinite(SpawnInterval) || SpawnInterval <= 0.0f
		|| MaxAliveEnemies < 1 || MaxAliveEnemies > HardMaxAliveEnemies || !HasValidLocationSettings())
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("EnemySpawner '%s' has invalid settings."), *GetName());
		return;
	}

	World->GetTimerManager().SetTimer(SpawnTimerHandle, this, &AEnemySpawner::TrySpawnEnemy, SpawnInterval, true);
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
	ActiveManager.Reset();
	AliveEnemies.Reset();
	
	Super::EndPlay(EndPlayReason);
}

void AEnemySpawner::TrySpawnEnemy()
{
	if (ActiveManager.IsExplicitlyNull() && RefreshAliveEnemyCount() < MaxAliveEnemies)
	{
		SpawnEnemyInternal(EnemyClass);
	}
}

AEnemyCharacter* AEnemySpawner::TrySpawnEnemyOfClass(TSubclassOf<AEnemyCharacter> InEnemyClass, ACombatManager* Requester)
{
	return IsControlledBy(Requester) ? SpawnEnemyInternal(InEnemyClass) : nullptr;
}

AEnemyCharacter* AEnemySpawner::SpawnEnemyInternal(TSubclassOf<AEnemyCharacter> InEnemyClass)
{
    UWorld* World = GetWorld();
    if (!World || !HasAuthority() || !HasActorBegunPlay() || IsActorBeingDestroyed()
        || bSpawning || AliveEnemies.Num() >= HardMaxAliveEnemies || !HasValidLocationSettings()
        || !IsValid(InEnemyClass.Get()) || InEnemyClass->HasAnyClassFlags(CLASS_Abstract))
    {
        return nullptr;
    }

    // 새 적의 BeginPlay에서 다시 스폰을 요청해도 중복 생성하지 않는다.
    TGuardValue<bool> SpawnGuard(bSpawning, true);
    APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);

    if (!IsValid(PlayerController))
    {
        return nullptr;
    }

    ACharacter* Player = Cast<ACharacter>(PlayerController->GetPawn());

    if (!IsValid(Player))
    {
        return nullptr;
    }

    UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);

    if (!NavSystem)
    {
        return nullptr;
    }

    const AEnemyCharacter* EnemyCDO = InEnemyClass.GetDefaultObject();

    if (!IsValid(EnemyCDO))
    {
        return nullptr;
    }

    const UCapsuleComponent* EnemyCapsule = EnemyCDO->GetCapsuleComponent();
    const UCharacterMovementComponent* EnemyMovement = EnemyCDO->GetCharacterMovement();

    if (!EnemyCapsule || !EnemyMovement)
    {
        return nullptr;
    }

    const float CapsuleHalfHeight = EnemyCapsule->GetScaledCapsuleHalfHeight();
    const float CapsuleRadius = EnemyCapsule->GetScaledCapsuleRadius();

    FNavAgentProperties AgentProps = EnemyMovement->GetNavAgentPropertiesRef();

    AgentProps.AgentRadius = CapsuleRadius;
    AgentProps.AgentHeight = CapsuleHalfHeight * 2.0f;

    const ANavigationData* NavData = NavSystem->GetNavDataForProps(AgentProps);

    if (!NavData)
    {
        return nullptr;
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
        return nullptr;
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
                InEnemyClass,
                SpawnLocation,
                FRotator::ZeroRotator,
                SpawnParams);

        if (!IsValid(Enemy))
        {
            continue;
        }

        if (!IsValid(this) || !HasActorBegunPlay() || Enemy->IsDead())
        {
            return nullptr;
        }

        AliveEnemies.Add(Enemy);
        UE_LOG(LogProjectYakuza, Verbose, TEXT("%s spawned %s, alive: %d"), *GetName(), *Enemy->GetName(), AliveEnemies.Num());
        return Enemy;
    }
    return nullptr;
}

int32 AEnemySpawner::RefreshAliveEnemyCount()
{
	AliveEnemies.RemoveAllSwap(
		[](const TWeakObjectPtr<AEnemyCharacter>& Enemy)
		{
			return !Enemy.IsValid() || Enemy->IsDead();
		}, EAllowShrinking::No);
	return AliveEnemies.Num();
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

