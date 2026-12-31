#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#include "Tests/Growth/Shared/GrowthTestHelpers.h"
#include "Growth/XPDropSubsystem.h"
#include "Growth/GrowthTypes.h"
#include "Growth/XPOrb.h"

#include "Character/EnemyCharacter.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"

#include "EngineUtils.h"
#include "Engine/DataTable.h"

namespace XPDropTest
{
    /**
     * 실제 프로젝트의 밸런스 데이터에 영향을 주지 않는
     * 테스트 전용 경험치 드롭 데이터테이블을 생성한다.
     */
    static UDataTable* CreateDropTable()
    {
        UDataTable* Table = NewObject<UDataTable>();

        Table->RowStruct = FXPDropData::StaticStruct();

        return Table;
    }

    /**
     * 테스트 목적에 맞는 몬스터 클래스와 경험치량을 등록한다.
     *
     * 잘못된 입력에 대한 검증도 수행해야 하므로
     * 여기에서는 지급량의 유효성을 검사하지 않는다.
     */
    static void AddDropRow(UDataTable* Table,FName RowName,UClass* EnemyClass,int32 XPAmount)
    {
        FXPDropData Row;

        Row.EnemyClass = EnemyClass;
        Row.XPAmount = XPAmount;

        Table->AddRow(RowName, Row);
    }

    /**
     * 프로젝트에서 실제 사용하는 몬스터별 경험치 드롭
     * 데이터테이블을 불러온다.
     */
    static UDataTable* LoadDropTable()
    {
        return LoadObject<UDataTable>(nullptr,TEXT("/Game/Game/Gameplay/Growth/Data/DT_XPDrop.DT_XPDrop"));
    }

    /**
     * 프로젝트에서 실제 사용하는 경험치 오브
     * Blueprint 클래스를 불러온다.
     */
    static UClass* LoadOrbClass()
    {
        return LoadClass<AXPOrb>(nullptr,TEXT("/Game/Game/Gameplay/Growth/Pickups/BP_XPOrb.BP_XPOrb_C"));
    }
}

