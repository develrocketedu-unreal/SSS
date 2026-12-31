#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "WeaponModTestContext.h"
#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"
#include "Growth/GrowthComponent.h"
#include "Growth/WeaponModTypes.h"
#include "AbilitySystem/Abilities/GA_BasicFire.h"
#include "Engine/DataTable.h"
#include <limits>

#include "Tests/Growth/Shared/GrowthTestHelpers.h"
#include "Tests/Growth/Shared/GrowthTestCharacter.h"
#include "Character/ProjectYakuzaCharacter.h"
#include "Character/EnemyCharacter.h"
#include "Combat/Targeting/TargetingComponent.h"
#include "Combat/Projectile/ProjectileSubsystem.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "GameplayAbilitySpec.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "TimerManager.h"

/**
 * 실제 플레이어와 GAS 기본 공격을 이용하는 통합 테스트 환경.
 *
 * 개별 테스트마다 독립적인 World를 구성하여
 * 이전 테스트의 타이머와 델리게이트가 남지 않도록 한다.
 */
struct FBasicFireRangeTestContext
{
	UWorld* World = nullptr;

	AProjectYakuzaCharacter* Player = nullptr;
	APlayerController* Controller = nullptr;

	UAbilitySystemComponent* ASC = nullptr;
	UGrowthComponent* Growth = nullptr;
	UTargetingComponent* Targeting = nullptr;
	UProjectileSubsystem* Projectiles = nullptr;

	UGA_BasicFire* Ability = nullptr;

	// 실제 게임의 BP 설정과 무관하게 검증할 기준 수치.
	static constexpr float BaseRange = 1500.0f;

	/**
	 * 기존 성장 테스트 캐릭터를 생성하고
	 * 실제 로컬 플레이어 조작 환경을 구성한다.
	 */
	bool Initialize(FAutomationTestBase& Test)
	{
		World = GrowthTest::CreateTestWorld();

		if (!Test.TestNotNull(TEXT("테스트 World 생성"), World))
		{
			return false;
		}

		FActorSpawnParameters SpawnParams;

		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		// UI 생성 로직이 없는 테스트 전용 플레이어를 생성한다.
		// 실제 플레이어의 GAS 및 타기팅 구현은 그대로 사용한다.
		Player = World->SpawnActor<AGrowthTestCharacter>(FVector(0.0, 0.0, 100.0),
			FRotator::ZeroRotator, SpawnParams);

		if (!Test.TestNotNull(TEXT("플레이어 생성"), Player))
		{
			return false;
		}

		// 기본 공격 GA의 로컬 플레이어 조건을 만족시키기 위해
		// 실제 PlayerController로 캐릭터를 소유한다.
		Controller = World->SpawnActor<APlayerController>();

		if (!Test.TestNotNull(TEXT("플레이어 컨트롤러 생성"), Controller))
		{
			return false;
		}

		// 독립적인 자동화 테스트 World에는 실제 LocalPlayer가 없으므로
		// 기존 AbilityTask 테스트와 동일하게 로컬 컨트롤러로 지정한다.
		Controller->SetAsLocalPlayerController();

		// 실제 플레이어 소유 관계를 구성한다.
		Controller->Possess(Player);

		if (!Test.TestTrue(TEXT("로컬 플레이어 소유 확인"), Player->IsLocallyControlled()))
		{
			return false;
		}

		// 캐릭터가 이미 보유한 실제 컴포넌트를 조회한다.
		ASC = Player->GetAbilitySystemComponent();
		Growth = Player->FindComponentByClass<UGrowthComponent>();
		Targeting = Player->GetTargetingComponent();
		Projectiles = World->GetSubsystem<UProjectileSubsystem>();

		if (!Test.TestNotNull(TEXT("ASC 확인"), ASC)
			|| !Test.TestNotNull(TEXT("GrowthComponent 확인"), Growth)
			|| !Test.TestNotNull(TEXT("TargetingComponent 확인"), Targeting)
			|| !Test.TestNotNull(TEXT("ProjectileSubsystem 확인"), Projectiles))
		{
			return false;
		}

		// 테스트 시작 전 기존 자동 공격 상태를 초기화한다.
		Player->StopAutoAttack();

		// 소유자가 변경된 이후 최신 GAS ActorInfo를 사용한다.
		ASC->InitAbilityActorInfo(Player, Player);

		// 기본 공격 활성화에 필요한 생존 및 공격속도 조건을 구성한다.
		ASC->SetNumericAttributeBase(UBaseAttributeSet::GetMaxHealthAttribute(), 100.0f);

		ASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(), 100.0f);

