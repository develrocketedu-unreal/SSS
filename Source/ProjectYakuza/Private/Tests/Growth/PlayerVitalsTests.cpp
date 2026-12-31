#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
// 액티브 스킬 통합 전후의 공용 테스트 도우미 위치를 모두 지원한다.
#if __has_include("Tests/Growth/Shared/GrowthTestHelpers.h")
#include "Tests/Growth/Shared/GrowthTestHelpers.h"
#else
#include "GrowthTestHelpers.h"
#endif

#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "Character/ProjectYakuzaCharacter.h"
#include "Growth/UI/PlayerVitalsWidget.h"
#include "UObject/StrongObjectPtr.h"

namespace PlayerVitalsTest
{
/**
	 * 체력 위젯에서 전달한 마지막 표시 정보와 호출 횟수를 기록한다.
	 * 테스트마다 새로운 기록 객체를 생성해 상태를 분리한다.
	 */
struct FObservation
{
	int32 CallCount = 0;

	float Health = 0.0f;
	float MaxHealth = 0.0f;
	float HealthRatio = 0.0f;

	bool bInitialSync = false;

	// 위젯에서 전달받은 값을 기록한다.
	void Record(float InHealth, float InMaxHealth, float InHealthRatio, bool bInInitialSync)
	{
		++CallCount;

		Health = InHealth;
		MaxHealth = InMaxHealth;
		HealthRatio = InHealthRatio;
		bInitialSync = bInInitialSync;
	}
};

/**
	 * 공용 플레이어 Blueprint를 이용해 실제 GAS 구성을 검증한다.
	 * 테스트 전용 캐릭터를 추가로 생성하거나 에셋을 수정하지 않는다.
	 */
static AProjectYakuzaCharacter* SpawnPlayer(UWorld* World, const FVector& Location)
{
	if (!World)
	{
		return nullptr;
	}

	// 실제 게임에서 사용하는 공용 플레이어 클래스를 불러온다.
	UClass* PlayerClass = LoadClass<AProjectYakuzaCharacter>(
	    nullptr,
	    TEXT("/Game/Game/Characters/BP_WraithCharacter.BP_WraithCharacter_C"));

	if (!PlayerClass)
	{
		return nullptr;
	}

	FActorSpawnParameters SpawnParams;

	// 테스트 액터끼리의 충돌로 생성이 실패하지 않도록 한다.
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	return World
	    ->SpawnActor<AProjectYakuzaCharacter>(PlayerClass, Location, FRotator::ZeroRotator, SpawnParams);
}

/**
	 * 실제 체력 위젯 Blueprint 클래스를 불러온다.
	 *
	 * 화면에 추가하지 않고 GAS 연결 및 수치 전달만 검증한다.
	 */
static UPlayerVitalsWidget* CreateVitalsWidget(UWorld* World)
{
	if (!World)
	{
		return nullptr;
	}

	UClass* WidgetClass = LoadClass<UPlayerVitalsWidget>(
	    nullptr,
	    TEXT("/Game/Game/Gameplay/Growth/UI/WBP_PlayerVitals.WBP_PlayerVitals_C"));

	if (!WidgetClass)
	{
		return nullptr;
	}

	// 테스트 월드에는 로컬 플레이어와 뷰포트가 없으므로
	// 위젯 객체만 생성하고 GAS 연결 함수를 직접 검증한다.
	return NewObject<UPlayerVitalsWidget>(World, WidgetClass);
}
}

/**
 * 체력 위젯 자동화 테스트에서 공통으로 사용하는 테스트 환경.
 *
 * 테스트마다 독립적인 월드, 플레이어, 위젯을 생성하고
 * 테스트가 종료되면 등록한 이벤트와 생성한 자원을 정리한다.
 */
struct FPlayerVitalsFixture
{
	UWorld* World = nullptr;

	AProjectYakuzaCharacter* Player = nullptr;

	UAbilitySystemComponent* ASC = nullptr;