/**
 * 몬스터의 GAS 체력이 0에 도달했을 때
 * 경험치 드롭 시스템이 사망 이벤트를 수신하는지 검증한다.
 *
 * 실제 몬스터 생성 및 사망 처리 경로를 사용한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXPDropDeathEventTest,"ProjectYakuza.Growth.XPDrop.DeathEvent",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FXPDropDeathEventTest::RunTest(const FString& Parameters)
{
    // 다른 테스트와 분리된 독립 월드를 생성한다.
    UWorld* World = GrowthTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    ON_SCOPE_EXIT
    {
        GrowthTest::DestroyTestWorld(World);
    };

    // 월드 초기화 과정에서 경험치 드롭 시스템이
    // 자동으로 생성되었는지 확인한다.
    UXPDropSubsystem* XPDrop = World->GetSubsystem<UXPDropSubsystem>();

    if (!TestNotNull(TEXT("경험치 드롭 시스템 생성"), XPDrop))
    {
        return false;
    }

    const FVector EnemyLocation(0.f, 0.f, 100.f);

    // 실제 프로젝트에서 사용하는 테스트 몬스터를 생성한다.
    AEnemyCharacter* Enemy = GrowthTest::SpawnEnemy(World, EnemyLocation);

    if (!TestTrue(TEXT("테스트 몬스터 생성"), IsValid(Enemy)))
    {
        return false;
    }

    // 서버 권한에서 사망 이벤트가 발생하는 조건을 확인한다.
    if (!TestTrue(TEXT("몬스터 서버 권한 확인"),Enemy->HasAuthority()))
    {
        return false;
    }

    // 몬스터 생성 과정에서 드롭 시스템이 사망 이벤트를
    // 자동으로 구독했는지 확인한다.
    if (!TestTrue(TEXT("몬스터 사망 이벤트 자동 등록"),Enemy->OnEnemyDeath().IsBoundToObject(XPDrop)))
    {
        return false;
    }

    // 몬스터가 보유한 기존 GAS 컴포넌트를 조회한다.
    UAbilitySystemComponent* ASC = Enemy->GetAbilitySystemComponent();

    if (!TestTrue(TEXT("몬스터 ASC 조회"), IsValid(ASC)))
    {
        return false;
    }

    // 팀원이 구현한 기존 체력 Attribute를 사용한다.
    const FGameplayAttribute HealthAttribute = UBaseAttributeSet::GetHealthAttribute();

    // 사망 처리 이전의 체력을 기록한다.
    const float BeforeHealth = ASC->GetNumericAttribute(HealthAttribute);

    // 처음부터 사망한 몬스터로 테스트가 진행되는 것을 방지한다.
    if (!TestTrue(TEXT("몬스터 초기 체력 확인"),BeforeHealth > 0.f))
    {
        return false;
    }

    if (!TestFalse(TEXT("몬스터 초기 생존 상태 확인"),Enemy->IsDead()))
    {
        return false;
    }

    // 사망 이후에도 테스트 로그에서 몬스터를 식별할 수 있도록 기록한다.
    const FString EnemyName = Enemy->GetName();

    // 사망 처리 이전의 이벤트 수신 횟수를 기록한다.
    const int32 BeforeDeathCount = XPDrop->DeathEventCount;

    // 몬스터 생성만으로 사망 이벤트가 발생하면 안 된다.
    TestEqual(TEXT("사망 이전 이벤트 수신 횟수"),BeforeDeathCount, 0);

    // GAS 체력을 0으로 변경하여 실제 사망 처리 경로를 실행한다.
    // HandleDeath나 사망 이벤트를 테스트에서 직접 호출하지 않는다.
    ASC->SetNumericAttributeBase(HealthAttribute, 0.f);

    // 몬스터 사망 이벤트가 정확히 한 번 전달되어야 한다.
    TestEqual(TEXT("몬스터 사망 이벤트 1회 수신"),XPDrop->DeathEventCount,BeforeDeathCount + 1);

    // 몬스터가 즉시 제거되지 않은 경우
    // 기존 사망 판정까지 정상적으로 적용되었는지 확인한다.
    if (IsValid(Enemy))
    {
        TestTrue(TEXT("체력 소진 이후 사망 상태 확인"),Enemy->IsDead());

        // 사망 처리 이후 체력이 0 이하인지 확인한다.
        if (IsValid(ASC))
        {
            TestTrue(TEXT("몬스터 체력 소진 확인"),ASC->GetNumericAttribute(HealthAttribute) <= 0.f);
        }
    }

    // 실제 사망 이벤트 수신 결과를 테스트 로그에 기록한다.
    AddInfo(FString::Printf(TEXT("[XPDrop DeathEvent] Enemy=%s | BeforeHealth=%.2f | BeforeCount=%d | AfterCount=%d"),
        *EnemyName,BeforeHealth,BeforeDeathCount,XPDrop->DeathEventCount));

    return true;
}

/**
 * 살아 있는 몬스터가 단순 제거되는 경우를 검증한다.
 *
 * 웨이브 정리 및 게임 종료 등의 이유로 제거된 몬스터는
 * 정상적인 처치로 판정되어서는 안 된다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXPDropDestroyWithoutDeathTest,"ProjectYakuza.Growth.XPDrop.DestroyWithoutDeath",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FXPDropDestroyWithoutDeathTest::RunTest(const FString& Parameters)
{
    // 독립적인 테스트 월드를 생성한다.
    UWorld* World = GrowthTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    ON_SCOPE_EXIT
    {
        GrowthTest::DestroyTestWorld(World);
    };

    // 현재 월드의 경험치 드롭 시스템을 조회한다.
    UXPDropSubsystem* XPDrop = World->GetSubsystem<UXPDropSubsystem>();

    if (!TestNotNull(TEXT("경험치 드롭 시스템 조회"), XPDrop))
    {
        return false;
    }

    const FVector EnemyLocation(0.f, 0.f, 100.f);

    // 실제 프로젝트의 테스트 몬스터를 생성한다.
    AEnemyCharacter* Enemy = GrowthTest::SpawnEnemy(World, EnemyLocation);

    if (!TestTrue(TEXT("테스트 몬스터 생성"), IsValid(Enemy)))
    {
        return false;
    }

    // 이벤트가 등록되지 않은 상태에서 테스트가
    // 잘못 통과하는 것을 방지한다.
    if (!TestTrue(TEXT("몬스터 사망 이벤트 등록 확인"),Enemy->OnEnemyDeath().IsBoundToObject(XPDrop)))
    {
        return false;
    }

    // 서버 권한에서 실행되는지 확인한다.
    if (!TestTrue(TEXT("몬스터 서버 권한 확인"),Enemy->HasAuthority()))
    {
        return false;
    }

    // 정상적으로 살아 있는 몬스터만 제거 대상으로 사용한다.
    if (!TestFalse(TEXT("제거 이전 몬스터 생존 확인"),Enemy->IsDead()))
    {
        return false;
    }

    // 단순 제거 이전의 사망 이벤트 수신 횟수를 기록한다.
    const int32 BeforeDeathCount = XPDrop->DeathEventCount;

    TestEqual(TEXT("초기 사망 이벤트 수신 횟수"),BeforeDeathCount, 0);

    // 제거 이후에도 로그를 출력할 수 있도록 이름을 저장한다.
    const FString EnemyName = Enemy->GetName();

    // GAS 체력을 변경하지 않고 액터를 직접 제거한다.
    // 웨이브 정리 및 강제 제거 상황을 재현한다.
    const bool bDestroyed = Enemy->Destroy();

    TestTrue(TEXT("몬스터 강제 제거 성공"), bDestroyed);

    // 실제로 몬스터가 제거 처리되었는지 확인한다.
    TestFalse(TEXT("강제 제거 이후 몬스터 유효성"),IsValid(Enemy));

    // 단순 제거는 몬스터 처치로 판정되면 안 된다.
    TestEqual(TEXT("단순 제거 시 사망 이벤트 미발생"),XPDrop->DeathEventCount,BeforeDeathCount);

    // 강제 제거 전후의 이벤트 수신 횟수를 기록한다.
    AddInfo(FString::Printf(TEXT("[XPDrop DestroyWithoutDeath] Enemy=%s | Destroyed=%s | BeforeCount=%d | AfterCount=%d"),
        *EnemyName,bDestroyed ? TEXT("True") : TEXT("False"),BeforeDeathCount,XPDrop->DeathEventCount));

    return true;
}

/**
 * 동일한 몬스터에 사망 조건이 반복해서 발생하는 경우를 검증한다.
 *
 * 최초 사망 이후 추가적인 체력 소진이 발생하더라도
 * 경험치 드롭 시스템은 사망 이벤트를 한 번만 수신해야 한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXPDropDuplicateDeathTest,"ProjectYakuza.Growth.XPDrop.DuplicateDeath",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FXPDropDuplicateDeathTest::RunTest(const FString& Parameters)
{
    // 중복 사망 조건을 검증할 독립 월드를 생성한다.
    UWorld* World = GrowthTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    ON_SCOPE_EXIT
    {
        GrowthTest::DestroyTestWorld(World);
    };

    // 현재 월드의 경험치 드롭 시스템을 조회한다.
    UXPDropSubsystem* XPDrop = World->GetSubsystem<UXPDropSubsystem>();

    if (!TestNotNull(TEXT("경험치 드롭 시스템 조회"), XPDrop))
    {
        return false;
    }

    const FVector EnemyLocation(0.f, 0.f, 100.f);

    // 중복 사망 조건을 적용할 몬스터를 생성한다.
    AEnemyCharacter* Enemy = GrowthTest::SpawnEnemy(World, EnemyLocation);

    if (!TestTrue(TEXT("테스트 몬스터 생성"), IsValid(Enemy)))
    {
        return false;
    }

    // 실제 서버 권한에서 사망 이벤트가 발생하는지 확인한다.
    if (!TestTrue(TEXT("몬스터 서버 권한 확인"),Enemy->HasAuthority()))
    {
        return false;
    }

    // 경험치 드롭 시스템의 자동 이벤트 등록 여부를 확인한다.
    if (!TestTrue(TEXT("몬스터 사망 이벤트 등록 확인"),Enemy->OnEnemyDeath().IsBoundToObject(XPDrop)))
    {
        return false;
    }

    // 몬스터의 기존 GAS 컴포넌트를 조회한다.
    UAbilitySystemComponent* ASC = Enemy->GetAbilitySystemComponent();

    if (!TestTrue(TEXT("몬스터 ASC 조회"), IsValid(ASC)))
    {
        return false;
    }

    const FGameplayAttribute HealthAttribute = UBaseAttributeSet::GetHealthAttribute();

    const float BeforeHealth = ASC->GetNumericAttribute(HealthAttribute);

    // 최초 생성 시 정상적인 생존 상태인지 확인한다.
    if (!TestTrue(TEXT("몬스터 초기 체력 확인"),BeforeHealth > 0.f))
    {
        return false;
    }

    if (!TestFalse(TEXT("몬스터 초기 생존 확인"),Enemy->IsDead()))
    {
        return false;
    }

    const FString EnemyName = Enemy->GetName();

    // 최초 사망 이전의 이벤트 수신 횟수를 기록한다.
    const int32 BeforeDeathCount = XPDrop->DeathEventCount;

    TestEqual(TEXT("초기 사망 이벤트 수신 횟수"),BeforeDeathCount, 0);

    // 첫 번째 사망 조건을 발생시킨다.
    ASC->SetNumericAttributeBase(HealthAttribute, 0.f);

    const int32 FirstDeathCount = XPDrop->DeathEventCount;

    // 최초 사망 이벤트는 정확히 한 번 전달되어야 한다.
    TestEqual(TEXT("최초 사망 이벤트 1회 수신"),FirstDeathCount,BeforeDeathCount + 1);

    // 액터가 즉시 제거되었다면 두 번째 사망 조건을
    // 검증할 수 없으므로 테스트를 실패 처리한다.
    if (!TestTrue(TEXT("중복 사망 검증용 몬스터 유지"),IsValid(Enemy)))
    {
        return false;
    }

    if (!TestTrue(TEXT("중복 사망 검증용 ASC 유지"),IsValid(ASC)))
    {
        return false;
    }

    // 기존 몬스터의 사망 판정이 적용되었는지 확인한다.
    TestTrue(TEXT("최초 사망 상태 확인"),Enemy->IsDead());

    // 실제로 첫 번째 체력 소진이 발생했는지 확인한다.
    if (!TestTrue(TEXT("최초 체력 소진 확인"),ASC->GetNumericAttribute(HealthAttribute) <= 0.f))
    {
        return false;
    }

    // 동일한 값을 반복 설정하여 변경 이벤트가 생략되는 것을 방지한다.
    // 두 번째 사망 조건을 재현하기 위해 체력만 임시로 복원한다.
    ASC->SetNumericAttributeBase(HealthAttribute, 1.f);

    if (!TestTrue(TEXT("재검증을 위한 체력 변경 확인"),ASC->GetNumericAttribute(HealthAttribute) > 0.f))
    {
        return false;
    }

    // 체력이 임시로 변경되어도 기존 사망 처리는 유지되어야 한다.
    TestTrue(TEXT("체력 변경 이후 기존 사망 상태 유지"),Enemy->IsDead());

    // 두 번째 사망 조건을 발생시킨다.
    ASC->SetNumericAttributeBase(HealthAttribute, 0.f);

    if (IsValid(ASC))
    {
        TestTrue(TEXT("두 번째 체력 소진 확인"),ASC->GetNumericAttribute(HealthAttribute) <= 0.f);
    }

    const int32 SecondDeathCount = XPDrop->DeathEventCount;

    // 동일 몬스터의 중복 사망으로 이벤트가 추가 발생하면 안 된다.
    TestEqual(TEXT("중복 사망 이벤트 차단"),SecondDeathCount,FirstDeathCount);

    // 전체 과정에서 사망 이벤트는 정확히 한 번만 수신되어야 한다.
    TestEqual(TEXT("최종 사망 이벤트 수신 횟수"),SecondDeathCount,BeforeDeathCount + 1);

    AddInfo(FString::Printf(TEXT("[XPDrop DuplicateDeath] Enemy=%s | BeforeCount=%d | FirstCount=%d | SecondCount=%d"),
        *EnemyName,BeforeDeathCount,FirstDeathCount,SecondDeathCount));

    return true;
}

/**
 * 정상적인 경험치 드롭 데이터를 캐시에 등록하고
 * 몬스터 클래스별 경험치 지급량을 정확하게 조회하는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXPDropCacheBuildTest,"ProjectYakuza.Growth.XPDrop.CacheBuild",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FXPDropCacheBuildTest::RunTest(const FString& Parameters)
{
    // 캐시 테스트를 위한 독립 월드를 생성한다.
    UWorld* World = GrowthTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    ON_SCOPE_EXIT
    {
        GrowthTest::DestroyTestWorld(World);
    };

    // 실제 월드에 생성된 경험치 드롭 시스템을 조회한다.
    UXPDropSubsystem* XPDrop = World->GetSubsystem<UXPDropSubsystem>();

    if (!TestNotNull(TEXT("경험치 드롭 시스템 조회"), XPDrop))
    {
        return false;
    }

    // 서로 다른 두 몬스터 클래스를 테스트 대상으로 사용한다.
    UClass* EnemyClassA = LoadClass<AEnemyCharacter>(nullptr,TEXT("/Game/Game/Enemies/BP_TestEnemy.BP_TestEnemy_C"));

    UClass* EnemyClassB = LoadClass<AEnemyCharacter>(nullptr,TEXT("/Game/Game/Enemies/BP_TestEnemy_Larvae.BP_TestEnemy_Larvae_C"));

    if (!TestNotNull(TEXT("첫 번째 몬스터 클래스 로드"), EnemyClassA))
    {
        return false;
    }

    if (!TestNotNull(TEXT("두 번째 몬스터 클래스 로드"), EnemyClassB))
    {
        return false;
    }

    // 서로 다른 경험치 지급량을 가진 테스트 데이터를 구성한다.
    UDataTable* TestTable = XPDropTest::CreateDropTable();

    XPDropTest::AddDropRow(TestTable, FName(TEXT("EnemyA")), EnemyClassA, 10);

    XPDropTest::AddDropRow(TestTable, FName(TEXT("EnemyB")), EnemyClassB, 25);

    // 정상적인 데이터로 캐시가 구축되어야 한다.
    if (!TestTrue(TEXT("경험치 드롭 캐시 구축 성공"),XPDrop->BuildDropCache(TestTable)))
    {
        return false;
    }

    int32 XPAmountA = 0;
    int32 XPAmountB = 0;

    // 등록된 첫 번째 몬스터의 경험치량을 조회한다.
    TestTrue(TEXT("첫 번째 몬스터 경험치 조회 성공"),XPDrop->TryGetXPAmount(EnemyClassA, XPAmountA));

    TestEqual(TEXT("첫 번째 몬스터 경험치 지급량"),XPAmountA, 10);

    // 등록된 두 번째 몬스터의 경험치량을 조회한다.
    TestTrue(TEXT("두 번째 몬스터 경험치 조회 성공"),XPDrop->TryGetXPAmount(EnemyClassB, XPAmountB));

    TestEqual(TEXT("두 번째 몬스터 경험치 지급량"),XPAmountB, 25);

    AddInfo(FString::Printf(TEXT("[XPDrop CacheBuild] EnemyA=%d | EnemyB=%d"),XPAmountA,XPAmountB));

    return true;
}

/**
 * 캐시에 등록되지 않은 몬스터 및 유효하지 않은 클래스의
 * 경험치 조회가 실패하는지 검증한다.
 *
 * 조회 실패 시 이전 경험치 지급량이 재사용되면 안 된다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXPDropMissingEnemyTest,"ProjectYakuza.Growth.XPDrop.MissingEnemy",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FXPDropMissingEnemyTest::RunTest(const FString& Parameters)
{
    // 미등록 몬스터 조회를 검증할 독립 월드를 생성한다.
    UWorld* World = GrowthTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    ON_SCOPE_EXIT
    {
        GrowthTest::DestroyTestWorld(World);
    };

    UXPDropSubsystem* XPDrop = World->GetSubsystem<UXPDropSubsystem>();

    if (!TestNotNull(TEXT("경험치 드롭 시스템 조회"), XPDrop))
    {
        return false;
    }

    // 캐시에 등록할 몬스터 클래스를 불러온다.
    UClass* RegisteredClass = LoadClass<AEnemyCharacter>(nullptr,TEXT("/Game/Game/Enemies/BP_TestEnemy.BP_TestEnemy_C"));

    // 캐시에 등록하지 않을 별도의 몬스터 클래스를 불러온다.
    UClass* MissingClass = LoadClass<AEnemyCharacter>(nullptr,TEXT("/Game/Game/Enemies/BP_TestEnemy_Larvae.BP_TestEnemy_Larvae_C"));

    if (!TestNotNull(TEXT("등록 대상 몬스터 클래스 로드"),
        RegisteredClass))
    {
        return false;
    }

    if (!TestNotNull(TEXT("미등록 몬스터 클래스 로드"),
        MissingClass))
    {
        return false;
    }

    // 한 종류의 몬스터만 등록된 테스트 테이블을 구성한다.
    UDataTable* TestTable = XPDropTest::CreateDropTable();

    XPDropTest::AddDropRow(TestTable,FName(TEXT("RegisteredEnemy")),RegisteredClass,10);

    if (!TestTrue(TEXT("경험치 드롭 캐시 구축 성공"),XPDrop->BuildDropCache(TestTable)))
    {
        return false;
    }

    int32 XPAmount = 0;

    // 정상적으로 등록된 몬스터의 경험치를 먼저 조회한다.
    if (!TestTrue(TEXT("등록된 몬스터 경험치 조회"),XPDrop->TryGetXPAmount(RegisteredClass, XPAmount)))
    {
        return false;
    }

    TestEqual(TEXT("등록된 몬스터 경험치량 확인"),XPAmount, 10);

    // 기존 경험치량이 남아 있는 상태에서 미등록 몬스터를 조회한다.
    TestFalse(TEXT("미등록 몬스터 경험치 조회 차단"),XPDrop->TryGetXPAmount(MissingClass, XPAmount));

    // 이전에 조회한 경험치가 재사용되지 않아야 한다.
    TestEqual(TEXT("미등록 몬스터 조회 시 출력값 초기화"),XPAmount, 0);

    const int32 MissingXP = XPAmount;

    // 이전 조회 결과가 남아 있는 상황을 인위적으로 구성한다.
    XPAmount = 999;

    // 유효하지 않은 클래스가 전달된 경우를 검증한다.
    TestFalse(TEXT("유효하지 않은 몬스터 클래스 조회 차단"),XPDrop->TryGetXPAmount(nullptr, XPAmount));

    TestEqual(TEXT("잘못된 클래스 조회 시 출력값 초기화"),XPAmount, 0);

    AddInfo(FString::Printf(TEXT("[XPDrop MissingEnemy] MissingXP=%d | NullClassXP=%d"),MissingXP,XPAmount));

    return true;
}

/**
 * 잘못된 데이터테이블 및 경험치 드롭 데이터가
 * 런타임 캐시에 등록되는 것을 방지하는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXPDropInvalidTableTest,"ProjectYakuza.Growth.XPDrop.InvalidTable",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FXPDropInvalidTableTest::RunTest(const FString& Parameters)
{
    // 독립적인 캐시 검증 환경을 생성한다.
    UWorld* World = GrowthTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    ON_SCOPE_EXIT
    {
        GrowthTest::DestroyTestWorld(World);
    };

    UXPDropSubsystem* XPDrop = World->GetSubsystem<UXPDropSubsystem>();

    if (!TestNotNull(TEXT("경험치 드롭 시스템 조회"), XPDrop))
    {
        return false;
    }

    UClass* EnemyClass = LoadClass<AEnemyCharacter>(nullptr,TEXT("/Game/Game/Enemies/BP_TestEnemy.BP_TestEnemy_C"));

    if (!TestNotNull(TEXT("테스트 몬스터 클래스 로드"), EnemyClass))
    {
        return false;
    }

    // 1. 데이터테이블이 지정되지 않은 경우
    TestFalse(TEXT("데이터테이블 미지정 차단"),XPDrop->BuildDropCache(nullptr));

    // 2. 등록된 데이터가 없는 빈 테이블
    UDataTable* EmptyTable = XPDropTest::CreateDropTable();

    TestFalse(TEXT("빈 데이터테이블 차단"),XPDrop->BuildDropCache(EmptyTable));

    // 3. 다른 구조체를 사용하는 데이터테이블
    UDataTable* WrongTable = NewObject<UDataTable>();

    WrongTable->RowStruct = FLevelData::StaticStruct();

    // 빈 테이블 검사로 실패하는 상황을 배제하기 위해
    // 실제 레벨 데이터를 한 행 등록한다.
    FLevelData LevelRow;
    LevelRow.RequiredXP = 100;

    WrongTable->AddRow(FName(TEXT("Level1")), LevelRow);

    TestFalse(TEXT("잘못된 Row Struct 차단"),XPDrop->BuildDropCache(WrongTable));

    // 아래 세 가지 잘못된 행에 대한 경고 로그를 예상한다.
    AddExpectedMessagePlain(TEXT("[XPDrop] Invalid drop data."),ELogVerbosity::Warning,
        EAutomationExpectedMessageFlags::Contains,3);

    // 4. 몬스터 클래스가 지정되지 않은 데이터
    UDataTable* NullClassTable = XPDropTest::CreateDropTable();

    XPDropTest::AddDropRow(NullClassTable,FName(TEXT("NullClass")),nullptr,10);

    TestFalse(TEXT("몬스터 클래스 미지정 차단"),XPDrop->BuildDropCache(NullClassTable));

    // 5. 지급 경험치량이 0인 데이터
    UDataTable* ZeroTable = XPDropTest::CreateDropTable();

    XPDropTest::AddDropRow(ZeroTable,FName(TEXT("ZeroXP")),EnemyClass,0);

    TestFalse(TEXT("경험치 0 등록 차단"),XPDrop->BuildDropCache(ZeroTable));

    // 6. 지급 경험치량이 음수인 데이터
    UDataTable* NegativeTable = XPDropTest::CreateDropTable();

    XPDropTest::AddDropRow(NegativeTable,FName(TEXT("NegativeXP")),EnemyClass,-10);

    TestFalse(TEXT("음수 경험치 등록 차단"),XPDrop->BuildDropCache(NegativeTable));

    // 잘못된 데이터가 캐시에 남지 않았는지 확인한다.
    int32 XPAmount = 999;

    TestFalse(TEXT("잘못된 데이터의 캐시 조회 차단"),XPDrop->TryGetXPAmount(EnemyClass, XPAmount));

    TestEqual(TEXT("조회 실패 시 경험치량 초기화"),XPAmount, 0);

    AddInfo(FString::Printf(TEXT("[XPDrop InvalidTable] Cases=6 | RemainingXP=%d"),XPAmount));

    return true;
}

/**
 * 서로 다른 Row Name에 동일한 몬스터 클래스가 등록되면
 * 캐시 구축을 실패 처리하는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FXPDropDuplicateClassTest,"ProjectYakuza.Growth.XPDrop.DuplicateClass",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FXPDropDuplicateClassTest::RunTest(const FString& Parameters)
{
    UWorld* World = GrowthTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    ON_SCOPE_EXIT
    {
        GrowthTest::DestroyTestWorld(World);
    };

    UXPDropSubsystem* XPDrop = World->GetSubsystem<UXPDropSubsystem>();

    if (!TestNotNull(TEXT("경험치 드롭 시스템 조회"), XPDrop))
    {
        return false;
    }

    UClass* EnemyClass = LoadClass<AEnemyCharacter>(nullptr,TEXT("/Game/Game/Enemies/BP_TestEnemy.BP_TestEnemy_C"));

    if (!TestNotNull(TEXT("테스트 몬스터 클래스 로드"), EnemyClass))
    {
        return false;
    }

    UDataTable* TestTable = XPDropTest::CreateDropTable();

    // 서로 다른 행에 동일한 몬스터 클래스를 등록한다.
    XPDropTest::AddDropRow(TestTable, FName(TEXT("EnemyA")), EnemyClass, 10);

    XPDropTest::AddDropRow(TestTable, FName(TEXT("EnemyB")), EnemyClass, 500);

    // 동일한 Row Name을 사용하여 덮어쓴 경우를 배제한다.
    if (!TestEqual(TEXT("중복 클래스 검증용 데이터 2행 확인"),TestTable->GetRowMap().Num(), 2))
    {
        return false;
    }

    // 클래스 중복 등록에 대한 경고가 한 번 발생해야 한다.
    AddExpectedMessagePlain(TEXT("[XPDrop] Duplicate enemy class."),ELogVerbosity::Warning,
        EAutomationExpectedMessageFlags::Contains,1);

    const bool bBuilt = XPDrop->BuildDropCache(TestTable);

    // 동일 클래스에 대한 경험치량 충돌을 차단한다.
    TestFalse(TEXT("동일 몬스터 클래스 중복 등록 차단"), bBuilt);

    int32 XPAmount = 999;

    // 실패한 캐시에서 일부 행이 조회되면 안 된다.
    TestFalse(TEXT("중복 데이터의 부분 등록 차단"),XPDrop->TryGetXPAmount(EnemyClass, XPAmount));

    TestEqual(TEXT("중복 등록 실패 이후 경험치량 초기화"),XPAmount, 0);

    AddInfo(FString::Printf(TEXT("[XPDrop DuplicateClass] Built=%s | RemainingXP=%d"),
        bBuilt ? TEXT("True") : TEXT("False"),XPAmount));

    return true;
}

/**
 * 드롭 캐시 재구축 실패 시 기존 정상 데이터가 유지되고,
 * 이후 정상적인 재구축 시 기존 데이터가 교체되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FXPDropCacheRebuildTest,
    "ProjectYakuza.Growth.XPDrop.CacheRebuild",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FXPDropCacheRebuildTest::RunTest(const FString& Parameters)
{
    UWorld* World = GrowthTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    ON_SCOPE_EXIT
    {
        GrowthTest::DestroyTestWorld(World);
    };

    UXPDropSubsystem* XPDrop =World->GetSubsystem<UXPDropSubsystem>();

    if (!TestNotNull(TEXT("경험치 드롭 시스템 조회"), XPDrop))
    {
        return false;
    }

    // 기존 캐시와 신규 캐시를 구분할 두 클래스를 준비한다.
    UClass* EnemyClassA = LoadClass<AEnemyCharacter>(nullptr,TEXT("/Game/Game/Enemies/BP_TestEnemy.BP_TestEnemy_C"));

    UClass* EnemyClassB = LoadClass<AEnemyCharacter>(nullptr,TEXT("/Game/Game/Enemies/BP_TestEnemy_Larvae.BP_TestEnemy_Larvae_C"));

    if (!TestNotNull(TEXT("첫 번째 몬스터 클래스 로드"),EnemyClassA))
    {
        return false;
    }

    if (!TestNotNull(TEXT("두 번째 몬스터 클래스 로드"),EnemyClassB))
    {
        return false;
    }

    // 1. 정상적인 초기 캐시 구축
    UDataTable* InitialTable = XPDropTest::CreateDropTable();

    XPDropTest::AddDropRow(InitialTable, FName(TEXT("EnemyA")), EnemyClassA, 10);

    if (!TestTrue(TEXT("최초 캐시 구축 성공"),XPDrop->BuildDropCache(InitialTable)))
    {
        return false;
    }

    int32 XPAmount = 0;

    TestTrue(TEXT("초기 몬스터 경험치 조회"),XPDrop->TryGetXPAmount(EnemyClassA, XPAmount));

    TestEqual(TEXT("초기 경험치량 확인"), XPAmount, 10);

    // 2. 중복 클래스가 포함된 잘못된 캐시 재구축 요청
    UDataTable* InvalidTable = XPDropTest::CreateDropTable();

    XPDropTest::AddDropRow(InvalidTable, FName(TEXT("EnemyB")), EnemyClassB, 25);

    XPDropTest::AddDropRow(InvalidTable, FName(TEXT("DuplicateB")), EnemyClassB, 999);

    AddExpectedMessagePlain(TEXT("[XPDrop] Duplicate enemy class."),ELogVerbosity::Warning,
        EAutomationExpectedMessageFlags::Contains,1);

    TestFalse(TEXT("잘못된 데이터로 캐시 재구축 차단"),XPDrop->BuildDropCache(InvalidTable));

    // 3. 재구축 실패 이후에도 기존 정상 데이터가 유지되어야 한다.
    TestTrue(TEXT("재구축 실패 이후 기존 데이터 조회"),XPDrop->TryGetXPAmount(EnemyClassA, XPAmount));

    TestEqual(TEXT("기존 경험치 지급량 유지"), XPAmount, 10);

    const int32 PreservedXP = XPAmount;

    // 실패한 신규 데이터가 일부라도 반영되면 안 된다.
    TestFalse(TEXT("잘못된 신규 데이터의 부분 반영 차단"),XPDrop->TryGetXPAmount(EnemyClassB, XPAmount));

    TestEqual(TEXT("실패한 신규 경험치량 조회 차단"),XPAmount, 0);

    // 4. 유효한 신규 데이터로 캐시를 다시 구축한다.
    UDataTable* UpdatedTable = XPDropTest::CreateDropTable();

    XPDropTest::AddDropRow(UpdatedTable, FName(TEXT("EnemyB")), EnemyClassB, 25);

    if (!TestTrue(TEXT("정상 데이터로 캐시 재구축 성공"),XPDrop->BuildDropCache(UpdatedTable)))
    {
        return false;
    }

    // 기존 데이터가 신규 캐시에 남지 않아야 한다.
    TestFalse(TEXT("정상 재구축 이후 이전 데이터 제거"),XPDrop->TryGetXPAmount(EnemyClassA, XPAmount));

    TestEqual(TEXT("제거된 데이터의 경험치량 초기화"),XPAmount, 0);

    // 새로운 데이터가 정상적으로 적용되어야 한다.
    TestTrue(TEXT("재구축 이후 신규 데이터 조회"),XPDrop->TryGetXPAmount(EnemyClassB, XPAmount));

    TestEqual(TEXT("재구축 이후 신규 경험치량 확인"),XPAmount, 25);

    AddInfo(FString::Printf(TEXT("[XPDrop CacheRebuild] PreservedXP=%d | UpdatedXP=%d"),PreservedXP,XPAmount));

    return true;
}

/**
 * 실제 경험치 드롭 데이터테이블과 오브 클래스를
 * Subsystem에 정상적으로 설정할 수 있는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FXPDropConfigureDropsTest,
    "ProjectYakuza.Growth.XPDrop.ConfigureDrops",
    EAutomationTestFlags::EditorContext |
    EAutomationTestFlags::ProductFilter)

bool FXPDropConfigureDropsTest::RunTest(const FString& Parameters)
{
    // 다른 테스트와 독립적인 월드를 생성한다.
    UWorld* World = GrowthTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    // 테스트가 중간에 실패하더라도 월드를 정리한다.
    ON_SCOPE_EXIT
    {
        GrowthTest::DestroyTestWorld(World);
    };

    // 테스트 월드의 경험치 드롭 시스템을 조회한다.
    UXPDropSubsystem* XPDrop = World->GetSubsystem<UXPDropSubsystem>();

    if (!TestNotNull(TEXT("경험치 드롭 시스템 조회"), XPDrop))
    {
        return false;
    }

    // 실제 프로젝트의 드롭 데이터테이블을 불러온다.
    UDataTable* DropTable = XPDropTest::LoadDropTable();

    if (!TestNotNull(TEXT("DT_XPDrop 로드"), DropTable))
    {
        return false;
    }

    // 실제 경험치 오브 Blueprint 클래스를 불러온다.
    UClass* OrbClass = XPDropTest::LoadOrbClass();

    if (!TestNotNull(TEXT("BP_XPOrb 클래스 로드"), OrbClass))
    {
        return false;
    }

    // 실제 데이터테이블과 오브 클래스를 등록한다.
    if (!TestTrue(TEXT("경험치 드롭 설정 성공"),XPDrop->ConfigureDrops(DropTable, OrbClass)))
    {
        return false;
    }

    // 설정한 오브 클래스가 유지되는지 확인한다.
    TestTrue(TEXT("경험치 오브 클래스 등록 확인"),XPDrop->XPOrbClass.Get() == OrbClass);

    // 데이터테이블의 모든 행이 캐시에 등록되어야 한다.
    TestEqual(TEXT("드롭 데이터 캐시 등록 개수"),XPDrop->XPDropCache.Num(),DropTable->GetRowMap().Num());

    // 실제 등록된 테스트 몬스터 클래스를 불러온다.
    UClass* EnemyClass = LoadClass<AEnemyCharacter>(nullptr,TEXT("/Game/Game/Enemies/BP_TestEnemy.BP_TestEnemy_C"));

    if (!TestNotNull(TEXT("테스트 몬스터 클래스 로드"), EnemyClass))
    {
        return false;
    }

    int32 XPAmount = 0;

    // 설정 이후 정상적으로 경험치량을 조회할 수 있어야 한다.
    TestTrue(TEXT("등록된 몬스터 경험치 조회"),XPDrop->TryGetXPAmount(EnemyClass, XPAmount));

    TestTrue(TEXT("유효한 경험치 지급량 확인"),XPAmount > 0);

    AddInfo(FString::Printf(TEXT("[XPDrop ConfigureDrops] Entries=%d | Orb=%s | XP=%d"),XPDrop->XPDropCache.Num(),
        *GetNameSafe(OrbClass),XPAmount));

    return true;
}

/**
 * 잘못된 드롭 설정이 기존 정상 설정을 훼손하지 않는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FXPDropInvalidConfigurationTest,
    "ProjectYakuza.Growth.XPDrop.InvalidConfiguration",
    EAutomationTestFlags::EditorContext |
    EAutomationTestFlags::ProductFilter)

bool FXPDropInvalidConfigurationTest::RunTest(const FString& Parameters)
{
    UWorld* World = GrowthTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    ON_SCOPE_EXIT
    {
        GrowthTest::DestroyTestWorld(World);
    };

    UXPDropSubsystem* XPDrop = World->GetSubsystem<UXPDropSubsystem>();

    if (!TestNotNull(TEXT("경험치 드롭 시스템 조회"), XPDrop))
    {
        return false;
    }

    UClass* EnemyClass = LoadClass<AEnemyCharacter>(nullptr,TEXT("/Game/Game/Enemies/BP_TestEnemy.BP_TestEnemy_C"));

    if (!TestNotNull(TEXT("테스트 몬스터 클래스 로드"), EnemyClass))
    {
        return false;
    }

    UClass* OrbClass = XPDropTest::LoadOrbClass();

    if (!TestNotNull(TEXT("경험치 오브 클래스 로드"), OrbClass))
    {
        return false;
    }

    // 1. 정상적인 초기 설정을 등록한다.
    UDataTable* InitialTable = XPDropTest::CreateDropTable();

    XPDropTest::AddDropRow(InitialTable,FName(TEXT("EnemyA")),EnemyClass,10);

    if (!TestTrue(TEXT("초기 드롭 설정 성공"),XPDrop->ConfigureDrops(InitialTable, OrbClass)))
    {
        return false;
    }

    // 2. 변경 여부를 구분할 수 있도록 다른 경험치량을 준비한다.
    UDataTable* UpdatedTable = XPDropTest::CreateDropTable();

    XPDropTest::AddDropRow(UpdatedTable,FName(TEXT("EnemyA")),EnemyClass,999);

    // 오브 클래스가 없는 설정에 대한 경고를 예상한다.
    AddExpectedMessagePlain(TEXT("[XPDrop] Invalid XP orb class."),
        ELogVerbosity::Warning,EAutomationExpectedMessageFlags::Contains,1);

    TestFalse(TEXT("오브 클래스 미지정 차단"),XPDrop->ConfigureDrops(UpdatedTable, nullptr));

    int32 XPAmount = 0;

    // 클래스 검증 실패 시 캐시가 변경되면 안 된다.
    TestTrue(TEXT("기존 경험치 데이터 조회"),XPDrop->TryGetXPAmount(EnemyClass, XPAmount));

    TestEqual(TEXT("오브 클래스 검증 실패 이후 경험치 유지"),XPAmount,10);

    TestTrue(TEXT("기존 오브 클래스 유지"),XPDrop->XPOrbClass.Get() == OrbClass);

    // 3. 잘못된 데이터테이블과 다른 오브 클래스를 전달한다.
    // 캐시 구축 실패 시 오브 클래스까지 변경되는지 검증한다.
    AddExpectedMessagePlain(TEXT("[XPDrop] Failed to build drop cache."),
        ELogVerbosity::Warning,EAutomationExpectedMessageFlags::Contains,1);

    TestFalse(TEXT("데이터테이블 미지정 차단"),XPDrop->ConfigureDrops(nullptr, AXPOrb::StaticClass()));

    // 잘못된 테이블이 기존 오브 클래스를 덮어쓰면 안 된다.
    TestTrue(TEXT("테이블 검증 실패 이후 기존 오브 클래스 유지"),XPDrop->XPOrbClass.Get() == OrbClass);

    XPAmount = 0;

    TestTrue(TEXT("기존 캐시 조회 성공"),XPDrop->TryGetXPAmount(EnemyClass, XPAmount));

    TestEqual(TEXT("기존 경험치 지급량 유지"),XPAmount,10);

    AddInfo(FString::Printf(TEXT("[XPDrop InvalidConfiguration] PreservedXP=%d | Orb=%s"),XPAmount,*GetNameSafe(XPDrop->XPOrbClass.Get())));

    return true;
}

/**
 * 몬스터의 GAS 체력이 소진되었을 때 실제 사망 이벤트를 통해
 * 등록된 클래스와 경험치량의 오브가 정확히 한 개 생성되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FXPDropSpawnOnDeathTest,
    "ProjectYakuza.Growth.XPDrop.SpawnOnDeath",
    EAutomationTestFlags::EditorContext |
    EAutomationTestFlags::ProductFilter)

bool FXPDropSpawnOnDeathTest::RunTest(const FString& Parameters)
{
    // 독립적인 테스트 월드를 생성한다.
    UWorld* World = GrowthTest::CreateTestWorld();

    if (!TestNotNull(TEXT("테스트 월드 생성"), World))
    {
        return false;
    }

    ON_SCOPE_EXIT
    {
        GrowthTest::DestroyTestWorld(World);
    };

    UXPDropSubsystem* XPDrop = World->GetSubsystem<UXPDropSubsystem>();

    if (!TestNotNull(TEXT("경험치 드롭 시스템 조회"), XPDrop))
    {
        return false;
    }

    // 실제 프로젝트에서 사용하는 에셋을 불러온다.
    UDataTable* DropTable = XPDropTest::LoadDropTable();
    UClass* OrbClass = XPDropTest::LoadOrbClass();

    if (!TestNotNull(TEXT("드롭 데이터테이블 로드"), DropTable))
    {
        return false;
    }

    if (!TestNotNull(TEXT("경험치 오브 클래스 로드"), OrbClass))
    {
        return false;
    }

    // 몬스터 사망 이전에 실제 드롭 설정을 완료한다.
    if (!TestTrue(TEXT("경험치 드롭 설정 성공"),XPDrop->ConfigureDrops(DropTable, OrbClass)))
    {
        return false;
    }

    // 원점과 구분할 수 있는 위치에 몬스터를 생성한다.
    const FVector SpawnLocation(500.f, 300.f, 100.f);

    AEnemyCharacter* Enemy = GrowthTest::SpawnEnemy(World, SpawnLocation);

    if (!TestTrue(TEXT("테스트 몬스터 생성"), IsValid(Enemy)))
    {
        return false;
    }

    // 사망 이전의 실제 몬스터 위치를 기록한다.
    const FVector DeathLocation = Enemy->GetActorLocation();

    // 캐시 조회 결과와 독립적으로 원본 테이블의 지급량을 확인한다.
    const FXPDropData* ExpectedRow = DropTable->FindRow<FXPDropData>(FName(TEXT("TestEnemy")),TEXT("FXPDropSpawnOnDeathTest"));

    if (!TestNotNull(TEXT("테스트 몬스터 원본 데이터 조회"), ExpectedRow))
    {
        return false;
    }

    // 테스트 몬스터와 데이터테이블의 클래스가 일치해야 한다.
    if (!TestTrue(TEXT("몬스터 클래스 일치 확인"),ExpectedRow->EnemyClass.ToSoftObjectPath() == FSoftObjectPath(Enemy->GetClass())))
    {
        return false;
    }

    const int32 ExpectedXP = ExpectedRow->XPAmount;

    // 몬스터 사망 이전에는 오브가 존재하지 않아야 한다.
    int32 BeforeCount = 0;

    for (TActorIterator<AXPOrb> It(World); It; ++It)
    {
        if (IsValid(*It))
        {
            ++BeforeCount;
        }
    }

    if (!TestEqual(TEXT("사망 이전 오브 개수"), BeforeCount, 0))
    {
        return false;
    }

    // 기존 몬스터 GAS 시스템을 사용한다.
    UAbilitySystemComponent* ASC = Enemy->GetAbilitySystemComponent();

    if (!TestTrue(TEXT("몬스터 ASC 조회"), IsValid(ASC)))
    {
        return false;
    }

    const FGameplayAttribute HealthAttribute = UBaseAttributeSet::GetHealthAttribute();

    // 정상적으로 살아 있는 몬스터를 대상으로 검증한다.
    if (!TestTrue(TEXT("몬스터 초기 체력 확인"),ASC->GetNumericAttribute(HealthAttribute) > 0.f))
    {
        return false;
    }

    // 실제 GAS 체력 변경을 통해 몬스터 사망을 발생시킨다.
    // 사망 이벤트와 오브 생성 함수를 직접 호출하지 않는다.
    ASC->SetNumericAttributeBase(HealthAttribute, 0.f);

    // 사망 처리 이후 월드에 실제 생성된 오브를 탐색한다.
    int32 AfterCount = 0;
    AXPOrb* DroppedOrb = nullptr;

    for (TActorIterator<AXPOrb> It(World); It; ++It)
    {
        if (IsValid(*It))
        {
            DroppedOrb = *It;
            ++AfterCount;
        }
    }

    // 중복 드롭 또는 드롭 누락을 검출한다.
    if (!TestEqual(TEXT("사망 이후 오브 생성 개수"), AfterCount, 1))
    {
        return false;
    }

    if (!TestTrue(TEXT("생성된 오브 유효성"), IsValid(DroppedOrb)))
    {
        return false;
    }

    // 설정한 Blueprint 클래스로 생성되었는지 확인한다.
    TestTrue(TEXT("생성된 경험치 오브 클래스 일치"),DroppedOrb->GetClass() == OrbClass);

    // 데이터테이블에서 지정한 경험치량이 적용되어야 한다.
    TestEqual(TEXT("실제 오브 경험치 지급량"),DroppedOrb->XPAmount,ExpectedXP);

    // 몬스터의 사망 위치에 오브가 생성되어야 한다.
    TestTrue(TEXT("몬스터 사망 위치와 오브 생성 위치 일치"),DroppedOrb->GetActorLocation().Equals(DeathLocation, 1.f));

    AddInfo(FString::Printf(TEXT("[XPDrop SpawnOnDeath] Before=%d | After=%d | ExpectedXP=%d | ActualXP=%d"),
        BeforeCount,AfterCount,ExpectedXP,DroppedOrb->XPAmount));

    return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS