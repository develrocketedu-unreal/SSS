#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "ProjectilePierceTestHelpers.h"
#include "Misc/AutomationTest.h"
#include "Combat/Projectile/ProjectileTypes.h"
#include "Combat/Enemy/EnemyTarget.h"
#include "Character/EnemyCharacter.h"
#include "Engine/World.h"
#include "Combat/Enemy/MassEnemySubsystem.h"
#include "Combat/Enemy/EnemySimulationFragment.h"
#include "Tests/Growth/Shared/GrowthTestHelpers.h"
#include "Misc/ScopeExit.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "GameFramework/Actor.h"

// 실제 투사체 생성 및 Tick 기반 관통 통합 검증
#include "Combat/Projectile/ProjectileSubsystem.h"
#include "GameplayEffect.h"

/**
 * 실제 투사체 생성 및 Tick 실행을 통해
 * Mass와 GAS 적의 관통 피해 및 탄환 생명주기를 검증한다.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectilePierceIntegrationTest, "ProjectYakuza.Growth.ProjectilePierce.Integration",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

void FProjectilePierceIntegrationTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	const TCHAR* Cases[] =
	{
		TEXT("NormalProjectile"),
		TEXT("MassPierce"),
		TEXT("ActorPierce"),
		TEXT("MixedPierce"),
		TEXT("PierceLimit"),
		TEXT("DuplicateHit"),
		TEXT("Lifetime"),
		TEXT("Independent"),

		// 실제 관통 피해의 예외 상황 및 배열 안정성 검증
		TEXT("WallBlock"),
		TEXT("LethalHit"),
		TEXT("InvalidTarget"),
		TEXT("Reallocation")
	};

	for (const TCHAR* CaseName : Cases)
	{
		OutBeautifiedNames.Add(CaseName);
		OutTestCommands.Add(CaseName);
	}
}

bool FProjectilePierceIntegrationTest::RunTest(const FString& Parameters)
{
	using namespace ProjectilePierceTest;

	// 실제 게임 맵과 분리된 독립 테스트 월드를 생성한다.
	UWorld* World = GrowthTest::CreateTestWorld();

	if (!TestNotNull(TEXT("관통 통합 테스트 월드 생성"), World))
	{
		return false;
	}

	// 테스트 실패 시에도 월드 및 생성된 액터를 정리한다.
	ON_SCOPE_EXIT
	{
		GrowthTest::DestroyTestWorld(World);
	};

	// 실제 투사체 서브시스템을 사용한다.
	UProjectileSubsystem* Projectiles = World->GetSubsystem<UProjectileSubsystem>();

	if (!TestNotNull(TEXT("투사체 서브시스템 조회"), Projectiles))
	{
		return false;
	}

	if (!TestEqual(TEXT("초기 활성 투사체 수"), Projectiles->GetActiveProjectileCount(), 0))
	{
		return false;
	}

	// 기존 기본 공격 테스트와 동일한 방식으로
	// ASC를 보유한 발사자를 생성한다.
	AEnemyCharacter* Source = GrowthTest::SpawnEnemy(World, FVector(-500.0, 0.0, 100.0));

	if (!TestNotNull(TEXT("관통 테스트 발사자 생성"), Source))
	{
		return false;
	}

	if (!TestNotNull(TEXT("발사자 ASC 확인"), Source->GetAbilitySystemComponent()))
	{
		return false;
	}

	bool bPassed = true;

	// 모든 관통 테스트에서 동일한 기본 탄환 조건을 사용한다.
	FProjectileSpawnParams Params;

	Params.SourceActor = Source;

	Params.Position = FVector(0.0, 0.0, 100.0);
	Params.Direction = FVector::ForwardVector;

	Params.Speed = 1000.0f;
	Params.LifeTime = 5.0f;
	Params.CollisionRadius = 8.0f;
	Params.Damage = 20.0f;
	Params.PierceCount = 0;

	// 기존 기본 공격과 동일한 실제 피해 GameplayEffect를 사용한다.
	Params.DamageEffectClass = LoadClass<UGameplayEffect>(
		nullptr, TEXT("/Game/Game/AbilitySystem/Effects/GE_ProjectileDamage.GE_ProjectileDamage_C"));

	if (!TestNotNull(TEXT("투사체 피해 GameplayEffect 로드"), Params.DamageEffectClass.Get()))
	{
		return false;
	}

	// 테스트별로 지정한 관통 횟수와 탄환 개수를 적용한다.
	auto Fire = [&](int32 PierceCount, int32 Count = 1)
	{
		Params.PierceCount = PierceCount;

		for (int32 Index = 0; Index < Count; ++Index)
		{
			if (!TestTrue(TEXT("실제 투사체 생성"), Projectiles->SpawnProjectile(Params)))
			{
				return false;
			}
		}

		return TestEqual(TEXT("발사 직후 활성 투사체 수"), Projectiles->GetActiveProjectileCount(), Count);
	};

	// 실제 GAS AttributeSet에서 현재 체력을 조회한다.
	auto ExpectGasHealth = [&](AEnemyCharacter* Enemy, float ExpectedHealth)
	{
		if (!IsValid(Enemy))
		{
			AddError(TEXT("체력을 확인할 GAS 적이 유효하지 않습니다."));
			return false;
		}

		UAbilitySystemComponent* ASC =
			Enemy->GetAbilitySystemComponent();

		if (!IsValid(ASC))
		{
			AddError(TEXT("GAS 적의 ASC가 유효하지 않습니다."));
			return false;
		}

		const float ActualHealth = ASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute());

		return TestTrue(FString::Printf(TEXT("GAS 체력 검증 | Expected=%.2f | Actual=%.2f"),
				ExpectedHealth, ActualHealth), FMath::IsNearlyEqual(ActualHealth, ExpectedHealth, 0.01f));
	};

	// 실제 Mass 공간 Grid에서 대상의 Fragment 체력을 조회한다.
	auto ExpectMassHealth = [&](const FMassTestSetup& Setup, const FEnemyTarget& Target, float ExpectedHealth)
	{
		if (!IsValid(Setup.Mass))
		{
			AddError(TEXT("Mass 서브시스템이 유효하지 않습니다."));
			return false;
		}

		FVector Location;

		// 실제 활성 엔티티인지 다시 확인한다.
		if (!Setup.Mass->Location(Target, Location))
		{
			AddError(TEXT("Mass 적 위치 조회에 실패했습니다."));
			return false;
		}

		float ActualHealth = -1.0f;
		bool bFound = false;

		// 기존 Mass 조회 및 공간 Grid 순회 기능을 재사용한다.
		Setup.Mass->Visit(Location, Location, 1.0f,
			[&](FMassEntityHandle Entity, const FEnemySimulationFragment& Enemy)
			{
				if (Entity == Target.Entity)
				{
					ActualHealth = Enemy.Health;
					bFound = true;
				}
			});

		if (!TestTrue(TEXT("Mass 체력 Fragment 조회"), bFound))
		{
			return false;
		}

		return TestTrue(FString::Printf(TEXT("Mass 체력 검증 | Expected=%.2f | Actual=%.2f"), ExpectedHealth, ActualHealth),
			FMath::IsNearlyEqual(ActualHealth, ExpectedHealth, 0.01f));
	};

	// 실제 투사체 배열에 남은 탄환 수를 확인한다.
	auto ExpectProjectileCount = [&](int32 ExpectedCount)
	{
		return TestEqual(TEXT("잔여 활성 투사체 수"), Projectiles->GetActiveProjectileCount(), ExpectedCount);
	};

	// 관통 기능이 없는 기존 일반 탄환의 동작을 검증한다.
	if (Parameters == TEXT("NormalProjectile"))
	{
		AEnemyCharacter* First = SpawnGasEnemy(World, 200.0);
		AEnemyCharacter* Second = SpawnGasEnemy(World, 600.0);

		if (!TestTrue(TEXT("일반 탄환 대상 생성"), IsValid(First) && IsValid(Second)))
		{
			return false;
		}

		if (!Fire(0))
		{
			return false;
		}

		// 두 적을 모두 통과할 수 있는 거리만큼 이동시킨다.
		Projectiles->Tick(1.0f);

		// 첫 번째 대상만 피격되어야 한다.
		bPassed &= ExpectGasHealth(First, 80.0f);
		bPassed &= ExpectGasHealth(Second, 100.0f);

		bPassed &= ExpectProjectileCount(0);

		return bPassed;
	}

	// Mass 적에 대한 연속 관통 피해를 검증한다.
	if (Parameters == TEXT("MassPierce"))
	{
		FMassTestSetup Setup;

		if (!Setup.Initialize(*this, World))
		{
			return false;
		}

		const FEnemyTarget A = Setup.Spawn(200.0);
		const FEnemyTarget B = Setup.Spawn(400.0);
		const FEnemyTarget C = Setup.Spawn(600.0);
		const FEnemyTarget D = Setup.Spawn(800.0);

		if (!TestTrue(TEXT("Mass 관통 대상 4마리 생성"), A.IsSet() && B.IsSet() && C.IsSet() && D.IsSet()))
		{
			return false;
		}

		if (!Fire(2))
		{
			return false;
		}

		Projectiles->Tick(1.0f);

		// 관통 2회는 최초 피격을 포함하여 최대 3마리까지 적용한다.
		bPassed &= ExpectMassHealth(Setup, A, 80.0f);
		bPassed &= ExpectMassHealth(Setup, B, 80.0f);
		bPassed &= ExpectMassHealth(Setup, C, 80.0f);
		bPassed &= ExpectMassHealth(Setup, D, 100.0f);

		bPassed &= ExpectProjectileCount(0);

		return bPassed;
	}

	// 실제 GameplayEffect 적용을 통한 GAS 적 연속 관통 검증.
	if (Parameters == TEXT("ActorPierce"))
	{
		AEnemyCharacter* A = SpawnGasEnemy(World, 200.0);
		AEnemyCharacter* B = SpawnGasEnemy(World, 400.0);
		AEnemyCharacter* C = SpawnGasEnemy(World, 600.0);
		AEnemyCharacter* D = SpawnGasEnemy(World, 800.0);

		if (!TestTrue(TEXT("GAS 관통 대상 4마리 생성"), IsValid(A) && IsValid(B) && IsValid(C) && IsValid(D)))
		{
			return false;
		}

		if (!Fire(2))
		{
			return false;
		}

		Projectiles->Tick(1.0f);

		bPassed &= ExpectGasHealth(A, 80.0f);
		bPassed &= ExpectGasHealth(B, 80.0f);
		bPassed &= ExpectGasHealth(C, 80.0f);
		bPassed &= ExpectGasHealth(D, 100.0f);

		bPassed &= ExpectProjectileCount(0);

		return bPassed;
	}

	// 서로 다른 피해 처리 시스템을 사용하는 적이 섞여 있어도
	// 실제 충돌 거리 순서에 따라 관통 피해를 적용해야 한다.
	if (Parameters == TEXT("MixedPierce"))
	{
		FMassTestSetup Setup;

		if (!Setup.Initialize(*this, World))
		{
			return false;
		}

		const FEnemyTarget MassA = Setup.Spawn(200.0);
		AEnemyCharacter* GasB = SpawnGasEnemy(World, 400.0);

		const FEnemyTarget MassC = Setup.Spawn(600.0);
		AEnemyCharacter* GasD = SpawnGasEnemy(World, 800.0);

		if (!TestTrue(TEXT("혼합 관통 대상 생성"), MassA.IsSet() && IsValid(GasB) && MassC.IsSet() && IsValid(GasD)))
		{
			return false;
		}

		if (!Fire(1))
		{
			return false;
		}

		Projectiles->Tick(1.0f);

		// 가장 가까운 Mass 적과 그다음 GAS 적만 피격되어야 한다.
		bPassed &= ExpectMassHealth(Setup, MassA, 80.0f);
		bPassed &= ExpectGasHealth(GasB, 80.0f);

		bPassed &= ExpectMassHealth(Setup, MassC, 100.0f);
		bPassed &= ExpectGasHealth(GasD, 100.0f);

		bPassed &= ExpectProjectileCount(0);

		return bPassed;
	}

	// 마지막 관통 횟수를 사용한 이후에도
	// 다음 유효한 대상까지 탄환이 생존하는지 확인한다.
	if (Parameters == TEXT("PierceLimit"))
	{
		AEnemyCharacter* A = SpawnGasEnemy(World, 200.0);
		AEnemyCharacter* B = SpawnGasEnemy(World, 500.0);
		AEnemyCharacter* C = SpawnGasEnemy(World, 800.0);

		if (!TestTrue(TEXT("관통 횟수 제한 대상 생성"),
			IsValid(A) && IsValid(B) && IsValid(C)))
		{
			return false;
		}

		if (!Fire(1))
		{
			return false;
		}

		// X=300까지 이동하여 첫 번째 적을 관통한다.
		Projectiles->Tick(0.3f);

		bPassed &= ExpectGasHealth(A, 80.0f);
		bPassed &= ExpectGasHealth(B, 100.0f);
		bPassed &= ExpectProjectileCount(1);

		// X=600까지 진행 중 두 번째 적을 피격하고 소멸한다.
		Projectiles->Tick(0.3f);

		bPassed &= ExpectGasHealth(A, 80.0f);
		bPassed &= ExpectGasHealth(B, 80.0f);
		bPassed &= ExpectGasHealth(C, 100.0f);

		bPassed &= ExpectProjectileCount(0);

		// 추가 Tick에서도 소멸한 탄환은 피해를 발생시키지 않는다.
		Projectiles->Tick(0.5f);

		bPassed &= ExpectGasHealth(C, 100.0f);
		bPassed &= ExpectProjectileCount(0);

		return bPassed;
	}

	// 관통 횟수를 모두 소비한 탄환이 적 내부에 남아 있어도
	// 동일 대상에게 여러 프레임 동안 중복 피해를 주지 않아야 한다.
	if (Parameters == TEXT("DuplicateHit"))
	{
		AEnemyCharacter* First = SpawnGasEnemy(World, 200.0);
		AEnemyCharacter* Second = SpawnGasEnemy(World, 500.0);

		if (!TestTrue(TEXT("중복 피격 검증 대상 생성"), IsValid(First) && IsValid(Second)))
		{
			return false;
		}

		if (!Fire(1))
		{
			return false;
		}

		// 적 중심까지 이동하여 충돌체 내부에 탄환을 남긴다.
		Projectiles->Tick(0.2f);

		bPassed &= ExpectGasHealth(First, 80.0f);
		bPassed &= ExpectProjectileCount(1);

		// 매 프레임 5cm씩 이동하며 기존 적과 겹치는 상황을 유지한다.
		for (int32 Frame = 0; Frame < 5; ++Frame)
		{
			Projectiles->Tick(0.005f);

			bPassed &= ExpectGasHealth(First, 80.0f);
			bPassed &= ExpectProjectileCount(1);
		}

		// 기존 피격 대상을 통과한 이후 두 번째 적을 공격한다.
		Projectiles->Tick(0.4f);

		bPassed &= ExpectGasHealth(First, 80.0f);
		bPassed &= ExpectGasHealth(Second, 80.0f);

		bPassed &= ExpectProjectileCount(0);

		return bPassed;
	}

	// 관통 횟수가 남아 있어도 탄환의 최대 수명을 초과할 수 없다.
	if (Parameters == TEXT("Lifetime"))
	{
		AEnemyCharacter* A = SpawnGasEnemy(World, 200.0);
		AEnemyCharacter* B = SpawnGasEnemy(World, 500.0);

		if (!TestTrue(TEXT("수명 검증 대상 생성"),
			IsValid(A) && IsValid(B)))
		{
			return false;
		}

		// 최대 이동 거리를 300cm로 제한한다.
		Params.LifeTime = 0.3f;

		if (!Fire(5))
		{
			return false;
		}

		// 실제 수명보다 긴 Tick을 전달하여 이동 거리 제한을 검증한다.
		Projectiles->Tick(1.0f);

		bPassed &= ExpectGasHealth(A, 80.0f);
		bPassed &= ExpectGasHealth(B, 100.0f);

		bPassed &= ExpectProjectileCount(0);

		return bPassed;
	}

	// 같은 방향으로 발사된 여러 탄환이
	// 서로 독립적인 피격 이력과 관통 횟수를 유지해야 한다.
	if (Parameters == TEXT("Independent"))
	{
		AEnemyCharacter* A = SpawnGasEnemy(World, 200.0);
		AEnemyCharacter* B = SpawnGasEnemy(World, 500.0);
		AEnemyCharacter* C = SpawnGasEnemy(World, 800.0);

		if (!TestTrue(TEXT("다중 관통 탄환 대상 생성"),
			IsValid(A) && IsValid(B) && IsValid(C)))
		{
			return false;
		}

		// 관통 1회 탄환을 동일한 위치와 방향으로 3발 생성한다.
		if (!Fire(1, 3))
		{
			return false;
		}

		// 첫 번째 적을 각각 독립적으로 관통한다.
		Projectiles->Tick(0.3f);

		bPassed &= ExpectGasHealth(A, 40.0f);
		bPassed &= ExpectGasHealth(B, 100.0f);

		bPassed &= ExpectProjectileCount(3);

		// 두 번째 적을 각각 피격한 뒤 모든 탄환이 제거되어야 한다.
		Projectiles->Tick(0.7f);

		bPassed &= ExpectGasHealth(A, 40.0f);
		bPassed &= ExpectGasHealth(B, 40.0f);
		bPassed &= ExpectGasHealth(C, 100.0f);

		bPassed &= ExpectProjectileCount(0);

		return bPassed;
	}

	// 충분한 관통 횟수가 남아 있어도
	// 월드 장애물 뒤의 적에게 피해를 적용하지 않아야 한다.
	if (Parameters == TEXT("WallBlock"))
	{
		FMassTestSetup Setup;

		if (!Setup.Initialize(*this, World))
		{
			return false;
		}

		const FEnemyTarget MassA = Setup.Spawn(150.0);
		AEnemyCharacter* GasB = SpawnGasEnemy(World, 350.0);

		AActor* Wall = SpawnTestWall(World, 500.0);

		const FEnemyTarget MassC = Setup.Spawn(650.0);
		AEnemyCharacter* GasD = SpawnGasEnemy(World, 850.0);

		if (!TestTrue(TEXT("월드 장애물 관통 검증 환경 생성"),
			MassA.IsSet() && IsValid(GasB) && IsValid(Wall) && MassC.IsSet() && IsValid(GasD)))
		{
			return false;
		}

		// 관통 횟수 부족으로 제거되는 상황을 배제한다.
		if (!Fire(10))
		{
			return false;
		}

		Projectiles->Tick(1.0f);

		// 장애물 앞의 적은 정상적으로 피격되어야 한다.
		bPassed &= ExpectMassHealth(Setup, MassA, 80.0f);
		bPassed &= ExpectGasHealth(GasB, 80.0f);

		// 장애물 뒤의 적은 피해를 받지 않아야 한다.
		bPassed &= ExpectMassHealth(Setup, MassC, 100.0f);
		bPassed &= ExpectGasHealth(GasD, 100.0f);

		// 월드 장애물과 충돌한 탄환은 제거되어야 한다.
		bPassed &= ExpectProjectileCount(0);

		// 후속 Tick에서도 벽 뒤의 대상은 피격되지 않아야 한다.
		Projectiles->Tick(1.0f);

		bPassed &= ExpectMassHealth(Setup, MassC, 100.0f);
		bPassed &= ExpectGasHealth(GasD, 100.0f);

		return bPassed;
	}

	// 적을 처치하여 기존 충돌 대상이 제거되더라도
	// 정상적인 관통 피해 처리가 계속되어야 한다.
	if (Parameters == TEXT("LethalHit"))
	{
		FMassTestSetup Setup;

		if (!Setup.Initialize(*this, World))
		{
			return false;
		}

		// 첫 번째 Mass 적은 한 발에 사망하도록 설정한다.
		Setup.Definition.MaxHealth = 10.0f;

		const FEnemyTarget MassA = Setup.Spawn(200.0);

		AEnemyCharacter* GasB = SpawnGasEnemy(World, 400.0);
		AEnemyCharacter* GasC = SpawnGasEnemy(World, 600.0);
		AEnemyCharacter* GasD = SpawnGasEnemy(World, 800.0);

		if (!TestTrue(TEXT("처치 관통 검증 대상 생성"),
			MassA.IsSet() && IsValid(GasB) && IsValid(GasC) && IsValid(GasD)))
		{
			return false;
		}

		// 두 번째 GAS 적도 한 발에 사망하도록 설정한다.
		UAbilitySystemComponent* SecondASC = GasB->GetAbilitySystemComponent();

		if (!TestNotNull(TEXT("처치 대상 ASC 확인"), SecondASC))
		{
			return false;
		}

		SecondASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(), 10.0f);

		// 실제 초기 체력이 의도한 값인지 확인한다.
		bPassed &= ExpectMassHealth(Setup, MassA, 10.0f);
		bPassed &= ExpectGasHealth(GasB, 10.0f);

		// 사망 후 액터가 제거될 가능성을 고려해 약한 참조로 보관한다.
		const TWeakObjectPtr<AEnemyCharacter> WeakGasB = GasB;

		if (!Fire(2))
		{
			return false;
		}

		Projectiles->Tick(1.0f);

		// 처치된 Mass 적이 활성 엔티티에서 제거됐는지 확인한다.
		FVector RemovedLocation;

		bPassed &= TestFalse(TEXT("처치된 Mass 엔티티 제거"), Setup.Mass->Location(MassA, RemovedLocation));

		bPassed &= TestEqual(TEXT("처치 이후 활성 Mass 적 수"), Setup.Mass->Count(), 0);

		// GAS 적은 즉시 제거되거나 사망 상태로 전환되어야 한다.
		bPassed &= TestTrue(TEXT("GAS 적 사망 처리 확인"), !WeakGasB.IsValid() || WeakGasB->IsDead());

		// 두 번의 처치 이후 세 번째 대상까지 피해를 적용한다.
		bPassed &= ExpectGasHealth(GasC, 80.0f);

		// 처치된 대상 역시 정상적으로 관통 횟수를 소비해야 한다.
		bPassed &= ExpectGasHealth(GasD, 100.0f);

		bPassed &= ExpectProjectileCount(0);

		return bPassed;
	}

		// 충돌 후보 탐색이 완료된 이후 다른 효과로 대상이 제거되면
	// 해당 대상은 관통 횟수를 소비하지 않고 건너뛰어야 한다.
	if (Parameters == TEXT("InvalidTarget"))
	{
		FMassTestSetup Setup;

		if (!Setup.Initialize(*this, World))
		{
			return false;
		}

		AEnemyCharacter* GasA = SpawnGasEnemy(World, 200.0);
		const FEnemyTarget MassB = Setup.Spawn(400.0);
		AEnemyCharacter* GasC = SpawnGasEnemy(World, 600.0);
		AEnemyCharacter* GasD = SpawnGasEnemy(World, 800.0);

		if (!TestTrue(TEXT("무효 대상 검증 환경 생성"),
			IsValid(GasA) && MassB.IsSet() && IsValid(GasC) && IsValid(GasD)))
		{
			return false;
		}

		UAbilitySystemComponent* FirstASC = GasA->GetAbilitySystemComponent();

		if (!TestNotNull(TEXT("첫 번째 대상 ASC 조회"), FirstASC))
		{
			return false;
		}

		// 다음 대상이 실제로 살아 있는 상태인지 사전 검증한다.
		if (!ExpectMassHealth(Setup, MassB, 100.0f))
		{
			return false;
		}

		int32 CallbackCount = 0;
		bool bRemovedDuringHit = false;

		// 첫 번째 GAS 적의 실제 체력 변경 이벤트를 구독한다.
		FDelegateHandle HealthHandle =
			FirstASC->GetGameplayAttributeValueChangeDelegate(UBaseAttributeSet::GetHealthAttribute())
			.AddLambda([&](const FOnAttributeChangeData& Change)
			{
				// 체력이 감소한 첫 번째 이벤트에서만 실행한다.
				if (Change.NewValue >= Change.OldValue || CallbackCount > 0)
				{
					return;
				}

				++CallbackCount;

				// 실제 전투에서 폭발 또는 연쇄 효과로
				// 다음 충돌 후보가 사망하는 상황을 재현한다.
				bRemovedDuringHit = Setup.Mass->Damage(MassB.Entity, 1000.0f);
			});

		// 테스트 종료 시 지역 변수를 참조하는 델리게이트를 제거한다.
		ON_SCOPE_EXIT
		{
			if (IsValid(FirstASC))
			{
				FirstASC->GetGameplayAttributeValueChangeDelegate(UBaseAttributeSet::GetHealthAttribute()).Remove(HealthHandle);
			}
		};

		if (!Fire(1))
		{
			return false;
		}

		Projectiles->Tick(1.0f);

		// 의도한 예외 상황이 실제로 발생했는지 확인한다.
		bPassed &= TestEqual(TEXT("피격 콜백 실행 횟수"), CallbackCount, 1);

		bPassed &= TestTrue(TEXT("피격 처리 중 다음 Mass 대상 제거 성공"), bRemovedDuringHit);

		FVector RemovedLocation;

		bPassed &= TestFalse(TEXT("무효화된 Mass 대상의 활성 상태 제거"), Setup.Mass->Location(MassB, RemovedLocation));

		// 첫 번째 적의 정상 피격 이후
		// 제거된 대상을 건너뛰고 세 번째 적을 피격해야 한다.
		bPassed &= ExpectGasHealth(GasA, 80.0f);
		bPassed &= ExpectGasHealth(GasC, 80.0f);

		// 정상 피격 두 번 이후 탄환이 종료되어야 한다.
		bPassed &= ExpectGasHealth(GasD, 100.0f);
		bPassed &= ExpectProjectileCount(0);

		return bPassed;
	}

	// 피격 효과에서 새로운 탄환을 생성하여 배열이 재할당되더라도
	// 기존 관통 탄환의 상태와 생명주기가 유지되어야 한다.
	if (Parameters == TEXT("Reallocation"))
	{
		AEnemyCharacter* First = SpawnGasEnemy(World, 200.0);
		AEnemyCharacter* Second = SpawnGasEnemy(World, 500.0);
		AEnemyCharacter* Third = SpawnGasEnemy(World, 800.0);

		if (!TestTrue(TEXT("배열 재할당 검증 대상 생성"), IsValid(First) && IsValid(Second) && IsValid(Third)))
		{
			return false;
		}

		UAbilitySystemComponent* FirstASC = First->GetAbilitySystemComponent();

		if (!TestNotNull(TEXT("재할당 검증용 ASC 조회"), FirstASC))
		{
			return false;
		}

		// 기존 관통 탄환 한 발을 먼저 생성한다.
		if (!Fire(1))
		{
			return false;
		}

		// 테스트용 추가 탄환은 기존 전투 경로와 분리한다.
		FProjectileSpawnParams ExtraParams = Params;

		ExtraParams.Position = FVector(0.0, 2000.0, 100.0);
		ExtraParams.Direction = FVector::RightVector;

		// 다음 Tick에서 모두 소멸하도록 짧은 수명을 설정한다.
		ExtraParams.LifeTime = 0.05f;
		ExtraParams.PierceCount = 0;

		// 초기 배열 상태를 기록한다.
		const int32 InitialCapacity = Projectiles->ActiveProjectiles.Max();

		// 재할당 이후 이전 포인터를 역참조하지 않도록
		// 주소의 정수값만 기록한다.
		const UPTRINT InitialAddress = reinterpret_cast<UPTRINT>(Projectiles->ActiveProjectiles.GetData());

		int32 CallbackCount = 0;
		int32 ExtraProjectileCount = 0;

		bool bSpawnSucceeded = true;
		bool bCapacityIncreased = false;
		bool bAddressChanged = false;

		// 첫 번째 적의 실제 피격 이벤트에서 추가 탄환을 생성한다.
		FDelegateHandle HealthHandle =
			FirstASC->GetGameplayAttributeValueChangeDelegate(UBaseAttributeSet::GetHealthAttribute())
			.AddLambda([&](const FOnAttributeChangeData& Change)
			{
				if (Change.NewValue >= Change.OldValue ||
					CallbackCount > 0)
				{
					return;
				}

				++CallbackCount;

				// 비정상적인 프로젝트 설정 또는 무한 반복을 방지한다.
				constexpr int32 MaxExtraProjectiles = 4096;

				// 단순히 일정 개수만 생성하지 않고 실제 배열 용량과
				// 메모리 주소가 변경될 때까지 추가 탄환을 생성한다.
				for (int32 Index = 0; Index < MaxExtraProjectiles; ++Index)
				{
					if (!Projectiles->SpawnProjectile(ExtraParams))
					{
						bSpawnSucceeded = false;
						break;
					}

					++ExtraProjectileCount;

					const int32 CurrentCapacity = Projectiles->ActiveProjectiles.Max();

					const UPTRINT CurrentAddress = reinterpret_cast<UPTRINT>(Projectiles->ActiveProjectiles.GetData());

					bCapacityIncreased = CurrentCapacity > InitialCapacity;

					bAddressChanged = CurrentAddress != InitialAddress;

					// 실제 메모리 주소 변경까지 확인하면 생성 중단.
					if (bCapacityIncreased && bAddressChanged)
					{
						break;
					}
				}
			});

		// 지역 변수를 참조하는 콜백이 테스트 이후 남지 않도록 정리한다.
		ON_SCOPE_EXIT
		{
			if (IsValid(FirstASC))
			{
				FirstASC->GetGameplayAttributeValueChangeDelegate(UBaseAttributeSet::GetHealthAttribute()).Remove(HealthHandle);
			}
		};

				// 첫 번째 대상 중심까지 이동한다.
		// 피해 적용 콜백 내부에서 추가 탄환이 생성된다.
		Projectiles->Tick(0.2f);

		bPassed &= TestEqual(
			TEXT("배열 재할당 피격 콜백 실행 횟수"),
			CallbackCount, 1);

		bPassed &= TestTrue(
			TEXT("추가 탄환 생성 성공"),
			bSpawnSucceeded);

		bPassed &= TestTrue(
			TEXT("추가 탄환 실제 생성 확인"),
			ExtraProjectileCount > 0);

		bPassed &= TestTrue(
			TEXT("투사체 배열 저장 용량 증가"),
			bCapacityIncreased);

		bPassed &= TestTrue(
			TEXT("투사체 배열 메모리 주소 변경"),
			bAddressChanged);

		// 기존 관통 탄환과 새로 생성된 모든 탄환이 존재해야 한다.
		if (!ExpectProjectileCount(1 + ExtraProjectileCount))
		{
			return false;
		}

		// 실제 활성 배열에 복원된 기존 탄환의 상태를 확인한다.
		const FProjectileData& RestoredProjectile = Projectiles->ActiveProjectiles[0];

		bPassed &= TestEqual(TEXT("재할당 이후 잔여 관통 횟수"), RestoredProjectile.RemainingPierceCount, 0);

		bPassed &= TestTrue(TEXT("재할당 이후 기존 피격 이력 유지"), RestoredProjectile.HasHitHistory());

		const FEnemyTarget FirstTarget{First, nullptr, {}};

		bPassed &= TestTrue(TEXT("재할당 이후 첫 번째 적 피격 기록 유지"), RestoredProjectile.HasHitTarget(FirstTarget));

		bPassed &= TestTrue(TEXT("재할당 이후 기존 탄환 위치 유지"),
			RestoredProjectile.Position.Equals(FVector(200.0, 0.0, 100.0), 0.01));

		bPassed &= TestTrue(TEXT("재할당 이후 기존 탄환 수명 유지"),
			FMath::IsNearlyEqual(RestoredProjectile.RemainingLifeTime, 4.8f, 0.001f));

		// 피격 콜백에서 생성된 탄환들은 현재 Tick에 처리되지 않아야 한다.
		bool bAllExtraProjectilesUnprocessed = true;

		for (int32 Index = 1; Index < Projectiles->ActiveProjectiles.Num(); ++Index)
		{
			const FProjectileData& ExtraProjectile = Projectiles->ActiveProjectiles[Index];

			if (!ExtraProjectile.Position.Equals(ExtraParams.Position, 0.01) ||
				!FMath::IsNearlyEqual(ExtraProjectile.RemainingLifeTime, ExtraParams.LifeTime, 0.0001f))
			{
				bAllExtraProjectilesUnprocessed = false;
				break;
			}
		}

		bPassed &= TestTrue(TEXT("추가 탄환의 생성 프레임 이동 방지"), bAllExtraProjectilesUnprocessed);

		// 첫 번째 대상만 한 번 피해를 받아야 한다.
		bPassed &= ExpectGasHealth(First, 80.0f);
		bPassed &= ExpectGasHealth(Second, 100.0f);
		bPassed &= ExpectGasHealth(Third, 100.0f);

		// 포트폴리오 및 디버깅을 위한 실제 재할당 조건 기록.
		AddInfo(FString::Printf(
			TEXT("[Reallocation] InitialCapacity=%d | FinalCapacity=%d | ExtraProjectiles=%d | AddressChanged=%s"),
			InitialCapacity, Projectiles->ActiveProjectiles.Max(), ExtraProjectileCount,
			bAddressChanged ? TEXT("True") : TEXT("False")));

		// 기존 탄환은 아직 첫 번째 적의 충돌체 내부에 있다.
		// 배열 재할당 이후에도 기존 피격 이력이 유지되어야 한다.
		Projectiles->Tick(0.01f);

		bPassed &= ExpectGasHealth(First, 80.0f);
		bPassed &= ExpectGasHealth(Second, 100.0f);

		// 추가 탄환의 수명은 아직 0.04초 남아 있다.
		bPassed &= ExpectProjectileCount(1 + ExtraProjectileCount);

		// 추가 탄환은 수명 만료로 제거되고,
		// 기존 관통 탄환은 두 번째 적을 피격한 후 소멸한다.
		Projectiles->Tick(0.7f);

		bPassed &= ExpectGasHealth(First, 80.0f);
		bPassed &= ExpectGasHealth(Second, 80.0f);
		bPassed &= ExpectGasHealth(Third, 100.0f);

		bPassed &= ExpectProjectileCount(0);

		return bPassed;
	}

	// 등록되지 않은 조건은 명시적으로 실패 처리한다.
	AddError(FString::Printf(TEXT("알 수 없는 관통 통합 테스트 조건: %s"), *Parameters));

	return false;
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
