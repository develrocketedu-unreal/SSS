#include "Combat/Wave/CombatManager.h"

#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "AbilitySystem/ProjectGameplayTags.h"
#include "Character/EnemyCharacter.h"
#include "Combat/Enemy/MassEnemySubsystem.h"
#include "Combat/Wave/StageWaveData.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "ProjectYakuza.h"
#include "WaveSpawnBudget.h"

ACombatManager::ACombatManager()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.bTickEvenWhenPaused = false;
	// MassGameplay의 PostPhysics와 FrameEnd 사이에서 동기 생성한다.
	// PrePhysics 처리 중에는 엔티티 구성을 변경할 수 없다.
	PrimaryActorTick.TickGroup = TG_PostUpdateWork;
}

void ACombatManager::BeginPlay()
{
	Super::BeginPlay();
	if (bAutoStartCombat && State == ECombatRunState::Idle)
	{
		StartCombat();
	}
}

void ACombatManager::EndPlay(const EEndPlayReason::Type Reason)
{
	StopCombat();
	if (IsValid(EnemySpawner))
	{
		EnemySpawner->ReleaseManager(this);
	}
	Super::EndPlay(Reason);
}

FName ACombatManager::GetCurrentWaveName() const
{
	return IsValid(StageData) && StageData->Waves.IsValidIndex(WaveIndex)
		? StageData->Waves[WaveIndex].WaveName : NAME_None;
}

int32 ACombatManager::GetAliveEnemyCount() const
{
	return IsValid(EnemySpawner) ? EnemySpawner->GetAliveEnemyCount() : 0;
}

bool ACombatManager::IsActive() const
{
	return State == ECombatRunState::Waiting || State == ECombatRunState::Running || State == ECombatRunState::BossBattle;
}

ABaseCharacter* ACombatManager::GetEnemyAttackTarget() const
{
	if ((State != ECombatRunState::Running && State != ECombatRunState::BossBattle)
		|| IsActorBeingDestroyed() || !IsValid(StageData) || !IsValid(EnemySpawner)
		|| EnemySpawner->IsActorBeingDestroyed() || !EnemySpawner->IsControlledBy(this))
	{
		return nullptr;
	}
	return Player.Get();
}

void ACombatManager::SetState(ECombatRunState NewState)
{
	if (NewState == State)
	{
		return;
	}
	State = NewState;
	if (UMassEnemySubsystem* Mass = GetWorld()->GetSubsystem<UMassEnemySubsystem>())
	{
		Mass->UpdateAttackOwner(*this);
	}
	SetActorTickEnabled(IsActive());
	if (!IsActive())
	{
		ClearBossBindings();
		SpawnBudget = 0;
	}
	UE_LOG(LogProjectYakuza, Log, TEXT("%s combat %s at %.2fs"), *GetName(),
		*UEnum::GetValueAsString(State), Elapsed);
	OnCombatStateChanged.Broadcast(State);
}

void ACombatManager::Fail(const FString& Reason)
{
	FailureReason = Reason;
	UE_LOG(LogProjectYakuza, Warning, TEXT("%s combat failed: %s"), *GetName(), *Reason);
	SetState(ECombatRunState::Failed);
}

FString ACombatManager::ValidateSetup() const
{
	if (!IsValid(StageData) || !IsValid(EnemySpawner) || EnemySpawner->GetWorld() != GetWorld())
	{
		return TEXT("StageData or same-world EnemySpawner missing");
	}
	if (!FMath::IsFinite(SpawnUpdateInterval) || SpawnUpdateInterval <= 0.f || MaxSpawnAttemptsPerUpdate < 1
		|| !FMath::IsFinite(MaxSpawnBudget) || MaxSpawnBudget < 1.f
		|| !FMath::IsFinite(PlayerReadyTimeout) || PlayerReadyTimeout <= 0.f
		|| !FMath::IsFinite(BossSpawnRetryTimeout) || BossSpawnRetryTimeout <= 0.f)
	{
		return TEXT("Invalid update interval, attempts, budget or timeout");
	}
	// 한 스포너가 모든 적을 집계할 수 있도록 전투 시작 전에 배치를 검사한다.
	for (TActorIterator<ACombatManager> It(GetWorld()); It; ++It)
	{
		if (*It != this)
		{
			return TEXT("Multiple combat managers");
		}
	}
	for (TActorIterator<AEnemySpawner> It(GetWorld()); It; ++It)
	{
		if (*It != EnemySpawner.Get())
		{
			return TEXT("Multiple enemy spawners");
		}
	}
	if (TActorIterator<AEnemyCharacter> ExistingEnemy(GetWorld()); ExistingEnemy)
	{
		return TEXT("Wave maps require an empty battlefield");
	}
	return StageData->GetValidationError();
}

