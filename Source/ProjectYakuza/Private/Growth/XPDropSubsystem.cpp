#include "Growth/XPDropSubsystem.h"

#include "Character/EnemyCharacter.h"
#include "Growth/GrowthTypes.h"
#include "Engine/DataTable.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Growth/XPOrb.h"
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

	// 월드 종료 시 기존 경험치 드롭 데이터를 정리한다.
	XPDropCache.Empty();

	XPOrbClass = nullptr;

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

bool UXPDropSubsystem::ConfigureDrops(UDataTable* InDropTable,TSubclassOf<AXPOrb> InOrbClass)
{
	// 유효하지 않은 오브 클래스는 등록하지 않는다.
	if (!IsValid(InOrbClass.Get()))
	{
		UE_LOG(LogProjectYakuza, Warning,TEXT("[XPDrop] Invalid XP orb class."));

		return false;
	}

	// 추상 클래스는 실제 액터로 생성할 수 없다.
	if (InOrbClass->HasAnyClassFlags(CLASS_Abstract))
	{
		UE_LOG(LogProjectYakuza, Warning,TEXT("[XPDrop] Abstract XP orb class."));

		return false;
	}

	// 기존 캐시 구축 함수를 재사용한다.
	// 구축 실패 시 기존 캐시와 오브 클래스를 유지한다.
	if (!BuildDropCache(InDropTable))
	{
		UE_LOG(LogProjectYakuza, Warning,TEXT("[XPDrop] Failed to build drop cache. Table=%s"),*GetNameSafe(InDropTable));

		return false;
	}

	// 모든 검증이 완료된 이후 오브 클래스를 적용한다.
	XPOrbClass = InOrbClass;

	UE_LOG(LogProjectYakuza, Log,TEXT("[XPDrop] Configured | Table=%s | Orb=%s | Entries=%d"),
		*GetNameSafe(InDropTable),*GetNameSafe(XPOrbClass.Get()),XPDropCache.Num());

	return true;
}

bool UXPDropSubsystem::BuildDropCache(const UDataTable* InDropTable)
{
    // 유효하지 않은 데이터테이블은 캐시 구축에 사용할 수 없다.
    if (!IsValid(InDropTable))
    {
        return false;
    }

    // 다른 종류의 데이터테이블이 잘못 전달되는 것을 방지한다.
    if (InDropTable->GetRowStruct() != FXPDropData::StaticStruct())
    {
        return false;
    }

    // 등록된 몬스터가 없는 데이터테이블은 허용하지 않는다.
    if (InDropTable->GetRowMap().IsEmpty())
    {
        return false;
    }

    // 모든 데이터의 검증이 완료되기 전까지 기존 캐시를 유지한다.
    TMap<FSoftObjectPath, int32> NewCache;

    // 등록된 행의 개수만큼 저장 공간을 미리 확보한다.
    NewCache.Reserve(InDropTable->GetRowMap().Num());

    bool bValid = true;

    // 데이터테이블의 각 행을 순회하며 경험치 데이터를 등록한다.
    InDropTable->ForeachRow<FXPDropData>(TEXT("UXPDropSubsystem::BuildDropCache"),
        [&NewCache, &bValid](const FName& RowName,const FXPDropData& Row)
        {
            // 이전 행에서 오류가 발생한 경우 추가 등록을 중단한다.
            if (!bValid)
            {
                return;
            }

            // 잘못된 몬스터 참조 또는 경험치량을 차단한다.
            if (Row.EnemyClass.IsNull() || Row.XPAmount <= 0)
            {
                UE_LOG(LogProjectYakuza,Warning,TEXT("[XPDrop] Invalid drop data. Row=%s"),*RowName.ToString());

                bValid = false;
                return;
            }

            // 실제 몬스터 클래스를 로드하지 않고 참조 경로를 가져온다.
            const FSoftObjectPath ClassPath = Row.EnemyClass.ToSoftObjectPath();

            // 동일한 몬스터가 여러 행에 등록되는 것을 방지한다.
            if (NewCache.Contains(ClassPath))
            {
                UE_LOG(LogProjectYakuza,Warning,TEXT("[XPDrop] Duplicate enemy class. Row=%s | Class=%s"),*RowName.ToString(),*ClassPath.ToString());

                bValid = false;
                return;
            }

            // 몬스터 클래스 경로와 경험치 지급량을 저장한다.
            NewCache.Add(ClassPath, Row.XPAmount);
        });

    // 데이터 검증에 실패하면 기존 정상 캐시를 유지한다.
    if (!bValid)
    {
        return false;
    }

    // 검증이 완료된 캐시의 저장 공간을 이전한다.
    XPDropCache = MoveTemp(NewCache);

    UE_LOG(LogProjectYakuza,Log,TEXT("[XPDrop] Drop cache built. Entries=%d"),XPDropCache.Num());

    return true;
}

bool UXPDropSubsystem::TryGetXPAmount(TSubclassOf<AEnemyCharacter> EnemyClass,int32& OutXPAmount) const
{
	// 조회 실패 시 이전 경험치량이 재사용되는 것을 방지한다.
	OutXPAmount = 0;

	// 유효하지 않은 몬스터 클래스는 조회할 수 없다.
	if (!IsValid(EnemyClass.Get()))
	{
		return false;
	}

	// 현재 몬스터의 클래스 경로를 캐시 조회 키로 사용한다.
	const FSoftObjectPath ClassPath(EnemyClass.Get());

	// 클래스 경로와 일치하는 경험치 지급량을 조회한다.
	const int32* FoundXPAmount = XPDropCache.Find(ClassPath);

	// 등록되지 않은 몬스터는 경험치를 지급하지 않는다.
	if (!FoundXPAmount)
	{
		return false;
	}

	// 조회된 경험치 지급량을 호출자에게 전달한다.
	OutXPAmount = *FoundXPAmount;

	return true;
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

	// 드롭 설정이 완료되지 않은 월드에서는 생성하지 않는다.
	if (!IsValid(XPOrbClass.Get()))
	{
		return;
	}

	int32 XPAmount = 0;

	// 데이터테이블에 등록된 몬스터만 경험치를 지급한다.
	if (!TryGetXPAmount(Enemy->GetClass(), XPAmount))
	{
		return;
	}

	// 몬스터가 제거되기 전에 사망 위치를 확보한다.
	const FVector DropLocation = Enemy->GetActorLocation();

	// 기존 경험치 오브 공통 생성 함수를 재사용한다.
	// 생성 직후 플레이어가 즉시 획득하는 경우도 성공으로 처리한다.
	if (!AXPOrb::TrySpawn(GetWorld(),XPOrbClass,DropLocation,XPAmount))
	{
		UE_LOG(LogProjectYakuza, Warning,TEXT("[XPDrop] Failed to spawn XP orb. Enemy=%s | XP=%d"),*GetNameSafe(Enemy),XPAmount);

		return;
	}

	// 대량 몬스터 사망 시 일반 로그 출력을 최소화한다.
	UE_LOG(LogProjectYakuza, Verbose,TEXT("[XPDrop] Spawned | Enemy=%s | XP=%d"),*GetNameSafe(Enemy),XPAmount);
}
