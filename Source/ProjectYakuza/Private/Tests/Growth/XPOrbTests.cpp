#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Engine/World.h"
#include "Growth/XPOrb.h"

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

#endif // WITH_DEV_AUTOMATION_TESTS