bool ACombatManager::StartCombat()
{
	if (!HasAuthority() || State != ECombatRunState::Idle || !GetWorld() || IsActorBeingDestroyed()
		|| (!HasActorBegunPlay() && !IsActorBeginningPlay()))
	{
		return false;
	}
	const FString Error = ValidateSetup();
	if (!Error.IsEmpty())
	{
		Fail(Error);
		return false;
	}
	if (!EnemySpawner->ClaimForManager(this))
	{
		Fail(TEXT("EnemySpawner occupied or invalid location settings"));
		return false;
	}
	for (const FWaveDefinition& Wave : StageData->Waves)
	{
		if (Wave.SpawnRate > FMath::Min(MaxSpawnBudget, float(MaxSpawnAttemptsPerUpdate)) / SpawnUpdateInterval)
		{
			UE_LOG(LogProjectYakuza, Warning, TEXT("Wave %s SpawnRate exceeds batch capacity"), *Wave.WaveName.ToString());
		}
	}
	SetState(ECombatRunState::Waiting);
	return IsActive();
}

void ACombatManager::StopCombat()
{
	if (IsActive())
	{
		SetState(ECombatRunState::Stopped);
	}
}

bool ACombatManager::CheckPlayer(float DeltaSeconds)
{
	// 처음에는 플레이어와 ASC 초기화를 기다리고, 전투 중에는 플레이어 교체도 유실로 처리한다.
	ABaseCharacter* Current = Cast<ABaseCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
	UAbilitySystemComponent* ASC = IsValid(Current) ? Current->GetAbilitySystemComponent() : nullptr;
	if (!IsValid(ASC) || !Current->HasActorBegunPlay() || !ASC->HasBeenInitialized()
		|| ASC->GetAvatarActor() != Current || !ASC->HasAttributeSetForAttribute(UBaseAttributeSet::GetHealthAttribute())
		|| (State != ECombatRunState::Waiting && Player.Get() != Current))
	{
		WaitTime += DeltaSeconds;
		if (State != ECombatRunState::Waiting || WaitTime >= PlayerReadyTimeout)
		{
			Fail(State == ECombatRunState::Waiting ? TEXT("Player readiness timeout") : TEXT("Player lost"));
		}
		return false;
	}
	if (ASC->HasMatchingGameplayTag(ProjectGameplayTags::State_Dead)
		|| ASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute()) <= 0.f)
	{
		Fail(TEXT("Player defeated"));
		return false;
	}
	Player = Current;
	return true;
}

void ACombatManager::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!IsActive())
	{
		return;
	}
	if (!IsValid(StageData) || !IsValid(EnemySpawner) || !EnemySpawner->IsControlledBy(this))
	{
		Fail(TEXT("Combat dependency lost"));
		return;
	}
	// 동시에 사망했다면 최종 보스 처치보다 플레이어 패배를 먼저 판정한다.
	if (!CheckPlayer(DeltaSeconds))
	{
		return;
	}
	if (State == ECombatRunState::Waiting)
	{
		WaveIndex = 0;
		SetState(ECombatRunState::Running);
		if (IsActive())
		{
			OnWaveChanged.Broadcast(1, GetCurrentWaveName());
		}
		return;
	}

	Elapsed += DeltaSeconds;
	UpdateAccumulator += DeltaSeconds;
	if (UpdateAccumulator < SpawnUpdateInterval && !(State == ECombatRunState::Running && Elapsed >= StageData->StageDuration))
	{
		return;
	}
	const double UpdateDelta = UpdateAccumulator;
	UpdateAccumulator = 0;
	UpdateSpawns(UpdateDelta);
}

void ACombatManager::UpdateSpawns(double UpdateDelta)
{
	for (const TWeakObjectPtr<AEnemyCharacter>& Boss : ActiveBosses)
	{
		if (!Boss.IsValid() || Boss->IsDead())
		{
			Fail(TEXT("Boss lost without confirmed death"));
			return;
		}
	}
	if (bFinalBossKilled)
	{
		SetState(ECombatRunState::Completed);
		return;
	}

	// 한 번에 여러 구간을 지나면 현재 시간에 해당하는 웨이브만 적용한다.
	const int32 PreviousWave = WaveIndex;
	while (StageData->Waves.IsValidIndex(WaveIndex + 1) && StageData->Waves[WaveIndex + 1].StartTime <= Elapsed)
	{
		++WaveIndex;
	}
	if (PreviousWave != WaveIndex)
	{
		SpawnBudget = 0;
		OnWaveChanged.Broadcast(GetCurrentWaveNumber(), GetCurrentWaveName());
		if (!IsActive() || !IsValid(EnemySpawner))
		{
			return;
		}
	}

	const TArray<FBossSpawnEvent>& Events = StageData->BossEvents;
	if (Elapsed >= StageData->StageDuration && State == ECombatRunState::Running)
	{
		SpawnBudget = 0;
		if (Events.IsEmpty() || !Events.Last().bIsFinalBoss)
		{
			if (NextBoss < Events.Num())
			{
				Fail(TEXT("Required boss missing at stage end"));
			}
			else
			{
				SetState(ECombatRunState::Completed);
			}
			return;
		}
		SetState(ECombatRunState::BossBattle);
	}
	if (!IsActive() || !IsValid(EnemySpawner))
	{
		return;
	}

	int32 Total = EnemySpawner->RefreshAliveEnemyCount();
	// 보스부터 시도하고 실패한 이벤트는 다음 갱신에서 다시 처리한다.
	int32 Attempts = MaxSpawnAttemptsPerUpdate;
	while (Attempts > 0 && Events.IsValidIndex(NextBoss) && Events[NextBoss].SpawnTime <= Elapsed)
	{
		if (BossRetryStart >= 0 && Elapsed - BossRetryStart >= BossSpawnRetryTimeout)
		{
			Fail(FString::Printf(TEXT("BossEvents[%d] spawn timeout"), NextBoss));
			return;
		}
		const FBossSpawnEvent& Event = Events[NextBoss];
		--Attempts;
		AEnemyCharacter* Boss = EnemySpawner->TrySpawnEnemyOfClass(
			Event.BossClass, this, FEnemyStatScaling{}, Event.GetSpawnRank());
		if (!IsActive() || !IsValid(EnemySpawner))
		{
			return;
		}
		if (!IsValid(Boss))
		{
			if (BossRetryStart < 0)
			{
				BossRetryStart = Elapsed;
			}
			break;
		}
		BossRetryStart = -1;
		++NextBoss;
		++Total;
		ActiveBosses.Add(Boss);
		Boss->OnEnemyDeath().AddUObject(this, &ACombatManager::HandleBossDeath);
		if (Event.bIsFinalBoss)
		{
			FinalBoss = Boss;
		}
	}

	if (State != ECombatRunState::Running)
	{
		return;
	}
	const FWaveDefinition& Wave = StageData->Waves[WaveIndex];
	const int32 Cap = WaveSpawn::NormalCap(Wave, Events.Num());
	int32 Normal = Total - ActiveBosses.Num();
	// 상한이 줄어도 기존 적은 유지하고, 빈자리가 생길 때까지 예산을 쌓지 않는다.
	if (Normal >= Cap || Wave.SpawnRate <= 0.f)
	{
		SpawnBudget = 0;
		return;
	}
	SpawnBudget = WaveSpawn::Accumulate(Wave, SpawnBudget, MaxSpawnBudget, Elapsed, UpdateDelta);
	// 같은 갱신에서 생성하는 적은 동일한 배율을 공유한다.
	const FEnemyStatScaling Scaling = StageData->GetSpawnScaling(WaveIndex, Elapsed);
	while (Attempts > 0 && SpawnBudget >= 1 && Normal < Cap && Total < AEnemySpawner::HardMaxAliveEnemies)
	{
		--Attempts;
		// 일반 적의 생성 방식은 선택된 항목이 정한다. 보스의 Actor 사망 추적과는 분리한다.
		const int32 Entry = Wave.SelectEntry(FMath::FRand());
		if (!Wave.EnemyEntries.IsValidIndex(Entry)
			|| !EnemySpawner->TrySpawnEnemy(Wave.EnemyEntries[Entry], this, Scaling).IsSet()
			|| !IsActive() || !IsValid(EnemySpawner))
		{
			break;
		}
		// 실제로 생성된 적만큼만 예산을 차감한다.
		--SpawnBudget;
		++Normal;
		++Total;
	}
	if (Normal >= Cap)
	{
		SpawnBudget = 0;
	}
}

void ACombatManager::HandleBossDeath(AEnemyCharacter* Boss)
{
	Boss->OnEnemyDeath().RemoveAll(this);
	ActiveBosses.RemoveSingleSwap(Boss);
	if (FinalBoss.Get() == Boss)
	{
		// 사망 콜백에서는 기록만 하고 다음 갱신에서 승리를 확정한다.
		bFinalBossKilled = true;
	}
}

void ACombatManager::ClearBossBindings()
{
	for (const TWeakObjectPtr<AEnemyCharacter>& Boss : ActiveBosses)
	{
		if (Boss.IsValid())
		{
			Boss->OnEnemyDeath().RemoveAll(this);
		}
	}
	ActiveBosses.Reset();
	FinalBoss.Reset();
}
