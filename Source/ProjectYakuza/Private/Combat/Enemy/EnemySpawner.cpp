#include "Combat/Enemy/EnemySpawner.h"

#include "Character/EnemyCharacter.h"
#include "Combat/Enemy/EnemyNavigation.h"
#include "Combat/Wave/CombatManager.h"
#include "Combat/Wave/StageWaveData.h"
#include "Combat/Enemy/MassEnemySubsystem.h"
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

bool FEnemyMovementSettings::IsValid() const
{
	const auto Positive = [](float Value) { return FMath::IsFinite(Value) && Value > 0.f; };
	const auto NonNegative = [](float Value) { return FMath::IsFinite(Value) && Value >= 0.f; };
	return Positive(PreferredStepLength) && MaxMovementSteps >= 1 && NonNegative(GroundClearance)
		&& NonNegative(FacingStopSpeed) && NonNegative(FacingStartSpeed) && FacingStartSpeed >= FacingStopSpeed
		&& Positive(TurnRate) && NonNegative(SurroundRadius) && Positive(SlotRefreshInterval)
		&& NonNegative(SlotSpacing) && MaxSlotCandidates >= 1
		&& NonNegative(AvoidanceLookAhead) && NonNegative(AvoidanceWeight)
		&& NonNegative(MinProgressRatio) && MinProgressRatio <= 1.f && Positive(StuckRetryInterval)
		&& NonNegative(CornerClearanceRatio) && Positive(EdgeInset) && Positive(ProjectionHalfHeight)
		&& Positive(StepSearchExtent) && Positive(CornerSearchExtent) && Positive(EdgeSearchExtent)
		&& MaxPathQueriesPerFrame >= 1 && NonNegative(DirectRefreshInterval)
		&& NonNegative(DetourRefreshInterval) && NonNegative(FailedPathRetryInterval)
		&& FMath::IsFinite(CellSize) && CellSize >= 1.f
		&& FMath::IsFinite(OccupiedCellScanRatio) && OccupiedCellScanRatio >= 1.f;
}

bool AEnemySpawner::HasValidLocationSettings() const
{
	return FMath::IsFinite(MinSpawnRadius) && FMath::IsFinite(MaxSpawnRadius)
		&& MinSpawnRadius >= 0.f && MaxSpawnRadius > MinSpawnRadius
		&& FMath::IsWithinInclusive(MaxSpawnAttempts, 1, 100)
		&& !NavProjectionExtent.ContainsNaN() && NavProjectionExtent.GetMin() > 0.0
		&& FMath::IsFinite(GroundTraceHalfHeight) && GroundTraceHalfHeight > 0.f
		&& FMath::IsFinite(MaxGroundHeightDifference) && MaxGroundHeightDifference >= 0.f
		&& MovementSettings.IsValid()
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

int32 AEnemySpawner::GetAliveEnemyCount() const
{
	const auto* Mass = GetWorld()->GetSubsystem<UMassEnemySubsystem>();
	// 두 생성 방식이 하나의 생존 상한을 공유하므로 보스와 일반 적을 모두 센다.
	int32 Count = Mass ? Mass->Count() : 0;

	for (const TWeakObjectPtr<AEnemyCharacter>& Enemy : AliveEnemies)
	{
		if (Enemy.IsValid() && !Enemy->IsDead())
		{
			++Count;
		}
	}

	return Count;
}

void AEnemySpawner::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	ActiveManager.Reset();
	if (auto* Mass = GetWorld()->GetSubsystem<UMassEnemySubsystem>())
	{
		Mass->Clear();
	}
	AliveEnemies.Reset();
	
	Super::EndPlay(EndPlayReason);
}

AEnemyCharacter* AEnemySpawner::TrySpawnEnemyOfClass(TSubclassOf<AEnemyCharacter> InEnemyClass,
    ACombatManager* Requester, const FEnemyStatScaling& Scaling, TOptional<EEnemyRank> RankOverride)
{
    FEnemySpawnEntry Entry;
    Entry.EnemyClass = InEnemyClass;
    return SpawnEntry(Entry, Requester, Scaling, RankOverride).Actor.Get();
}

FEnemyTarget AEnemySpawner::TrySpawnEnemy(const FEnemySpawnEntry& Entry, ACombatManager* Requester,
    const FEnemyStatScaling& Scaling)
{
    return SpawnEntry(Entry, Requester, Scaling, {});
}