	// 테스트 도중 위젯이 GC로 제거되는 것을 방지한다.
	TStrongObjectPtr<UPlayerVitalsWidget> Widget;

	// 위젯이 전달한 체력 정보와 이벤트 호출 횟수.
	PlayerVitalsTest::FObservation Observation;

	/**
     * 공통 테스트 환경을 구성한다.
     * 체력값 설정과 이벤트 연결은 각 테스트에서 직접 수행한다.
     */
	bool Initialize(FAutomationTestBase& Test)
	{
		World = GrowthTest::CreateTestWorld();

		if (!Test.TestNotNull(TEXT("Test world"), World))
		{
			return false;
		}

		// 실제 공용 플레이어의 GAS 구성을 사용한다.
		Player = PlayerVitalsTest::SpawnPlayer(World, FVector::ZeroVector);

		if (!Test.TestNotNull(TEXT("Player"), Player))
		{
			return false;
		}

		ASC = Player->GetAbilitySystemComponent();

		if (!Test.TestNotNull(TEXT("Player ASC"), ASC))
		{
			return false;
		}

		// 실제 체력 위젯 Blueprint를 생성한다.
		Widget.Reset(PlayerVitalsTest::CreateVitalsWidget(World));

		if (!Test.TestNotNull(TEXT("Vitals widget"), Widget.Get()))
		{
			return false;
		}

		// 위젯에서 전달한 값을 공통 관측 객체에 기록한다.
		Widget->VitalsTestObserver = [this](float Health, float MaxHealth, float Ratio, bool bInitialSync) {
			Observation.Record(Health, MaxHealth, Ratio, bInitialSync);
		};

		return true;
	}

	// 테스트에 사용할 현재 체력과 최대 체력을 설정한다.
	void SetVitals(float Health, float MaxHealth)
	{
		// 현재 체력이 최대 체력에 의해 잘못 제한되지 않도록
		// 최대 체력을 먼저 설정한다.
		ASC->SetNumericAttributeBase(UBaseAttributeSet::GetMaxHealthAttribute(), MaxHealth);

		ASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(), Health);
	}

	// 기본 플레이어 또는 지정한 다른 플레이어에 위젯을 연결한다.
	void Bind(APawn* Target)
	{
		Widget->BindAttributes(Target);
	}

	// 위젯의 GAS 이벤트 연결을 해제한다.
	void Unbind()
	{
		Widget->UnbindAttributes();
	}

	/**
     * 테스트 성공, 실패, 조기 반환 여부와 관계없이
     * 생성한 자원을 자동으로 정리한다.
     */
	~FPlayerVitalsFixture()
	{
		if (Widget.IsValid())
		{
			Widget->UnbindAttributes();

			// Fixture를 참조하는 람다가 남지 않도록 제거한다.
			Widget->VitalsTestObserver = nullptr;

			Widget.Reset();
		}

		if (World)
		{
			GrowthTest::DestroyTestWorld(World);
		}
	}
};

