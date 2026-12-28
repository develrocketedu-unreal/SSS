#include "Growth/XPDropSubsystem.h"

#include "Character/EnemyCharacter.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ProjectYakuza.h"

bool UXPDropSubsystem::DoesSupportWorldType(EWorldType::Type WorldType) const
{
	// 에디터 미리보기 및 에셋 편집용 월드에서는
	// 경험치 드롭 시스템을 생성하지 않는다.
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

void UXPDropSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	UWorld* World = GetWorld();

	if (!World)
	{
		return;
	}

	// 몬스터의 BeginPlay 이전에 사망 이벤트를 등록한다.
	// 생성 직후 사망하는 몬스터의 이벤트 누락을 방지한다.
	ActorPreSpawnHandle = World->AddOnActorPreSpawnInitialization(FOnActorSpawned::FDelegate::CreateUObject(this,&UXPDropSubsystem::HandleActorPreSpawn));
}

void UXPDropSubsystem::Deinitialize()
{
	if (UWorld* World = GetWorld())
	{
		// 월드가 종료된 이후 액터 생성 이벤트가
		// 현재 Subsystem으로 전달되지 않도록 해제한다.
		if (ActorPreSpawnHandle.IsValid())
		{
			World->RemoveOnActorPreSpawnInitialization(ActorPreSpawnHandle);
		}

		// 월드에 남아 있는 몬스터의 사망 이벤트를 해제한다.
		for (TActorIterator<AEnemyCharacter> It(World); It; ++It)
		{
			if (IsValid(*It))
			{
				It->OnEnemyDeath().RemoveAll(this);
			}
		}
	}

	ActorPreSpawnHandle.Reset();

	Super::Deinitialize();
}

void UXPDropSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);

	// 런타임에 생성되지 않고 레벨에 미리 배치된
	// 몬스터도 사망 이벤트 구독 대상에 포함한다.
	for (TActorIterator<AEnemyCharacter> It(&InWorld); It; ++It)
	{
		RegisterEnemy(*It);
	}
}

void UXPDropSubsystem::HandleActorPreSpawn(AActor* Actor)
{
	// 월드에서 생성되는 액터 중 몬스터만 처리한다.
	if (AEnemyCharacter* Enemy = Cast<AEnemyCharacter>(Actor))
	{
		RegisterEnemy(Enemy);
	}
}

void UXPDropSubsystem::RegisterEnemy(AEnemyCharacter* Enemy)
{
	// 유효하지 않은 몬스터는 등록하지 않는다.
	if (!IsValid(Enemy))
	{
		return;
	}

	// 동적 생성 이벤트와 초기 월드 순회에서
	// 동일한 몬스터가 중복 등록되는 것을 방지한다.
	if (Enemy->OnEnemyDeath().IsBoundToObject(this))
	{
		return;
	}

	// 기존 전투 시스템의 사망 확정 이벤트를 재사용한다.
	Enemy->OnEnemyDeath().AddUObject(this,&UXPDropSubsystem::HandleEnemyDeath);
}

void UXPDropSubsystem::HandleEnemyDeath(AEnemyCharacter* Enemy)
{
	// 유효한 몬스터의 서버 권한 사망 이벤트만 처리한다.
	if (!IsValid(Enemy) || !Enemy->HasAuthority())
	{
		return;
	}

#if WITH_DEV_AUTOMATION_TESTS

	// 자동화 테스트에서 실제 사망 이벤트 수신 횟수를 검증한다.
	++DeathEventCount;

#endif

	// 경험치 드롭 연동 전에 사망 이벤트 수신 여부를 검증한다.
	UE_LOG(LogProjectYakuza,Log,TEXT("[XPDrop] Enemy death received | Enemy=%s | Class=%s"),
		*Enemy->GetName(),*Enemy->GetClass()->GetName());
}