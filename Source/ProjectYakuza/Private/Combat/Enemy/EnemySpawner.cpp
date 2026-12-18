#include "Combat/Enemy/EnemySpawner.h"

#include "Character/EnemyCharacter.h"
#include "Components/SceneComponent.h"
#include "Engine/TargetPoint.h"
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
		|| SpawnPoints.IsEmpty()
		|| !FMath::IsFinite(SpawnInterval)
		|| SpawnInterval <= 0.0f
		|| MaxAliveEnemies <= 0)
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

	if (!HasAuthority() || !World || !EnemyClass || SpawnPoints.IsEmpty())
	{
		return;
	}

	RemoveInvalidEnemies();

	if (AliveEnemies.Num() >= MaxAliveEnemies)
	{
		return;
	}

	const int32 RandomStartIndex = FMath::RandRange(0, SpawnPoints.Num() - 1);

	FActorSpawnParameters SpawnParams;

	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::DontSpawnIfColliding;

	for (int32 Offset = 0; Offset < SpawnPoints.Num(); ++Offset)
	{
		const int32 Index = (RandomStartIndex + Offset) % SpawnPoints.Num();
		ATargetPoint* SpawnPoint = SpawnPoints[Index].Get();

		if (!IsValid(SpawnPoint))
		{
			continue;
		}

		AEnemyCharacter* Enemy =
			World->SpawnActor<AEnemyCharacter>(
				EnemyClass,
				SpawnPoint->GetActorLocation(),
				SpawnPoint->GetActorRotation(),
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