		ASC->SetNumericAttributeBase(UBaseAttributeSet::GetAttackSpeedAttribute(), 1.0f);

		// 실제 플레이어 기본 공격 GA를 조회한다.
		UClass* AbilityClass = LoadClass<UGA_BasicFire>(
			nullptr,
			TEXT("/Game/Game/AbilitySystem/Abilities/GA_BasicFire_Player.GA_BasicFire_Player_C"));

		if (!Test.TestNotNull(TEXT("기본 공격 GA 로드"), AbilityClass))
		{
			return false;
		}

		FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromClass(AbilityClass);

		// 기존 지급된 Ability가 있다면 재사용한다.
		// 테스트 캐릭터에 없는 경우에만 추가 지급한다.
		if (!Spec)
		{
			const FGameplayAbilitySpecHandle Handle =
				ASC->GiveAbility(FGameplayAbilitySpec(AbilityClass, 1, INDEX_NONE, Player));

			Spec = ASC->FindAbilitySpecFromHandle(Handle);
		}

		if (!Test.TestNotNull(TEXT("기본 공격 Spec 확인"), Spec))
		{
			return false;
		}

		// GA_BasicFire는 InstancedPerActor 정책을 사용한다.
		Ability = Cast<UGA_BasicFire>(Spec->GetPrimaryInstance());

		if (!Test.TestNotNull(TEXT("기본 공격 인스턴스 확인"), Ability))
		{
			return false;
		}

		// 테스트마다 동일한 거리와 발사 조건을 사용한다.
		// 테스트용 GA 인스턴스에만 기준 발사 수치를 적용한다.
		Ability->TargetSearchRadius = BaseRange;
		Ability->ProjectileSpeed = 1800.0f;
		Ability->ProjectileLifeTime = 2.0f;
		Ability->ProjectileCollisionRadius = 8.0f;

		// 장애물 판정이 사거리 검증에 영향을 주지 않도록 분리한다.
		Ability->bRequireClearShot = false;

		// 단일 탄환과 기본 사거리 상태에서 시작한다.
		FWeaponModTestContext::SetCachedMods(*Growth, FWeaponMods{});

		return true;
	}

	/**
	 * 무기 개조 캐시 변경과 이벤트 전달을 재현한다.
	 *
	 * 증강 선택 및 캐시 구축 자체는 기존 자동화 테스트에서
	 * 검증하므로 여기서는 변경 이후 전투 시스템 반응을 검증한다.
	 */
	void ApplyRangeMultiplier(float Multiplier)
	{
		FWeaponMods Mods = Growth->GetWeaponMods();

		Mods.RangeMultiplier = Multiplier;

		// 기존 테스트용 캐시 설정 헬퍼를 재사용한다.
		FWeaponModTestContext::SetCachedMods(*Growth, Mods);

		// 실제 증강 선택 성공 시 발생하는 이벤트를 전달한다.
		Growth->OnWeaponModsChanged.Broadcast();
	}

	/**
	 * 현재 기본 공격 인스턴스가 등록한 델리게이트 수를 확인한다.
	 *
	 * 원본 델리게이트를 변경하지 않도록 복사본에서 검사한다.
	 */
	int32 GetBindingCount() const
	{
		if (!IsValid(Growth) || !IsValid(Ability))
		{
			return INDEX_NONE;
		}

		// 실제 이벤트 등록 상태에 영향을 주지 않는 복사본이다.
		FOnWeaponModsChanged Snapshot = Growth->OnWeaponModsChanged;

		// 해당 객체에 등록된 델리게이트를 복사본에서 제거하며
		// 제거된 항목 수를 반환한다.
		return Snapshot.RemoveAll(Ability);
	}

	/**
	 * 기본 공격 종료 이후 이벤트 관련 상태가 정리됐는지 확인한다.
	 */
	bool IsBindingCleared() const
	{
		return IsValid(Ability)
			&& !Ability->WeaponModsChangedHandle.IsValid()
			&& !Ability->BoundGrowth.IsValid();
	}

	/**
	 * 현재 기본 공격 타이머 핸들을 조회한다.
	 */
	FTimerHandle GetAttackTimerHandle() const
	{
		return Ability->AttackTimerHandle;
	}

	/**
	 * 다음 기본 공격까지 남은 시간을 조회한다.
	 */
	float GetAttackRemainingTime() const
	{
		return World->GetTimerManager().GetTimerRemaining(Ability->AttackTimerHandle);
	}

	/**
	 * 기본 공격과 플레이어 소유 관계를 정리하고
	 * 기존 테스트 월드 종료 헬퍼를 호출한다.
	 */
	void Cleanup()
	{
		if (IsValid(Player))
		{
			Player->StopAutoAttack();
		}

		if (IsValid(Controller))
		{
			Controller->UnPossess();
		}

		if (World)
		{
			GrowthTest::DestroyTestWorld(World);
		}

		World = nullptr;
		Player = nullptr;
		Controller = nullptr;
		ASC = nullptr;
		Growth = nullptr;
		Targeting = nullptr;
		Projectiles = nullptr;
		Ability = nullptr;
	}
};