/**
 * 이미 체력이 감소한 플레이어에 위젯이 연결되더라도
 * 현재 체력과 최대 체력이 즉시 올바르게 전달되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FPlayerVitalsInitialSyncTest,
    "ProjectYakuza.Growth.Vitals.InitialSync",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerVitalsInitialSyncTest::RunTest(const FString& Parameters)
{
	FPlayerVitalsFixture Fixture;

	if (!Fixture.Initialize(*this))
	{
		return false;
	}

	// 위젯 연결 전에 이미 체력이 감소한 상황을 구성한다.
	Fixture.SetVitals(80.0f, 100.0f);

	Fixture.Bind(Fixture.Player);

	const auto& Result = Fixture.Observation;

	// 별도 피격 이벤트 없이 초기 체력이 전달돼야 한다.
	TestEqual(TEXT("Initial callback count"), Result.CallCount, 1);

	TestEqual(TEXT("Initial health"), Result.Health, 80.0f);

	TestEqual(TEXT("Initial max health"), Result.MaxHealth, 100.0f);

	TestTrue(TEXT("Initial health ratio"), FMath::IsNearlyEqual(Result.HealthRatio, 0.8f));

	TestTrue(TEXT("Initial sync flag"), Result.bInitialSync);

	AddInfo(FString::Printf(
	    TEXT("[Vitals InitialSync] Health=%.2f | MaxHealth=%.2f | Ratio=%.3f | Calls=%d | Initial=%s"),
	    Result.Health,
	    Result.MaxHealth,
	    Result.HealthRatio,
	    Result.CallCount,
	    Result.bInitialSync ? TEXT("True") : TEXT("False")));

	return !HasAnyErrors();
}

/**
 * GAS의 현재 체력이 감소하거나 회복될 때
 * 위젯에 최신 값이 한 번씩 전달되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FPlayerVitalsHealthChangedTest,
    "ProjectYakuza.Growth.Vitals.HealthChanged",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerVitalsHealthChangedTest::RunTest(const FString& Parameters)
{
	FPlayerVitalsFixture Fixture;

	if (!Fixture.Initialize(*this))
	{
		return false;
	}

	Fixture.SetVitals(100.0f, 100.0f);
	Fixture.Bind(Fixture.Player);

	const auto& Result = Fixture.Observation;

	TestEqual(TEXT("Initial callback count"), Result.CallCount, 1);

	// 몬스터에게 피해를 받아 체력이 감소한 상황을 구성한다.
	Fixture.ASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(), 60.0f);

	TestEqual(TEXT("Damage callback count"), Result.CallCount, 2);

	TestEqual(TEXT("Damaged health"), Result.Health, 60.0f);

	TestEqual(TEXT("Unchanged max health"), Result.MaxHealth, 100.0f);

	TestTrue(TEXT("Damaged health ratio"), FMath::IsNearlyEqual(Result.HealthRatio, 0.6f));

	TestFalse(TEXT("Damage is not initial sync"), Result.bInitialSync);

	// 체력 회복 효과가 적용된 상황을 구성한다.
	Fixture.ASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(), 80.0f);

	TestEqual(TEXT("Heal callback count"), Result.CallCount, 3);

	TestEqual(TEXT("Recovered health"), Result.Health, 80.0f);

	TestTrue(TEXT("Recovered health ratio"), FMath::IsNearlyEqual(Result.HealthRatio, 0.8f));

	TestFalse(TEXT("Heal is not initial sync"), Result.bInitialSync);

	AddInfo(FString::Printf(
	    TEXT("[Vitals HealthChanged] Damage=60 | Recovered=%.2f | Ratio=%.3f | Calls=%d"),
	    Result.Health,
	    Result.HealthRatio,
	    Result.CallCount));

	return !HasAnyErrors();
}

/**
 * 최대 체력만 변경되더라도 현재 체력과 체력 비율이
 * 올바르게 갱신되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FPlayerVitalsMaxHealthChangedTest,
    "ProjectYakuza.Growth.Vitals.MaxHealthChanged",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerVitalsMaxHealthChangedTest::RunTest(const FString& Parameters)
{
	FPlayerVitalsFixture Fixture;

	if (!Fixture.Initialize(*this))
	{
		return false;
	}

	Fixture.SetVitals(100.0f, 100.0f);
	Fixture.Bind(Fixture.Player);

	const auto& Result = Fixture.Observation;

	TestEqual(TEXT("Initial callback count"), Result.CallCount, 1);

	// 복합 장갑으로 최대 체력이 20 증가한 상황을 구성한다.
	Fixture.ASC->SetNumericAttributeBase(UBaseAttributeSet::GetMaxHealthAttribute(), 120.0f);

	const float ExpectedRatio = 100.0f / 120.0f;

	// 최대 체력 변경 이벤트도 위젯에 전달돼야 한다.
	TestEqual(TEXT("Max health callback count"), Result.CallCount, 2);

	TestEqual(TEXT("Preserved current health"), Result.Health, 100.0f);

	TestEqual(TEXT("Increased max health"), Result.MaxHealth, 120.0f);

	TestTrue(TEXT("Updated health ratio"), FMath::IsNearlyEqual(Result.HealthRatio, ExpectedRatio));

	TestFalse(TEXT("Max health change is not initial sync"), Result.bInitialSync);

	AddInfo(FString::Printf(
	    TEXT("[Vitals MaxHealthChanged] Health=%.2f | MaxHealth=%.2f | Ratio=%.4f | Calls=%d"),
	    Result.Health,
	    Result.MaxHealth,
	    Result.HealthRatio,
	    Result.CallCount));

	return !HasAnyErrors();
}

/**
 * 동일한 플레이어에 반복 연결해도 이벤트가 중복 등록되지 않고,
 * 플레이어 교체 후 이전 ASC의 변경 이벤트가 차단되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FPlayerVitalsRebindTest,
    "ProjectYakuza.Growth.Vitals.Rebind",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerVitalsRebindTest::RunTest(const FString& Parameters)
{
	FPlayerVitalsFixture Fixture;

	if (!Fixture.Initialize(*this))
	{
		return false;
	}

	Fixture.SetVitals(100.0f, 100.0f);

	const auto& Result = Fixture.Observation;

	// 동일한 플레이어에 두 번 연결한다.
	// 각 연결은 현재 체력의 초기 동기화를 수행한다.
	Fixture.Bind(Fixture.Player);
	Fixture.Bind(Fixture.Player);

	TestEqual(TEXT("Two initial syncs"), Result.CallCount, 2);

	// 이벤트가 중복 등록됐다면 호출 횟수가 4가 된다.
	Fixture.ASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(), 70.0f);

	TestEqual(TEXT("No duplicate health callback"), Result.CallCount, 3);

	TestEqual(TEXT("Player A health"), Result.Health, 70.0f);

	// 기존 캐릭터와 겹치지 않는 위치에 두 번째 플레이어를 생성한다.
	AProjectYakuzaCharacter* SecondPlayer =
	    PlayerVitalsTest::SpawnPlayer(Fixture.World, FVector(1000.0f, 0.0f, 0.0f));

	if (!TestNotNull(TEXT("Second player"), SecondPlayer))
	{
		return false;
	}

	UAbilitySystemComponent* SecondASC = SecondPlayer->GetAbilitySystemComponent();

	if (!TestNotNull(TEXT("Second player ASC"), SecondASC))
	{
		return false;
	}

	// 두 플레이어의 ASC가 서로 다른 객체인지 확인한다.
	if (!TestTrue(TEXT("Independent ability systems"), SecondASC != Fixture.ASC))
	{
		return false;
	}

	SecondASC->SetNumericAttributeBase(UBaseAttributeSet::GetMaxHealthAttribute(), 200.0f);

	SecondASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(), 150.0f);

	// 위젯을 두 번째 플레이어에 연결한다.
	Fixture.Bind(SecondPlayer);

	TestEqual(TEXT("Player B initial sync"), Result.CallCount, 4);

	TestEqual(TEXT("Player B health"), Result.Health, 150.0f);

	TestEqual(TEXT("Player B max health"), Result.MaxHealth, 200.0f);

	TestTrue(TEXT("Player B initial ratio"), FMath::IsNearlyEqual(Result.HealthRatio, 0.75f));

	TestTrue(TEXT("Rebind initial sync flag"), Result.bInitialSync);

	// 이전 플레이어의 체력과 최대 체력을 모두 변경한다.
	Fixture.ASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(), 20.0f);

	Fixture.ASC->SetNumericAttributeBase(UBaseAttributeSet::GetMaxHealthAttribute(), 150.0f);

	// 이전 ASC의 이벤트는 더 이상 전달되면 안 된다.
	TestEqual(TEXT("Previous ASC callbacks blocked"), Result.CallCount, 4);

	TestEqual(TEXT("Player B health preserved"), Result.Health, 150.0f);

	// 현재 연결된 플레이어의 피격 이벤트는 정상적으로 전달돼야 한다.
	SecondASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(), 100.0f);

	TestEqual(TEXT("Player B damage callback"), Result.CallCount, 5);

	TestEqual(TEXT("Player B damaged health"), Result.Health, 100.0f);

	TestTrue(TEXT("Player B damaged ratio"), FMath::IsNearlyEqual(Result.HealthRatio, 0.5f));

	TestFalse(TEXT("Player B damage is not initial sync"), Result.bInitialSync);

	AddInfo(FString::Printf(
	    TEXT("[Vitals Rebind] Health=%.2f | MaxHealth=%.2f | Ratio=%.3f | Calls=%d"),
	    Result.Health,
	    Result.MaxHealth,
	    Result.HealthRatio,
	    Result.CallCount));

	return !HasAnyErrors();
}

/**
 * 위젯과 ASC의 연결을 해제한 뒤에는
 * 현재 체력과 최대 체력 변경 이벤트가 전달되지 않는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
    FPlayerVitalsUnbindTest,
    "ProjectYakuza.Growth.Vitals.Unbind",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPlayerVitalsUnbindTest::RunTest(const FString& Parameters)
{
	FPlayerVitalsFixture Fixture;

	if (!Fixture.Initialize(*this))
	{
		return false;
	}

	Fixture.SetVitals(80.0f, 100.0f);
	Fixture.Bind(Fixture.Player);

	const auto& Result = Fixture.Observation;

	TestEqual(TEXT("Initial callback count"), Result.CallCount, 1);

	// 해제 전 표시 정보를 별도로 보관한다.
	const PlayerVitalsTest::FObservation BeforeUnbind = Result;

	// 중복 해제 상황에서도 안전하게 처리돼야 한다.
	Fixture.Unbind();
	Fixture.Unbind();

	// 연결이 해제된 플레이어의 실제 GAS 값은 계속 변경한다.
	Fixture.ASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(), 30.0f);

	Fixture.ASC->SetNumericAttributeBase(UBaseAttributeSet::GetMaxHealthAttribute(), 150.0f);

	// GAS 값 자체가 실제로 변경됐는지 확인한다.
	TestEqual(
	    TEXT("Actual ASC health changed"),
	    Fixture.ASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute()),
	    30.0f);

	TestEqual(
	    TEXT("Actual ASC max health changed"),
	    Fixture.ASC->GetNumericAttribute(UBaseAttributeSet::GetMaxHealthAttribute()),
	    150.0f);

	// 위젯에는 추가 이벤트가 전달되면 안 된다.
	TestEqual(TEXT("No callbacks after unbind"), Result.CallCount, BeforeUnbind.CallCount);

	TestEqual(TEXT("Observed health preserved"), Result.Health, BeforeUnbind.Health);

	TestEqual(TEXT("Observed max health preserved"), Result.MaxHealth, BeforeUnbind.MaxHealth);

	TestEqual(TEXT("Observed ratio preserved"), Result.HealthRatio, BeforeUnbind.HealthRatio);

	// 이벤트 구독 자체가 해제됐는지도 확인한다.
	TestFalse(
	    TEXT("Health delegate removed"),
	    Fixture.ASC->GetGameplayAttributeValueChangeDelegate(UBaseAttributeSet::GetHealthAttribute())
	        .IsBoundToObject(Fixture.Widget.Get()));

	TestFalse(
	    TEXT("Max health delegate removed"),
	    Fixture.ASC->GetGameplayAttributeValueChangeDelegate(UBaseAttributeSet::GetMaxHealthAttribute())
	        .IsBoundToObject(Fixture.Widget.Get()));

	AddInfo(FString::Printf(
	    TEXT("[Vitals Unbind] CallsBefore=%d | CallsAfter=%d | Health=%.2f | MaxHealth=%.2f"),
	    BeforeUnbind.CallCount,
	    Result.CallCount,
	    Result.Health,
	    Result.MaxHealth));

	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS
