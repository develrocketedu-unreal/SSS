#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Growth/XPOrb.h"
#include "Character/ProjectYakuzaCharacter.h"
#include "Character/EnemyCharacter.h"
#include "Growth/GrowthComponent.h"
#include "GameFramework/PlayerState.h"
#include "GameFramework/WorldSettings.h"
#include "Components/CapsuleComponent.h"
#include "Components/SphereComponent.h"
#include "EngineUtils.h"
#include <limits>

namespace XPOrbTest
{
    /**
     * 실제 게임 맵과 분리된 테스트용 월드를 생성한다.
     * 충돌 이벤트가 발생하도록 월드 초기화와 BeginPlay를 수행한다.
     */
    static UWorld* CreateTestWorld()
    {
        if (!GEngine)
        {
            return nullptr;
        }

        UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);

        if (!World)
        {
            return nullptr;
        }

        // 테스트 월드를 엔진에 등록한다.
        // 액터 생성 및 제거 시 월드 컨텍스트를 정상적으로 조회할 수 있게 한다.
        FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);

        WorldContext.SetCurrentWorld(World);

        // 테스트 월드에 존재하는 액터를 초기화한다.
        World->InitializeActorsForPlay(World->URL);

        // 실제 Overlap 이벤트를 처리할 수 있도록 플레이를 시작한다.
        World->GetWorldSettings()->NotifyBeginPlay();

        return World;
    }

    /**
     * 테스트 종료 시 월드와 월드 컨텍스트를 정리한다.
     * 테스트 간 상태가 공유되지 않도록 생성한 자원을 반환한다.
     */
    static void DestroyTestWorld(UWorld* World)
    {
        if (!World)
        {
            return;
        }

        // BeginPlay를 수행한 액터의 종료 처리를 진행한다.
        World->EndPlay(EEndPlayReason::Quit);

        // 테스트용 월드 컨텍스트를 엔진에서 제거한다.
        if (GEngine)
        {
            GEngine->DestroyWorldContext(World);
        }

        // 테스트 월드를 제거한다.
        World->DestroyWorld(false);
    }

    /**
     * 실제 성장 테스트 캐릭터를 이용해 플레이어를 생성한다.
     * 테스트용 PlayerState를 연결하여 플레이어 판정 조건을 구성한다.
     */
    static AProjectYakuzaCharacter* SpawnPlayer(UWorld* World,const FVector& Location)
    {
        if (!World)
        {
            return nullptr;
        }

        // 기존 성장 테스트 캐릭터의 Blueprint 클래스를 불러온다.
        // GrowthComponent 및 LevelTable 설정을 그대로 사용한다.
        UClass* PlayerClass = LoadClass<AProjectYakuzaCharacter>(nullptr,
    TEXT("/Game/Game/Gameplay/Growth/Tests/BP_GrowthCharacter.BP_GrowthCharacter_C"));

        if (!PlayerClass)
        {
            return nullptr;
        }

        FActorSpawnParameters SpawnParams;

        // 테스트 위치에서 다른 액터와 충돌하더라도 생성하도록 설정한다.
        SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

        AProjectYakuzaCharacter* Player = World->SpawnActor<AProjectYakuzaCharacter>(PlayerClass,Location,
                FRotator::ZeroRotator,SpawnParams);

        if (!IsValid(Player))
        {
            return nullptr;
        }

        // IsPlayerControlled()의 플레이어 판별 조건을 재현한다.
        APlayerState* PlayerState = World->SpawnActor<APlayerState>();

        if (!IsValid(PlayerState))
        {
            Player->Destroy();
            return nullptr;
        }

        Player->SetPlayerState(PlayerState);

        return Player;
    }

    /**
     * 실제 몬스터 Blueprint를 이용해 비플레이어 캐릭터를 생성한다.
     * 경험치 오브의 몬스터 획득 차단을 검증하는 데 사용한다.
     */
    static AEnemyCharacter* SpawnEnemy(UWorld* World, const FVector& Location)
    {
        if (!World)
        {
            return nullptr;
        }

        // 프로젝트에서 사용 중인 테스트 몬스터 클래스를 불러온다.
        UClass* EnemyClass = LoadClass<AEnemyCharacter>(nullptr,TEXT("/Game/Game/Enemies/BP_TestEnemy.BP_TestEnemy_C"));

        if (!EnemyClass)
        {
            return nullptr;
        }

        const FTransform SpawnTransform(FRotator::ZeroRotator, Location);

        // AI 초기화 전에 테스트에 필요한 설정을 적용한다.
        AEnemyCharacter* Enemy = World->SpawnActorDeferred<AEnemyCharacter>(EnemyClass,SpawnTransform,
                nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);

        if (!IsValid(Enemy))
        {
            return nullptr;
        }

        // 이번 테스트에서는 AI 이동과 행동이 필요하지 않다.
        Enemy->AutoPossessAI = EAutoPossessAI::Disabled;

        Enemy->FinishSpawning(SpawnTransform);

        return IsValid(Enemy) ? Enemy : nullptr;
    }

    /**
     * 테스트에 사용할 경험치 오브를 생성한다.
     *
     * 실제 게임과 동일한 생성 경로를 사용하여
     * 오브 생성 및 초기화 과정의 정상 동작을 검증한다.
     */
    static AXPOrb* SpawnOrb(UWorld* World,const FVector& Location,int32 XPAmount)
    {
        // 생성 이후에도 존재하는 오브를 테스트에서 검사하기 위한 참조
        AXPOrb* Orb = nullptr;

        // 실제 게임에서 사용하는 경험치 오브 생성 함수를 호출한다.
        const bool bSpawned = AXPOrb::TrySpawn(World,AXPOrb::StaticClass(),Location,XPAmount,&Orb);

        // 생성 또는 초기화에 실패하면 유효한 오브를 반환하지 않는다.
        if (!bSpawned)
        {
            return nullptr;
        }

        // 생성 직후 획득된 경우에는 nullptr이 반환될 수 있다.
        return Orb;
    }
    /**
     * 테스트 월드에 존재하는 유효한 경험치 오브의 개수를 반환한다.
     *
     * 잘못된 생성 요청이나 즉시 획득 이후
     * 불필요한 오브가 월드에 남아 있는지 검증하는 데 사용한다.
     */
    static int32 CountOrbs(UWorld* World)
    {
        if (!World)
        {
            return 0;
        }

        int32 Count = 0;

        // 현재 테스트 월드에 존재하는 경험치 오브만 순회한다.
        for (TActorIterator<AXPOrb> It(World); It; ++It)
        {
            // 이미 제거 처리된 오브는 개수에서 제외한다.
            if (IsValid(*It))
            {
                ++Count;
            }
        }

        return Count;
    }
}