FEnemyTarget AEnemySpawner::SpawnEntry(const FEnemySpawnEntry& Entry, ACombatManager* Requester,
    const FEnemyStatScaling& Scaling, TOptional<EEnemyRank> RankOverride)
{
    UWorld* World = GetWorld();
    if (!World || !HasAuthority() || !IsControlledBy(Requester) || !HasActorBegunPlay() || IsActorBeingDestroyed()
        || bSpawning || GetAliveEnemyCount() >= HardMaxAliveEnemies || !HasValidLocationSettings()
        || !Scaling.IsValid())
    {
        return {};
    }

    // 새 적의 BeginPlay에서 다시 스폰을 요청해도 중복 생성하지 않는다.
    TGuardValue<bool> SpawnGuard(bSpawning, true);
    APlayerController* PlayerController = UGameplayStatics::GetPlayerController(this, 0);

    if (!IsValid(PlayerController))
    {
        return {};
    }

    ACharacter* Player = Cast<ACharacter>(PlayerController->GetPawn());

    if (!IsValid(Player))
    {
        return {};
    }

    UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);

    if (!NavSystem)
    {
        return {};
    }

    auto* Mass = World->GetSubsystem<UMassEnemySubsystem>();
    float CapsuleHalfHeight, CapsuleRadius, FloorZ;
    FNavAgentProperties AgentProps;
    FMassEnemyDefinition Definition;
    if (Entry.bUseMass)
    {
        if (!Mass || !Entry.ResolveMassEnemy(Definition))
        {
            return {};
        }
        CapsuleHalfHeight = Definition.HalfHeight;
        CapsuleRadius = Definition.Radius;
        FloorZ = Definition.WalkableFloorZ;
    }
    else
    {
        const auto* CDO = Entry.EnemyClass.GetDefaultObject();
        if (!IsValid(CDO) || Entry.EnemyClass->HasAnyClassFlags(CLASS_Abstract)
            || !CDO->CanApplySpawnScaling(Scaling) || !CDO->GetCapsuleComponent() || !CDO->GetCharacterMovement())
        {
            return {};
        }
        CapsuleHalfHeight = CDO->GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
        CapsuleRadius = CDO->GetCapsuleComponent()->GetScaledCapsuleRadius();
        FloorZ = CDO->GetCharacterMovement()->GetWalkableFloorZ();
        AgentProps = CDO->GetCharacterMovement()->GetNavAgentPropertiesRef();
    }

    AgentProps.AgentRadius = CapsuleRadius;
    AgentProps.AgentHeight = CapsuleHalfHeight * 2.0f;

    const ANavigationData* NavData = NavSystem->GetNavDataForProps(AgentProps);

    if (!NavData)
    {
        return {};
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
        return {};
    }

    FActorSpawnParameters SpawnParams;
    SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;
    // SpawnActor 반환 전에 BeginPlay가 호출되므로 배율을 미리 전달한다.
    SpawnParams.CustomPreSpawnInitialization = [Scaling, RankOverride](AActor* Actor)
    {
        AEnemyCharacter* Enemy = CastChecked<AEnemyCharacter>(Actor);
        Enemy->SpawnScaling = Scaling;
        if (RankOverride.IsSet())
        {
            Enemy->EnemyRank = RankOverride.GetValue();
        }
    };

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

        // 경계 보정 이후의 위치로 거리, 바닥, 경로, 점유를 모두 검사한다.
        if (Entry.bUseMass && EnemyNavigation::IsBlockedStart(*NavData, CandidateNavLocation))
        {
            FNavLocation Inside;
            if (!EnemyNavigation::FindInset(*NavData, CandidateNavLocation, MovementSettings, Inside))
            {
                continue;
            }
            CandidateNavLocation = Inside;
        }

        // 2. NavMesh 보정 후 스폰 거리 재검사
        const double DistanceSquared = FVector::DistSquared2D(PlayerLocation, CandidateNavLocation.Location);

        if (DistanceSquared < FMath::Square(MinSpawnRadius) || DistanceSquared > FMath::Square(MaxSpawnRadius))
        {
            continue;
        }

        // 3. 실제 바닥 위치 검사
        const FVector GroundProbe(0, 0, GroundTraceHalfHeight);
        const FVector TraceStart = CandidateNavLocation.Location + GroundProbe;
        const FVector TraceEnd = CandidateNavLocation.Location - GroundProbe;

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

        if (GroundHit.ImpactNormal.Z < FloorZ)
        {
            continue;
        }

        if (FMath::Abs(GroundHit.ImpactPoint.Z - CandidateNavLocation.Location.Z) > MaxGroundHeightDifference)
        {
            continue;
        }

        const FVector SpawnLocation = GroundHit.ImpactPoint + FVector(0, 0, CapsuleHalfHeight + MovementSettings.GroundClearance);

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
        // 월드 충돌 검사에 잡히지 않는 Mass 캡슐도 Actor와 Mass 양쪽의 스폰 자리를 차지한다.
        if (Mass && Mass->Overlaps(SpawnLocation, CapsuleRadius, CapsuleHalfHeight))
        {
            continue;
        }
        if (Entry.bUseMass)
        {
            if (World->OverlapBlockingTestByChannel(SpawnLocation, FQuat::Identity, ECC_Pawn,
                FCollisionShape::MakeCapsule(CapsuleRadius, CapsuleHalfHeight)))
            {
                continue;
            }
            return Mass->Spawn(*this, Definition, Scaling, SpawnLocation, *NavData);
        }

        AEnemyCharacter* Enemy =
            World->SpawnActor<AEnemyCharacter>(
                Entry.EnemyClass,
                SpawnLocation,
                FRotator::ZeroRotator,
                SpawnParams);

        if (!IsValid(Enemy))
        {
            continue;
        }

        if (!IsValid(this) || !HasActorBegunPlay() || Enemy->IsDead())
        {
            return {};
        }

        AliveEnemies.Add(Enemy);
        UE_LOG(LogProjectYakuza, Verbose, TEXT("%s spawned %s, alive: %d"), *GetName(), *Enemy->GetName(), AliveEnemies.Num());
        return { Enemy, nullptr, {} };
    }
    return {};
}

int32 AEnemySpawner::RefreshAliveEnemyCount()
{
	AliveEnemies.RemoveAllSwap(
		[](const TWeakObjectPtr<AEnemyCharacter>& Enemy)
		{
			return !Enemy.IsValid() || Enemy->IsDead();
		}, EAllowShrinking::No);
	return GetAliveEnemyCount();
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