/**
 * 무기 개조 사거리 배율과 투사체 최대 이동 거리를 고려한
 * 기본 공격의 최종 탐색 반경을 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireSearchRadiusTest, "ProjectYakuza.Growth.BasicFire.SearchRadius",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireSearchRadiusTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;
	int32 CaseCount = 0;

	// 기본 탐색 반경과 투사체 이동 거리가 서로 다른 상황을 검증한다.
	struct FRangeCase
	{
		const TCHAR* Name;
		float SearchRadius;
		float TravelDistance;
		float Multiplier;
		float ExpectedRadius;
	};

	const FRangeCase Cases[] =
	{
		{ TEXT("기본 사거리"),
			1500.0f, 3600.0f, 1.0f, 1500.0f },

		{ TEXT("사거리 증가"),
			1500.0f, 3600.0f, 1.5f, 2250.0f },

		{ TEXT("사거리 감소"),
			1500.0f, 3600.0f, 0.5f, 750.0f },

		{ TEXT("투사체 이동 거리 제한"),
			5000.0f, 3600.0f, 1.0f, 3600.0f },

		{ TEXT("증강 적용 후 이동 거리 제한"),
			5000.0f, 3600.0f, 1.5f, 5400.0f },

		{ TEXT("탐색 거리와 이동 거리 동일"),
			1500.0f, 1500.0f, 2.0f, 3000.0f }
	};

	for (const FRangeCase& Case : Cases)
	{
		++CaseCount;

		FWeaponMods Mods;
		Mods.RangeMultiplier = Case.Multiplier;

		float Result = 0.0f;

		const FString Label(Case.Name);

		// 실제 기본 공격에서 사용하는 탐색 반경 계산 함수를 호출한다.
		const bool bSuccess =
			UGA_BasicFire::TryCalculateSearchRadius(Mods, Case.SearchRadius, Case.TravelDistance, Result);

		bPassed &= TestTrue(Label + TEXT(" - 계산 성공"), bSuccess);

		// 사거리 배율 적용과 최대 이동 거리 제한을 함께 확인한다.
		bPassed &= TestTrue(Label + TEXT(" - 최종 탐색 반경 일치"),
			FMath::IsNearlyEqual(Result, Case.ExpectedRadius, 0.001f));
	}

	AddInfo(FString::Printf(TEXT("[BasicFire SearchRadius] Cases=%d | Passed=%s"),
		CaseCount, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 잘못된 탐색 반경과 이동 거리 및 사거리 배율을 차단하고
 * 실패 시 기존 출력값을 유지하는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FBasicFireSearchRadiusInvalidTest,
	"ProjectYakuza.Growth.BasicFire.SearchRadiusInvalid",
	EAutomationTestFlags::EditorContext |
	EAutomationTestFlags::ProductFilter)

bool FBasicFireSearchRadiusInvalidTest::RunTest(
	const FString& Parameters)
{
	bool bPassed = true;
	int32 CaseCount = 0;

	constexpr float OriginalRadius = 1234.0f;

	const float NaN = std::numeric_limits<float>::quiet_NaN();
	const float Infinity = std::numeric_limits<float>::infinity();
	const float MaxValue = std::numeric_limits<float>::max();

	struct FInvalidRangeCase
	{
		const TCHAR* Name;
		float SearchRadius;
		float TravelDistance;
		float Multiplier;
	};

	const FInvalidRangeCase Cases[] =
	{
		{ TEXT("탐색 반경 0"), 0.0f, 3600.0f, 1.0f },
		{ TEXT("탐색 반경 음수"), -1.0f, 3600.0f, 1.0f },
		{ TEXT("탐색 반경 NaN"), NaN, 3600.0f, 1.0f },

		{ TEXT("이동 거리 0"), 1500.0f, 0.0f, 1.0f },
		{ TEXT("이동 거리 음수"), 1500.0f, -1.0f, 1.0f },
		{ TEXT("이동 거리 무한대"), 1500.0f, Infinity, 1.0f },

		{ TEXT("사거리 배율 0"), 1500.0f, 3600.0f, 0.0f },
		{ TEXT("사거리 배율 음수"), 1500.0f, 3600.0f, -1.0f },
		{ TEXT("사거리 배율 NaN"), 1500.0f, 3600.0f, NaN },

		{ TEXT("탐색 반경 오버플로"), MaxValue, 3600.0f, 2.0f },
		{ TEXT("이동 거리 오버플로"), 1500.0f, MaxValue, 2.0f }
	};

	for (const FInvalidRangeCase& Case : Cases)
	{
		++CaseCount;

		FWeaponMods Mods;
		Mods.RangeMultiplier = Case.Multiplier;

		float Result = OriginalRadius;

		const FString Label(Case.Name);

		bPassed &= TestFalse(Label + TEXT(" - 계산 실패"),
			UGA_BasicFire::TryCalculateSearchRadius(Mods, Case.SearchRadius, Case.TravelDistance, Result));

		// 첫 번째 계산이 성공하고 두 번째 계산이 실패하더라도
		// 기존 탐색 반경이 변경되면 안 된다.
		bPassed &= TestEqual(Label + TEXT(" - 출력값 보존"), Result, OriginalRadius);
	}

	AddInfo(FString::Printf(TEXT("[BasicFire SearchRadiusInvalid] Cases=%d | Passed=%s"),
		CaseCount, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 실제 무기 개조 증강 선택 성공 시 변경 이벤트가 정확히
 * 한 번 전달되고 최신 캐시를 조회할 수 있는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireWeaponModsChangedTest, "ProjectYakuza.Growth.BasicFire.WeaponModsChanged",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireWeaponModsChangedTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	FWeaponModTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("무기 개조 테스트 환경 생성"), Context.InitializeWeaponTest()))
	{
		return false;
	}

	UGrowthComponent* Growth = Context.Growth;

	if (!TestNotNull(TEXT("성장 컴포넌트 확인"), Growth))
	{
		return false;
	}

	// 실제 게임 데이터에 영향을 주지 않는 임시 사거리 증강을 구성한다.
	const FName RangeId(TEXT("TestRangeBoost"));
	const FName RangeRowName(TEXT("RangeBoost"));

	FWeaponModRow RangeRow;
	RangeRow.RangeMultiplier.Value = 1.5f;

	Context.WeaponTable->AddRow(RangeRowName, RangeRow);
	Context.AddWeaponAugment(RangeId, RangeRowName);

	int32 EventCount = 0;
	float ObservedMultiplier = 0.0f;

	// 이벤트가 전달되는 시점에 최신 캐시가 이미 적용됐는지 확인한다.
	const FDelegateHandle Handle =
		Growth->OnWeaponModsChanged.AddLambda([&EventCount, &ObservedMultiplier, Growth]()
			{
				++EventCount;

				ObservedMultiplier = Growth->GetWeaponMods().RangeMultiplier;
			});

	// 테스트 종료 전에 반드시 등록한 이벤트를 해제한다.
	ON_SCOPE_EXIT
	{
		if (IsValid(Growth))
		{
			Growth->OnWeaponModsChanged.Remove(Handle);
		}
	};

	// 실제 증강 선택 경로를 사용한다.
	Context.PrepareSelection(RangeId);

	bPassed &= TestTrue(TEXT("사거리 증강 선택 성공"), Growth->TrySelectAugment(RangeId));

	bPassed &= TestEqual(TEXT("증강 변경 이벤트 정확히 1회"), EventCount, 1);

	bPassed &= TestEqual(TEXT("이벤트 수신 시 최신 사거리 배율 확인"), ObservedMultiplier, 1.5f);

	AddInfo(FString::Printf(TEXT("[WeaponModsChanged] Events=%d | Range=%.2f | Passed=%s"),
		EventCount, ObservedMultiplier, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 선택 후보에 없는 증강을 선택하거나 선택권을 재사용할 때
 * 무기 개조 변경 이벤트가 발생하지 않는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(
	FBasicFireWeaponModsRejectedTest,
	"ProjectYakuza.Growth.BasicFire.WeaponModsRejected",
	EAutomationTestFlags::EditorContext |
	EAutomationTestFlags::ProductFilter)

bool FBasicFireWeaponModsRejectedTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	FWeaponModTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("무기 개조 테스트 환경 생성"), Context.InitializeWeaponTest()))
	{
		return false;
	}

	UGrowthComponent* Growth = Context.Growth;

	if (!TestNotNull(TEXT("성장 컴포넌트 확인"), Growth))
	{
		return false;
	}

	int32 EventCount = 0;

	const FDelegateHandle Handle =
		Growth->OnWeaponModsChanged.AddLambda([&EventCount]() { ++EventCount; });

	ON_SCOPE_EXIT
	{
		if (IsValid(Growth))
		{
			Growth->OnWeaponModsChanged.Remove(Handle);
		}
	};

	Context.PrepareSelection(Context.MultiId);

	// 테이블에는 존재하지만 현재 선택 후보에 없는 증강이다.
	bPassed &= TestFalse(TEXT("후보에 없는 증강 선택 차단"), Growth->TrySelectAugment(Context.PierceId));

	bPassed &= TestEqual(TEXT("선택 실패 시 이벤트 미발생"), EventCount, 0);

	// 실패 이후에도 정상적인 선택은 가능해야 한다.
	bPassed &= TestTrue(TEXT("정상 무기 개조 선택 성공"), Growth->TrySelectAugment(Context.MultiId));

	bPassed &= TestEqual(TEXT("정상 선택 시 이벤트 1회"), EventCount, 1);

	// 이미 소모한 선택권으로 동일한 증강을 다시 선택한다.
	bPassed &= TestFalse(TEXT("선택권 중복 사용 차단"), Growth->TrySelectAugment(Context.MultiId));

	bPassed &= TestEqual(TEXT("중복 선택 시 추가 이벤트 미발생"), EventCount, 1);

	AddInfo(FString::Printf(TEXT("[WeaponModsRejected] Events=%d | Passed=%s"),
		EventCount, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireTargetRangeUpdateTest, "ProjectYakuza.Growth.BasicFire.TargetRangeUpdate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireTargetRangeUpdateTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	FBasicFireRangeTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!Context.Initialize(*this))
	{
		return false;
	}

	// 기본 탐색 범위 밖이지만 1.5배 증가 시 포함되는 위치.
	const FVector EnemyLocation = Context.Player->GetActorLocation() + FVector(2000.0, 0.0, 0.0);

	AEnemyCharacter* Enemy = GrowthTest::SpawnEnemy(Context.World, EnemyLocation);

	if (!TestNotNull(TEXT("테스트 적 생성"), Enemy))
	{
		return false;
	}

	if (!TestTrue(TEXT("기본 공격 활성화"), Context.Player->StartAutoAttack()))
	{
		return false;
	}

	bPassed &= TestTrue(TEXT("실제 기본 공격 GA 활성 상태"), Context.Ability->IsActive());

	// 기본 1500 범위에서는 2000 거리의 적을 탐색할 수 없다.
	bPassed &= TestNull(TEXT("기본 사거리 밖 대상 제외"), Context.Targeting->GetCurrentTarget());

	// 사거리 증가 이벤트 직후 대상이 획득되어야 한다.
	Context.ApplyRangeMultiplier(1.5f);

	bPassed &= TestTrue(TEXT("사거리 증가 직후 대상 획득"), Context.Targeting->GetCurrentTarget() == Enemy);

	// 사거리가 감소하면 기존 대상도 즉시 해제되어야 한다.
	Context.ApplyRangeMultiplier(0.5f);

	bPassed &= TestNull(TEXT("사거리 감소 직후 대상 해제"), Context.Targeting->GetCurrentTarget());

	// 재증가 시 다시 정상적으로 획득할 수 있어야 한다.
	Context.ApplyRangeMultiplier(1.5f);

	bPassed &= TestTrue(TEXT("사거리 재증가 후 대상 재획득"), Context.Targeting->GetCurrentTarget() == Enemy);

	AddInfo(FString::Printf(
		TEXT("[TargetRangeUpdate] Base=1500 | Target=2000 | Boosted=2250 | Passed=%s"),
		bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireDuplicateBindingTest, "ProjectYakuza.Growth.BasicFire.DuplicateBinding",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireDuplicateBindingTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	FBasicFireRangeTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!Context.Initialize(*this))
	{
		return false;
	}

	constexpr int32 RepeatCount = 100;

	int32 Completed = 0;
	int32 MaxBindings = 0;
	int32 DuplicateCount = 0;
	int32 RemainingBindings = 0;

	for (int32 Index = 0; Index < RepeatCount; ++Index)
	{
		if (!TestTrue(TEXT("반복 기본 공격 활성화"), Context.Player->StartAutoAttack()))
		{
			return false;
		}

		if (!TestTrue(TEXT("기본 공격 활성 상태 확인"), Context.Ability->IsActive()))
		{
			return false;
		}

		const int32 ActiveCount = Context.GetBindingCount();

		MaxBindings = FMath::Max(MaxBindings, ActiveCount);

		if (ActiveCount > 1)
		{
			++DuplicateCount;
		}

		bPassed &= TestEqual(TEXT("활성화 시 이벤트 등록 1개"), ActiveCount, 1);

		// 반복적인 개조 변경으로 등록 수가 증가하지 않아야 한다.
		Context.ApplyRangeMultiplier(1.5f);
		Context.ApplyRangeMultiplier(1.0f);

		bPassed &= TestEqual(TEXT("사거리 변경 이후 등록 수 유지"), Context.GetBindingCount(), 1);

		Context.Player->StopAutoAttack();

		RemainingBindings = Context.GetBindingCount();

		bPassed &= TestEqual(TEXT("종료 이후 이벤트 등록 제거"), RemainingBindings, 0);

		bPassed &= TestTrue(TEXT("종료 이후 핸들 및 약한 참조 정리"), Context.IsBindingCleared());

		++Completed;
	}

	bPassed &= TestEqual(TEXT("전체 반복 횟수"), Completed, RepeatCount);

	bPassed &= TestEqual(TEXT("중복 등록 발생 횟수"), DuplicateCount, 0);

	AddInfo(FString::Printf(
		TEXT("[DuplicateBinding] Repeats=%d | MaxBindings=%d | Duplicates=%d | Remaining=%d | Passed=%s"),
		Completed, MaxBindings, DuplicateCount, RemainingBindings, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireNoExtraShotTest, "ProjectYakuza.Growth.BasicFire.NoExtraShot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireNoExtraShotTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	FBasicFireRangeTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!Context.Initialize(*this))
	{
		return false;
	}

	// 기본 탐색 반경 안에 적을 배치하여 실제 발사를 유도한다.
	const FVector EnemyLocation = Context.Player->GetActorLocation() + FVector(1000.0, 0.0, 0.0);

	AEnemyCharacter* Enemy = GrowthTest::SpawnEnemy(Context.World, EnemyLocation);

	if (!TestNotNull(TEXT("테스트 적 생성"), Enemy))
	{
		return false;
	}

	const int32 InitialCount = Context.Projectiles->GetActiveProjectileCount();

	if (!TestTrue(TEXT("기본 공격 활성화"), Context.Player->StartAutoAttack()))
	{
		return false;
	}

	if (!TestTrue(TEXT("실제 공격 대상 획득"), Context.Targeting->GetCurrentTarget() == Enemy))
	{
		return false;
	}

	const int32 Before = Context.Projectiles->GetActiveProjectileCount();

	// 기본 공격 자체가 발사되지 않아 테스트가 잘못 통과하는 것을 방지한다.
	if (!TestEqual(TEXT("최초 기본 공격 정확히 1발"), Before - InitialCount, 1))
	{
		return false;
	}

	const FTimerHandle OriginalTimer = Context.GetAttackTimerHandle();

	const float OriginalRemaining = Context.GetAttackRemainingTime();

	if (!TestTrue(TEXT("기본 공격 타이머 활성화"), OriginalTimer.IsValid() && OriginalRemaining > 0.0f))
	{
		return false;
	}

	constexpr int32 RepeatCount = 100;

	// World Tick 없이 이벤트만 전달한다.
	// 따라서 정상적인 공격 주기에 따른 추가 발사는 발생하지 않는다.
	for (int32 Index = 0; Index < RepeatCount; ++Index)
	{
		const float Multiplier = Index % 2 == 0 ? 1.5f : 1.0f;

		Context.ApplyRangeMultiplier(Multiplier);

		bPassed &= TestEqual(TEXT("사거리 변경 시 추가 발사 방지"),
			Context.Projectiles->GetActiveProjectileCount(), Before);

		bPassed &= TestTrue(TEXT("기존 공격 타이머 핸들 유지"), Context.GetAttackTimerHandle() == OriginalTimer);

		bPassed &= TestTrue(TEXT("기존 공격 타이머 잔여 시간 유지"),
			FMath::IsNearlyEqual(Context.GetAttackRemainingTime(), OriginalRemaining, 0.001f));
	}

	const int32 After = Context.Projectiles->GetActiveProjectileCount();

	AddInfo(FString::Printf(TEXT("[NoExtraShot] Changes=%d | Before=%d | After=%d | ExtraShots=%d | Passed=%s"),
		RepeatCount, Before, After, After - Before, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireBindingCleanupTest, "ProjectYakuza.Growth.BasicFire.BindingCleanup",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireBindingCleanupTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	FBasicFireRangeTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!Context.Initialize(*this))
	{
		return false;
	}

	if (!TestTrue(TEXT("기본 공격 활성화"), Context.Player->StartAutoAttack()))
	{
		return false;
	}

	bPassed &= TestEqual(TEXT("활성 상태의 이벤트 등록 수"), Context.GetBindingCount(), 1);

	const FTimerHandle PreviousTimer = Context.GetAttackTimerHandle();

	bPassed &= TestTrue(TEXT("종료 전 공격 타이머 존재"), Context.World->GetTimerManager().TimerExists(PreviousTimer));

	// 실제 캐릭터의 기본 공격 종료 경로를 사용한다.
	Context.Player->StopAutoAttack();

	bPassed &= TestFalse(TEXT("기본 공격 GA 비활성화"), Context.Ability->IsActive());

	bPassed &= TestEqual(TEXT("공격 종료 후 이벤트 구독 해제"), Context.GetBindingCount(), 0);

	bPassed &= TestTrue(TEXT("이벤트 핸들 및 성장 컴포넌트 참조 초기화"), Context.IsBindingCleared());

	bPassed &= TestFalse(TEXT("기존 공격 타이머 제거"), Context.World->GetTimerManager().TimerExists(PreviousTimer));

	const int32 Before = Context.Projectiles->GetActiveProjectileCount();

	// 종료 이후에도 증강 변경 이벤트가 발생할 수 있다.
	// 종료된 기본 공격이 다시 활성화되면 안 된다.
	Context.ApplyRangeMultiplier(2.0f);

	bPassed &= TestFalse(TEXT("종료 후 이벤트로 기본 공격 재활성화 방지"), Context.Ability->IsActive());

	bPassed &= TestEqual(TEXT("종료 후 델리게이트 재등록 방지"),
		Context.GetBindingCount(), 0);

	bPassed &= TestEqual(TEXT("종료 후 추가 투사체 생성 방지"),
		Context.Projectiles->GetActiveProjectileCount(), Before);

	AddInfo(FString::Printf(TEXT("[BindingCleanup] RemainingBindings=%d | Cleared=%s | Passed=%s"),
		Context.GetBindingCount(),
		Context.IsBindingCleared() ? TEXT("True") : TEXT("False"),
		bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

#endif