/**
 * 경험치 오브의 기본 설정 및 초기화 동작을 검증한다.
 *
 * 실제 게임 맵이나 Blueprint 에셋을 변경하지 않고
 * 독립적인 테스트 World에서 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXPOrbInitializationTest, "ProjectYakuza.Growth.XPOrb.Initialization",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FXPOrbInitializationTest::RunTest(const FString& Parameters)
{
    // 실제 플레이 중인 월드와 분리된 테스트용 월드를 생성한다.
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);

    // 월드 생성에 실패하면 이후 검증을 진행할 수 없다.
    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    // 테스트 도중 반환되더라도 월드와 생성된 액터를 정리한다.
    ON_SCOPE_EXIT
    {
        World->DestroyWorld(false);
    };

    // BeginPlay 이전에 경험치량을 지정하기 위해 지연 생성한다.
    AXPOrb* Orb = World->SpawnActorDeferred<AXPOrb>(AXPOrb::StaticClass(), FTransform::Identity,
        nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn
    );

    if (!TestNotNull(TEXT("경험치 오브 생성"), Orb))
    {
        return false;
    }

    // 오브가 매 프레임 Tick을 사용하지 않는지 확인한다.
    TestFalse(TEXT("경험치 오브 Tick 비활성화"), Orb->PrimaryActorTick.bCanEverTick);

    // 유효한 경험치량으로 초기화할 수 있어야 한다.
    TestTrue(TEXT("경험치 50 초기화 성공"), Orb->Initialize(50));

    // 실제 내부 지급량에 값이 저장되었는지 검증한다.
    TestEqual(TEXT("초기화된 경험치량"), Orb->XPAmount, 50);

    // 경험치 0은 허용하지 않는다.
    TestFalse(TEXT("경험치 0 초기화 거부"), Orb->Initialize(0));

    // 잘못된 입력으로 기존 경험치량이 변경되면 안 된다.
    TestEqual(TEXT("0 입력 이후 기존 경험치 유지"), Orb->XPAmount, 50);

    // 음수 경험치는 허용하지 않는다.
    TestFalse(TEXT("음수 경험치 초기화 거부"), Orb->Initialize(-10));

    TestEqual(TEXT("음수 입력 이후 기존 경험치 유지"), Orb->XPAmount, 50);

    // 지연 생성된 액터의 생성 절차를 완료한다.
    Orb->FinishSpawning(FTransform::Identity);

    // 생성 완료 이후에도 초기화한 값이 유지되어야 한다.
    TestEqual(TEXT("생성 완료 이후 경험치 유지"), Orb->XPAmount, 50);

    // 테스트 결과 확인용 로그
    AddInfo(FString::Printf(TEXT("[XPOrb Initialization] XPAmount=%d | CanEverTick=%s"),
        Orb->XPAmount, Orb->PrimaryActorTick.bCanEverTick ? TEXT("True") : TEXT("False")));

    return true;
}

/**
 * 경험치 오브의 생명주기에 따른 초기화 제한을 검증한다.
 *
 * BeginPlay 이전에는 경험치량을 초기화할 수 있지만,
 * BeginPlay 이후에는 기존 지급량을 변경할 수 없어야 한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXPOrbLifecycleTest, "ProjectYakuza.Growth.XPOrb.Lifecycle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FXPOrbLifecycleTest::RunTest(const FString& Parameters)
{
    // 실제 게임 월드와 분리된 테스트 환경을 생성한다.
    UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    // 테스트 종료 시 월드와 생성된 액터를 정리한다.
    ON_SCOPE_EXIT
    {
        World->DestroyWorld(false);
    };

    // 액터가 정상적으로 초기화될 수 있도록
    // 테스트 월드의 플레이 준비 절차를 수행한다.
    World->InitializeActorsForPlay(World->URL);

    // BeginPlay 이전에 경험치량을 지정하기 위해 지연 생성한다.
    AXPOrb* Orb = World->SpawnActorDeferred<AXPOrb>(AXPOrb::StaticClass(),
        FTransform::Identity, nullptr, nullptr, ESpawnActorCollisionHandlingMethod::AlwaysSpawn);

    if (!TestNotNull(TEXT("경험치 오브 생성"), Orb))
    {
        return false;
    }

    // 지연 생성 상태에서는 아직 BeginPlay가 실행되지 않아야 한다.
    TestFalse(TEXT("초기화 이전 BeginPlay 미실행"), Orb->HasActorBegunPlay());

    // BeginPlay 이전에는 정상적으로 경험치량을 지정할 수 있어야 한다.
    TestTrue(TEXT("BeginPlay 이전 초기화 성공"), Orb->Initialize(50));

    TestEqual(TEXT("초기 경험치량 확인"), Orb->XPAmount, 50);

    // 지연 생성 절차를 완료한다.
    Orb->FinishSpawning(FTransform::Identity);

    // 테스트 월드는 실제 게임처럼 자동으로 시작되지 않으므로
    // 아직 BeginPlay가 실행되지 않았다면 직접 전달한다.
    if (!Orb->HasActorBegunPlay())
    {
        Orb->DispatchBeginPlay();
    }

    // 생명주기 검증의 전제 조건을 확인한다.
    if (!TestTrue(TEXT("경험치 오브 BeginPlay 실행"), Orb->HasActorBegunPlay()))
    {
        return false;
    }

    // BeginPlay 이후에는 유효한 양수라도 변경할 수 없어야 한다.
    TestFalse(TEXT("BeginPlay 이후 재초기화 거부"), Orb->Initialize(100));

    // 재초기화가 실패한 뒤 기존 경험치량이 유지되어야 한다.
    TestEqual(TEXT("재초기화 거부 이후 경험치 유지"), Orb->XPAmount, 50);

    // 테스트 결과 확인용 로그
    AddInfo(FString::Printf(TEXT("[XPOrb Lifecycle] BegunPlay=%s | XPAmount=%d"),
        Orb->HasActorBegunPlay() ? TEXT("True") : TEXT("False"), Orb->XPAmount));

    return true;
}

/**
 * 플레이어가 실제 오브 범위에 진입했을 때
 * 경험치가 지급되고 오브가 제거되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXPOrbCollectionTest,"ProjectYakuza.Growth.XPOrb.Collection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FXPOrbCollectionTest::RunTest(const FString& Parameters)
{
    UWorld* World = XPOrbTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    // 테스트 종료 시 해당 월드의 액터들과 자원을 정리한다.
    ON_SCOPE_EXIT
    {
        XPOrbTest::DestroyTestWorld(World);
    };

    // 플레이어와 오브의 초기 위치를 다르게 설정한다.
    const FVector PlayerLocation(0.f, 0.f, 100.f);
    const FVector OrbLocation(1000.f, 0.f, 100.f);

    constexpr int32 XPAmount = 50;

    AProjectYakuzaCharacter* Player = XPOrbTest::SpawnPlayer(World, PlayerLocation);

    if (!TestNotNull(TEXT("플레이어 생성"), Player))
    {
        return false;
    }

    // 몬스터 획득 차단 조건에 걸리지 않는 플레이어인지 확인한다.
    if (!TestTrue(TEXT("플레이어 조종 상태 확인"),Player->IsPlayerControlled()))
    {
        return false;
    }

    // 플레이어에 실제로 존재하는 성장 컴포넌트를 조회한다.
    UGrowthComponent* Growth = Player->FindComponentByClass<UGrowthComponent>();

    if (!TestNotNull(TEXT("성장 컴포넌트 조회"), Growth))
    {
        return false;
    }

    // 획득 전 경험치와 레벨을 기록한다.
    const int32 BeforeXP = Growth->GetXP();
    const int32 BeforeLevel = Growth->GetLevel();

    // 이번 테스트에서는 레벨업이 발생하지 않는 조건을 사용한다.
    if (!TestTrue(TEXT("레벨업 미발생 조건 확인"),BeforeXP + XPAmount < Growth->GetRequiredXP()))
    {
        return false;
    }

    AXPOrb* Orb = XPOrbTest::SpawnOrb(World, OrbLocation, XPAmount);

    if (!TestTrue(TEXT("경험치 오브 생성"), IsValid(Orb)))
    {
        return false;
    }

    // 획득 범위 밖에서는 경험치가 지급되지 않아야 한다.
    TestEqual(TEXT("접촉 전 경험치 유지"),Growth->GetXP(),BeforeXP);

    // 플레이어를 오브 위치로 이동시켜 실제 Overlap을 발생시킨다.
    Player->SetActorLocation(OrbLocation,false,nullptr,ETeleportType::TeleportPhysics);

    // 충돌 상태를 명시적으로 갱신한다.
    Player->GetCapsuleComponent()->UpdateOverlaps();

    // 오브에 설정된 경험치만큼 지급되어야 한다.
    TestEqual(TEXT("경험치 지급량 확인"),Growth->GetXP(),BeforeXP + XPAmount);

    // 이번 획득으로 레벨은 변경되지 않아야 한다.
    TestEqual(TEXT("획득 이후 기존 레벨 유지"),Growth->GetLevel(),BeforeLevel);

    // 획득 완료된 오브는 제거되어야 한다.
    TestFalse(TEXT("획득 완료 후 오브 제거"),IsValid(Orb));

    AddInfo(FString::Printf(TEXT("[XPOrb Collection] BeforeXP=%d | AfterXP=%d | OrbValid=%s"),BeforeXP,Growth->GetXP(),
        IsValid(Orb) ? TEXT("True") : TEXT("False")));

    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXPOrbDuplicateCollectionTest,"ProjectYakuza.Growth.XPOrb.DuplicateCollection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FXPOrbDuplicateCollectionTest::RunTest(const FString& Parameters)
{
    // 다른 테스트와 독립된 월드를 생성한다.
    UWorld* World = XPOrbTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    ON_SCOPE_EXIT
    {
        XPOrbTest::DestroyTestWorld(World);
    };

    const FVector PlayerLocation(0.f, 0.f, 100.f);
    const FVector OrbLocation(1000.f, 0.f, 100.f);

    constexpr int32 XPAmount = 50;

    // 실제 성장 컴포넌트를 가진 플레이어를 생성한다.
    AProjectYakuzaCharacter* Player = XPOrbTest::SpawnPlayer(World, PlayerLocation);

    if (!TestNotNull(TEXT("플레이어 생성"), Player))
    {
        return false;
    }

    if (!TestTrue(TEXT("플레이어 조종 상태 확인"),Player->IsPlayerControlled()))
    {
        return false;
    }

    UGrowthComponent* Growth = Player->FindComponentByClass<UGrowthComponent>();

    if (!TestNotNull(TEXT("성장 컴포넌트 조회"), Growth))
    {
        return false;
    }

    const int32 BeforeXP = Growth->GetXP();
    const int32 BeforeLevel = Growth->GetLevel();

    // 레벨업으로 인한 경험치 차감을 배제한다.
    if (!TestTrue(TEXT("레벨업 미발생 조건 확인"),
        BeforeXP + XPAmount < Growth->GetRequiredXP()))
    {
        return false;
    }

    AXPOrb* Orb = XPOrbTest::SpawnOrb(World, OrbLocation, XPAmount);

    if (!TestTrue(TEXT("경험치 오브 생성"), IsValid(Orb)))
    {
        return false;
    }

    // 이미 경험치 획득을 처리 중인 상황을 재현한다.
    Orb->bCollected = true;

    // 획득 처리 중인 오브에 플레이어를 접촉시킨다.
    Player->SetActorLocation(OrbLocation, false, nullptr, ETeleportType::TeleportPhysics);

    Player->GetCapsuleComponent()->UpdateOverlaps();

    // 중복 획득 요청으로 오브가 제거되면 안 된다.
    if (!TestTrue(TEXT("중복 접촉 시 오브 유지"), IsValid(Orb)))
    {
        return false;
    }

    // 충돌 자체가 발생하지 않아 테스트가 통과하는 상황을 방지한다.
    if (!TestTrue(TEXT("실제 오브 접촉 확인"),
        Orb->IsOverlappingActor(Player)))
    {
        return false;
    }

    // 획득 처리 중에는 경험치가 추가 지급되지 않아야 한다.
    TestEqual(TEXT("중복 경험치 지급 차단"),Growth->GetXP(), BeforeXP);

    TestEqual(TEXT("중복 접촉 시 레벨 유지"),Growth->GetLevel(), BeforeLevel);

    const int32 BlockedXP = Growth->GetXP();

    // 다시 BeginOverlap이 발생할 수 있도록 범위 밖으로 이동한다.
    Player->SetActorLocation(PlayerLocation, false, nullptr, ETeleportType::TeleportPhysics);

    Player->GetCapsuleComponent()->UpdateOverlaps();

    if (!TestFalse(TEXT("오브 획득 범위 이탈 확인"),Orb->IsOverlappingActor(Player)))
    {
        return false;
    }

    // 정상적으로 획득할 수 있는 상태로 복원한다.
    Orb->bCollected = false;

    // 동일한 오브에 다시 접촉한다.
    Player->SetActorLocation(OrbLocation, false, nullptr, ETeleportType::TeleportPhysics);

    Player->GetCapsuleComponent()->UpdateOverlaps();

    // 경험치는 정확히 한 번만 지급되어야 한다.
    TestEqual(TEXT("정상 접촉 시 경험치 1회 지급"),Growth->GetXP(), BeforeXP + XPAmount);

    TestEqual(TEXT("획득 후 레벨 유지"),Growth->GetLevel(), BeforeLevel);

    TestFalse(TEXT("정상 획득 후 오브 제거"), IsValid(Orb));

    AddInfo(FString::Printf(TEXT("[XPOrb DuplicateCollection] BeforeXP=%d | BlockedXP=%d | AfterXP=%d"),BeforeXP, BlockedXP, Growth->GetXP()));

    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FXPOrbNonPlayerTest,
    "ProjectYakuza.Growth.XPOrb.NonPlayer",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FXPOrbNonPlayerTest::RunTest(const FString& Parameters)
{
    // 몬스터와 플레이어의 접촉을 검증할 독립 월드를 생성한다.
    UWorld* World = XPOrbTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    ON_SCOPE_EXIT
    {
        XPOrbTest::DestroyTestWorld(World);
    };

    const FVector PlayerLocation(0.f, 0.f, 100.f);
    const FVector OrbLocation(1000.f, 0.f, 100.f);
    const FVector EnemyLocation(2000.f, 0.f, 100.f);

    constexpr int32 XPAmount = 50;

    // 플레이어와 몬스터를 서로 떨어진 위치에 생성한다.
    AProjectYakuzaCharacter* Player = XPOrbTest::SpawnPlayer(World, PlayerLocation);

    if (!TestNotNull(TEXT("플레이어 생성"), Player))
    {
        return false;
    }

    if (!TestTrue(TEXT("플레이어 조종 상태 확인"),Player->IsPlayerControlled()))
    {
        return false;
    }

    AEnemyCharacter* Enemy = XPOrbTest::SpawnEnemy(World, EnemyLocation);

    if (!TestNotNull(TEXT("몬스터 생성"), Enemy))
    {
        return false;
    }

    // 생성한 몬스터가 플레이어로 판정되지 않는지 확인한다.
    if (!TestFalse(TEXT("몬스터의 플레이어 판정 차단"),
        Enemy->IsPlayerControlled()))
    {
        return false;
    }

    UGrowthComponent* Growth = Player->FindComponentByClass<UGrowthComponent>();

    if (!TestNotNull(TEXT("성장 컴포넌트 조회"), Growth))
    {
        return false;
    }

    const int32 BeforeXP = Growth->GetXP();
    const int32 BeforeLevel = Growth->GetLevel();

    if (!TestTrue(TEXT("레벨업 미발생 조건 확인"),
        BeforeXP + XPAmount < Growth->GetRequiredXP()))
    {
        return false;
    }

    AXPOrb* Orb = XPOrbTest::SpawnOrb(World, OrbLocation, XPAmount);

    if (!TestTrue(TEXT("경험치 오브 생성"), IsValid(Orb)))
    {
        return false;
    }

    // 몬스터가 플레이어보다 먼저 경험치 오브에 접촉한다.
    Enemy->SetActorLocation(OrbLocation, false, nullptr, ETeleportType::TeleportPhysics);

    Enemy->GetCapsuleComponent()->UpdateOverlaps();

    // 몬스터가 접촉하더라도 오브가 사라지면 안 된다.
    if (!TestTrue(TEXT("몬스터 접촉 후 오브 유지"), IsValid(Orb)))
    {
        return false;
    }

    // 실제 충돌이 발생했는지 확인한다.
    // 충돌 설정이 잘못되어 테스트가 통과하는 상황을 방지한다.
    if (!TestTrue(TEXT("몬스터와 오브의 실제 접촉 확인"),Orb->IsOverlappingActor(Enemy)))
    {
        return false;
    }

    // 몬스터 접촉으로 플레이어 경험치가 증가하면 안 된다.
    TestEqual(TEXT("몬스터 접촉 시 경험치 유지"),Growth->GetXP(), BeforeXP);

    TestEqual(TEXT("몬스터 접촉 시 레벨 유지"),Growth->GetLevel(), BeforeLevel);

    const int32 AfterEnemyXP = Growth->GetXP();

    // 몬스터를 오브 범위 밖으로 이동시킨다.
    Enemy->SetActorLocation(EnemyLocation, false, nullptr, ETeleportType::TeleportPhysics);

    Enemy->GetCapsuleComponent()->UpdateOverlaps();

    // 몬스터가 접촉했던 오브를 플레이어가 획득한다.
    Player->SetActorLocation(OrbLocation, false, nullptr, ETeleportType::TeleportPhysics);

    Player->GetCapsuleComponent()->UpdateOverlaps();

    // 몬스터 접촉 이후에도 정상 획득이 가능해야 한다.
    TestEqual(TEXT("플레이어 경험치 정상 지급"),Growth->GetXP(), BeforeXP + XPAmount);

    TestEqual(TEXT("플레이어 레벨 유지"),Growth->GetLevel(), BeforeLevel);

    TestFalse(TEXT("플레이어 획득 후 오브 제거"), IsValid(Orb));

    AddInfo(FString::Printf(TEXT("[XPOrb NonPlayer] BeforeXP=%d | AfterEnemyXP=%d | AfterPlayerXP=%d"),BeforeXP, AfterEnemyXP, Growth->GetXP()));

    return true;
}

/**
 * 잘못된 경험치 오브 생성 요청을 차단하는지 검증한다.
 *
 * 생성 실패 시 출력 참조가 초기화되고
 * 테스트 월드에 불필요한 오브가 남지 않아야 한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXPOrbInvalidSpawnTest,"ProjectYakuza.Growth.XPOrb.InvalidSpawn",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FXPOrbInvalidSpawnTest::RunTest(const FString& Parameters)
{
    // 다른 테스트와 독립된 월드를 생성한다.
    UWorld* World = XPOrbTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    ON_SCOPE_EXIT
    {
        XPOrbTest::DestroyTestWorld(World);
    };

    const FVector OrbLocation(0.f, 0.f, 100.f);

    constexpr int32 XPAmount = 50;

    // 정상적인 생성 요청을 먼저 수행한다.
    // 이후 생성 실패 시 기존 출력 참조가 초기화되는지 확인한다.
    AXPOrb* InitialOrb = nullptr;

    const bool bInitialSpawned = AXPOrb::TrySpawn(World,AXPOrb::StaticClass(),OrbLocation,XPAmount,&InitialOrb);

    if (!TestTrue(TEXT("정상적인 오브 생성 성공"), bInitialSpawned))
    {
        return false;
    }

    if (!TestTrue(TEXT("생성된 오브 유효성 확인"), IsValid(InitialOrb)))
    {
        return false;
    }

    // 잘못된 생성 요청 이전의 오브 개수를 기록한다.
    const int32 BeforeCount = XPOrbTest::CountOrbs(World);

    TestEqual(TEXT("초기 오브 개수 확인"), BeforeCount, 1);

    // 기존 오브 참조가 생성 실패 이후에도 남아 있는지 검증한다.
    AXPOrb* OutOrb = InitialOrb;

    // 1. 유효하지 않은 월드 전달
    TestFalse(TEXT("유효하지 않은 월드 생성 차단"),AXPOrb::TrySpawn(nullptr,AXPOrb::StaticClass(),OrbLocation,XPAmount,&OutOrb));

    TestNull(TEXT("월드 오류 시 출력 참조 초기화"), OutOrb);

    // 2. 오브 클래스 미지정
    OutOrb = InitialOrb;

    TestFalse(TEXT("오브 클래스 미지정 시 생성 차단"),AXPOrb::TrySpawn(World,nullptr,OrbLocation,XPAmount,&OutOrb));

    TestNull(TEXT("클래스 오류 시 출력 참조 초기화"), OutOrb);

    // 3. 경험치가 0인 오브 생성 요청
    OutOrb = InitialOrb;

    TestFalse(TEXT("경험치 0 생성 차단"),AXPOrb::TrySpawn(World,AXPOrb::StaticClass(),OrbLocation,0,&OutOrb));

    TestNull(TEXT("경험치 0 요청 시 출력 참조 초기화"), OutOrb);

    // 4. 음수 경험치 오브 생성 요청
    OutOrb = InitialOrb;

    TestFalse(TEXT("음수 경험치 생성 차단"),AXPOrb::TrySpawn(World,AXPOrb::StaticClass(),OrbLocation,-10,&OutOrb));

    TestNull(TEXT("음수 경험치 요청 시 출력 참조 초기화"), OutOrb);

    // 5. 비정상적인 좌표를 가진 오브 생성 요청
    FVector InvalidLocation = OrbLocation;

    // 정상 좌표의 X값을 NaN으로 변경한다.
    InvalidLocation.X = std::numeric_limits<double>::quiet_NaN();

    OutOrb = InitialOrb;

    TestFalse(TEXT("비정상 좌표 생성 차단"),AXPOrb::TrySpawn(World,AXPOrb::StaticClass(),InvalidLocation,XPAmount,&OutOrb));

    TestNull(TEXT("비정상 좌표 요청 시 출력 참조 초기화"), OutOrb);

    // 잘못된 생성 요청으로 기존 오브가 제거되면 안 된다.
    TestTrue(TEXT("기존 오브 유지"), IsValid(InitialOrb));

    // 생성 실패 이후 불필요한 오브가 남아 있는지 확인한다.
    const int32 AfterCount = XPOrbTest::CountOrbs(World);

    TestEqual(TEXT("생성 실패 이후 오브 개수 유지"),AfterCount, BeforeCount);

    AddInfo(FString::Printf(TEXT("[XPOrb InvalidSpawn] InvalidRequests=5 | BeforeCount=%d | AfterCount=%d"),BeforeCount, AfterCount));

    return true;
}

/**
 * 경험치 오브가 플레이어의 획득 범위 안에 생성되는 상황을 검증한다.
 *
 * 별도의 이동이나 추가 충돌 이벤트가 없어도
 * 생성 시 설정한 경험치가 정확히 한 번 지급되어야 한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXPOrbImmediateCollectionTest,"ProjectYakuza.Growth.XPOrb.ImmediateCollection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FXPOrbImmediateCollectionTest::RunTest(const FString& Parameters)
{
    // 즉시 획득 상황을 검증하기 위한 독립 월드를 생성한다.
    UWorld* World = XPOrbTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    ON_SCOPE_EXIT
    {
        XPOrbTest::DestroyTestWorld(World);
    };

    const FVector PlayerLocation(0.f, 0.f, 100.f);

    // 오브의 기본 지급량과 다른 값을 사용하여
    // 생성 전에 지정한 경험치량이 적용되는지 검증한다.
    constexpr int32 XPAmount = 50;

    // 실제 성장 컴포넌트를 가진 플레이어를 먼저 생성한다.
    AProjectYakuzaCharacter* Player = XPOrbTest::SpawnPlayer(World, PlayerLocation);

    if (!TestNotNull(TEXT("플레이어 생성"), Player))
    {
        return false;
    }

    if (!TestTrue(TEXT("플레이어 조종 상태 확인"),Player->IsPlayerControlled()))
    {
        return false;
    }

    // 플레이어가 보유한 성장 컴포넌트를 조회한다.
    UGrowthComponent* Growth = Player->FindComponentByClass<UGrowthComponent>();

    if (!TestNotNull(TEXT("성장 컴포넌트 조회"), Growth))
    {
        return false;
    }

    // 오브 생성 이전의 성장 상태를 기록한다.
    const int32 BeforeXP = Growth->GetXP();
    const int32 BeforeLevel = Growth->GetLevel();

    // 레벨업에 따른 경험치 차감을 검증 범위에서 제외한다.
    if (!TestTrue(TEXT("레벨업 미발생 조건 확인"),BeforeXP + XPAmount < Growth->GetRequiredXP()))
    {
        return false;
    }

    // 테스트 시작 시 월드에 다른 경험치 오브가 없는지 확인한다.
    const int32 BeforeCount = XPOrbTest::CountOrbs(World);

    if (!TestEqual(TEXT("초기 오브 개수 확인"), BeforeCount, 0))
    {
        return false;
    }

    AXPOrb* Orb = nullptr;

    // 플레이어와 동일한 위치에 경험치 오브를 생성한다.
    // 별도의 이동이나 UpdateOverlaps 호출은 수행하지 않는다.
    const bool bSpawned = AXPOrb::TrySpawn(World,AXPOrb::StaticClass(),Player->GetActorLocation(),XPAmount,&Orb);

    // 생성 직후 획득되어 제거되더라도 생성은 성공해야 한다.
    TestTrue(TEXT("즉시 획득 상황에서 생성 성공"), bSpawned);

    // 지정한 경험치가 정확히 한 번 지급되어야 한다.
    TestEqual(TEXT("생성 직후 경험치 지급"),Growth->GetXP(), BeforeXP + XPAmount);

    // 이번 획득으로 레벨은 변경되지 않아야 한다.
    TestEqual(TEXT("즉시 획득 이후 레벨 유지"),Growth->GetLevel(), BeforeLevel);

    // 이미 획득되어 제거된 오브를 외부에 반환하면 안 된다.
    TestNull(TEXT("즉시 획득 이후 출력 참조 초기화"), Orb);

    // 획득이 완료된 오브가 월드에 남아 있지 않아야 한다.
    const int32 AfterCount = XPOrbTest::CountOrbs(World);

    TestEqual(TEXT("즉시 획득 이후 오브 제거"),AfterCount, BeforeCount);

    AddInfo(FString::Printf(TEXT("[XPOrb ImmediateCollection] Spawned=%s | BeforeXP=%d | AfterXP=%d | RemainingOrbs=%d"),
        bSpawned ? TEXT("True") : TEXT("False"),BeforeXP,Growth->GetXP(),AfterCount));

    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS