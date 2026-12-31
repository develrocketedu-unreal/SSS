#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "WeaponModTestContext.h"
#include "Misc/AutomationTest.h"
#include "Growth/GrowthComponent.h"
#include "Engine/DataTable.h"
#include "Engine/CurveTable.h"
#include "UObject/StrongObjectPtr.h"
#include "GameplayEffect.h"
#include "Curves/RichCurve.h"
#include "Growth/WeaponModTypes.h"
#include "Abilities/GameplayAbility.h"
#include "AbilitySystem/Abilities/GA_BasicFire.h"
#include "AbilitySystemComponent.h"
#include "Combat/Projectile/ProjectileSubsystem.h"
#include "Combat/Projectile/ProjectileTypes.h"
#include "GameplayAbilitySpec.h"
#include "GameFramework/Actor.h"
#include "Misc/ScopeExit.h"
#include "Tests/Growth/Shared/GrowthTestHelpers.h"
#include <limits>

// 실제 투사체 충돌 및 피해 적용 검증
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "Character/EnemyCharacter.h"

// Mass 일반 적 생성 및 체력 조회
#include "Combat/Enemy/EnemySpawner.h"
#include "Combat/Enemy/MassEnemySubsystem.h"
#include "Combat/Enemy/EnemySimulationFragment.h"
#include "Combat/Wave/StageWaveData.h"
#include "Engine/SkeletalMesh.h"
#include "NavMesh/RecastNavMesh.h"

namespace BasicFireTest
{
	/**
	 * 실제 ProjectileSubsystem의 투사체 생성 조건을 만족하는
	 * 테스트용 기본 발사 데이터를 생성한다.
	 *
	 * 테스트 World에 생성된 Actor를 발사 주체로 사용한다.
	 */
	static FProjectileSpawnParams MakeParams(AActor* SourceActor)
	{
		FProjectileSpawnParams Params;

		// 실제 테스트 World에 소속된 발사 주체를 지정한다.
		Params.SourceActor = SourceActor;

		// 타기팅 과정과 분리하여 발사 처리만 검증한다.
		Params.Position = FVector(0.0, 0.0, 100.0);
		Params.Direction = FVector::ForwardVector;

		// 기본 공격의 C++ 기본 수치를 기준으로 설정한다.
		Params.Speed = 1800.0f;
		Params.LifeTime = 2.0f;
		Params.CollisionRadius = 8.0f;
		Params.Damage = 20.0f;

		// 투사체 생성에 필요한 GameplayEffect 클래스 참조를 제공한다.
		// 이번 테스트에서는 실제 명중 및 피해 적용까지 수행하지 않는다.
		Params.DamageEffectClass = UGameplayEffect::StaticClass();

		return Params;
	}

	/**
	 * 실제 발사 함수를 실행하고 활성 투사체 수의 증가량을 검증한다.
	 *
	 * 테스트 도중 World Tick을 진행하지 않으므로
	 * 생성된 투사체가 이동 또는 소멸하기 전 상태를 확인할 수 있다.
	 */
	template <typename TFireFunction>
	static bool VerifyShot(FAutomationTestBase& Test, const FString& Label, UProjectileSubsystem* Subsystem,
		const FProjectileSpawnParams& Params, int32 ExpectedCount, TFireFunction FireFunction)
	{
		if (!Test.TestNotNull(Label + TEXT(" - 투사체 서브시스템 확인"), Subsystem))
		{
			return false;
		}

		// 이번 공격 이전에 존재하던 투사체 수를 기록한다.
		const int32 Before = Subsystem->GetActiveProjectileCount();

		// 실제 기본 공격의 무기 개조 적용 및 발사 함수를 실행한다.
		const bool bFired = FireFunction(Subsystem, Params);

		// 이전 공격에서 생성된 투사체를 제외하고
		// 현재 공격에서 새로 생성된 투사체 수만 계산한다.
		const int32 After = Subsystem->GetActiveProjectileCount();
		const int32 SpawnedCount = After - Before;

		bool bPassed = true;

		bPassed &= Test.TestTrue(Label + TEXT(" - 발사 성공"), bFired);

		bPassed &= Test.TestEqual(Label + TEXT(" - 실제 생성 탄환 수"), SpawnedCount, ExpectedCount);

		Test.AddInfo(FString::Printf(TEXT("[BasicFire] %s | Expected=%d | Spawned=%d | Passed=%s"),
			*Label,ExpectedCount,SpawnedCount,bPassed ? TEXT("True") : TEXT("False")));

		return bPassed;
	}

	/**
	 * 동일한 위치와 방향으로 투사체를 생성한 뒤,
	 * 한 번의 Tick에서 모든 투사체의 충돌을 처리한다.
	 *
	 * 확산각과 타기팅의 영향을 제외하고
	 * 동일 대상에 대한 다중 피해 적용 여부를 검증한다.
	 */
	static bool FireAtTarget(FAutomationTestBase& Test,UWorld* World,AEnemyCharacter* Source,const FVector& TargetLocation,
		int32 ProjectileCount,float DamagePerProjectile)
	{
		// 실제 프로젝트의 투사체 처리 시스템을 사용한다.
		UProjectileSubsystem* Subsystem = World->GetSubsystem<UProjectileSubsystem>();

		if (!Test.TestNotNull(TEXT("투사체 서브시스템 조회"), Subsystem))
		{
			return false;
		}

		// 다른 투사체가 테스트 결과에 영향을 주지 않도록 확인한다.
		if (!Test.TestEqual(TEXT("초기 투사체 수"),Subsystem->GetActiveProjectileCount(),0))
		{
			return false;
		}

		// 기존 기본 공격 테스트의 투사체 생성 설정을 재사용한다.
		FProjectileSpawnParams Params = MakeParams(Source);

		// 대상의 100cm 앞에서 동일한 방향으로 발사한다.
		Params.Position = TargetLocation - FVector(100.0, 0.0, 0.0);
		Params.Direction = FVector::ForwardVector;
		Params.Damage = DamagePerProjectile;

		// 기존 생성 테스트의 빈 GE를 실제 피해 GE로 교체한다.
		Params.DamageEffectClass = LoadClass<UGameplayEffect>
			(nullptr,TEXT("/Game/Game/AbilitySystem/Effects/GE_ProjectileDamage.GE_ProjectileDamage_C"));

		if (!Test.TestNotNull(TEXT("실제 투사체 피해 GameplayEffect 로드"),Params.DamageEffectClass.Get()))
		{
			return false;
		}

		// 모든 투사체를 동일한 프레임에 생성한다.
		for (int32 Index = 0; Index < ProjectileCount; ++Index)
		{
			if (!Test.TestTrue(FString::Printf(TEXT("투사체 %d 생성"), Index + 1),Subsystem->SpawnProjectile(Params)))
			{
				return false;
			}
		}

		// 충돌 처리 전 요청한 수량만큼 생성되었는지 확인한다.
		if (!Test.TestEqual(TEXT("충돌 전 투사체 수"),Subsystem->GetActiveProjectileCount(),ProjectileCount))
		{
			return false;
		}

		// 탄속 1800cm/s 기준 0.1초 동안 180cm 이동한다.
		// 100cm 앞의 대상과 충돌하도록 한 번만 처리한다.
		Subsystem->Tick(0.1f);

		// 충돌 후 모든 투사체가 소멸했는지 확인한다.
		return Test.TestEqual(TEXT("충돌 이후 남은 투사체 수"),Subsystem->GetActiveProjectileCount(),0);
	}

	/**
	 * GAS 기반 적의 실제 Health Attribute를 조회하여
	 * 동일 대상에 대한 투사체 피해 누적을 검증한다.
	 */
	static bool VerifyGASDamage(FAutomationTestBase& Test,int32 ProjectileCount,float DamagePerProjectile)
	{
		// 기존 성장 시스템 테스트 월드를 재사용한다.
		UWorld* World = GrowthTest::CreateTestWorld();

		if (!Test.TestNotNull(TEXT("GAS 테스트 월드 생성"), World))
		{
			return false;
		}

		// 중간에 검증이 실패하더라도 테스트 월드를 정리한다.
		ON_SCOPE_EXIT
		{
			GrowthTest::DestroyTestWorld(World);
		};

		const FVector SourceLocation(-500.0, 0.0, 100.0);
		const FVector TargetLocation(500.0, 0.0, 100.0);

		// 발사자는 IAbilitySystemInterface와 ASC가 필요하므로
		// 기존 GAS 캐릭터 생성 헬퍼를 재사용한다.
		AEnemyCharacter* Source = GrowthTest::SpawnEnemy(World, SourceLocation);

		AEnemyCharacter* Target = GrowthTest::SpawnEnemy(World, TargetLocation);

		if (!Test.TestNotNull(TEXT("GAS 발사자 생성"), Source) || !Test.TestNotNull(TEXT("GAS 피격 대상 생성"), Target))
		{
			return false;
		}

		UAbilitySystemComponent* SourceASC = Source->GetAbilitySystemComponent();

		UAbilitySystemComponent* TargetASC = Target->GetAbilitySystemComponent();

		if (!Test.TestNotNull(TEXT("발사자 ASC 조회"), SourceASC) || !Test.TestNotNull(TEXT("피격 대상 ASC 조회"), TargetASC))
		{
			return false;
		}

		// 대상의 초기 체력을 100으로 통일한다.
		constexpr float InitialHealth = 100.0f;

		TargetASC->SetNumericAttributeBase(UBaseAttributeSet::GetMaxHealthAttribute(),InitialHealth);

		TargetASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(),InitialHealth);

		const float BeforeHealth = TargetASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute());

		if (!Test.TestTrue(TEXT("GAS 대상 초기 체력 확인"),
			FMath::IsNearlyEqual(BeforeHealth, InitialHealth, 0.01f)))
		{
			return false;
		}

		// 실제 투사체 생성 및 충돌 처리를 실행한다.
		if (!FireAtTarget(Test,World,Source,TargetLocation,ProjectileCount,DamagePerProjectile))
		{
			return false;
		}

		// 실제 GameplayEffect 적용 이후의 체력을 조회한다.
		const float AfterHealth = TargetASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute());

		const float ExpectedDamage = ProjectileCount * DamagePerProjectile;

		const float ExpectedHealth = BeforeHealth - ExpectedDamage;

		const float ActualDamage = BeforeHealth - AfterHealth;

		// 부동소수점 연산 오차를 고려하여 비교한다.
		const bool bPassed = Test.TestTrue(TEXT("GAS 동일 대상 누적 피해량 확인"),
			FMath::IsNearlyEqual(AfterHealth, ExpectedHealth, 0.01f));

		Test.AddInfo(FString::Printf(TEXT("[GASDamage] Shots=%d | Before=%.2f | After=%.2f | ExpectedDamage=%.2f | ActualDamage=%.2f"),
			ProjectileCount,BeforeHealth,AfterHealth,ExpectedDamage,ActualDamage));

		return bPassed;
	}

	/**
	 * Mass 적의 실제 시뮬레이션 데이터를 조회한다.
	 *
	 * 표시용 메시나 Actor의 상태를 사용하지 않고
	 * 대상 엔티티의 Health 값을 직접 확인한다.
	 */
	static bool TryGetMassHealth(UMassEnemySubsystem* Mass,const FEnemyTarget& Target,const FVector& TargetLocation,float& OutHealth)
	{
		// 유효하지 않은 서브시스템 또는 엔티티 접근을 방지한다.
		if (!IsValid(Mass) || !Target.Entity.IsSet())
		{
			return false;
		}

		bool bFound = false;
		float FoundHealth = 0.0f;

		// 대상 위치 주변의 Mass 엔티티를 조회한다.
		Mass->Visit(TargetLocation,TargetLocation,100.0f,
			[&](FMassEntityHandle Entity,const FEnemySimulationFragment& Enemy)
			{
				// 다른 몬스터의 체력을 잘못 읽지 않도록
				// 생성할 때 반환된 엔티티 핸들을 비교한다.
				if (Entity != Target.Entity)
				{
					return;
				}

				FoundHealth = Enemy.Health;
				bFound = true;
			});

		// 대상 조회에 실패하면 기존 출력값을 유지한다.
		if (!bFound)
		{
			return false;
		}

		OutHealth = FoundHealth;
		return true;
	}

	/**
	 * Mass 피격 테스트에 필요한 월드와 발사자,
	 * 피격 대상 및 초기 체력 조건을 공통으로 구성한다.
	 *
	 * 실제 검증 내용은 호출자가 전달한 함수에서 실행한다.
	 */
	static bool WithMassTarget(FAutomationTestBase& Test,TFunctionRef<bool(UWorld*,AEnemyCharacter*,UMassEnemySubsystem*,
			const FEnemyTarget&,const FVector&,float)> Verify)
	{
		// 기존 성장 시스템의 독립 테스트 월드를 재사용한다.
		UWorld* World = GrowthTest::CreateTestWorld();

		if (!Test.TestNotNull(TEXT("Mass 테스트 월드 생성"), World))
		{
			return false;
		}

		// 중간 실패 시에도 테스트 월드와 생성된 자원을 정리한다.
		ON_SCOPE_EXIT
		{
			GrowthTest::DestroyTestWorld(World);
		};

		// 실제 프로젝트의 Mass 적 관리 시스템을 조회한다.
		UMassEnemySubsystem* Mass = World->GetSubsystem<UMassEnemySubsystem>();

		if (!Test.TestNotNull(TEXT("Mass 적 서브시스템 조회"), Mass))
		{
			return false;
		}

		// 다른 Mass 엔티티의 영향을 받지 않는 환경인지 확인한다.
		if (!Test.TestEqual(TEXT("초기 Mass 적 수"),Mass->Count(),0))
		{
			return false;
		}

		// GAS 테스트와 동일한 공간 조건을 사용한다.
		const FVector SourceLocation(-500.0, 0.0, 100.0);
		const FVector TargetLocation(500.0, 0.0, 100.0);

		// 투사체 발사자의 ASC 및 인터페이스 조건을 만족시킨다.
		AEnemyCharacter* Source = GrowthTest::SpawnEnemy(World, SourceLocation);

		if (!Test.TestNotNull(TEXT("Mass 테스트 발사자 생성"), Source))
		{
			return false;
		}

		// Mass 적의 표시 자원과 이동 설정을 소유할 스포너를 생성한다.
		AEnemySpawner* Spawner = World->SpawnActor<AEnemySpawner>();

		if (!Test.TestNotNull(TEXT("Mass 적 스포너 생성"), Spawner))
		{
			return false;
		}

		// GAS 테스트와 동일하게 초기 체력을 100으로 통일한다.
		constexpr float InitialHealth = 100.0f;

		// 실제 프로젝트에서 사용하는 Mass 적 정의를 재사용한다.
		FMassEnemyDefinition Definition;

		Definition.MaxHealth = InitialHealth;
		Definition.Radius = 42.0f;
		Definition.HalfHeight = 88.0f;

		// 피격 검증과 관계없는 경험치 오브 생성을 비활성화한다.
		Definition.XP = 0;
		Definition.OrbClass = nullptr;

		// 실제 Mass 적 생성 조건을 충족하는 기존 메시를 사용한다.
		Definition.Mesh = LoadObject<USkeletalMesh>(nullptr,
			TEXT("/Game/Game/Enemies/Megaspikan/MegaspikanLarvae/Meshes/SK_MegaspikanLarvae.SK_MegaspikanLarvae"));

		if (!Test.TestNotNull(TEXT("Mass 적 메시 로드"),Definition.Mesh.Get()))
		{
			return false;
		}

		// 기존 팀원 코드의 데이터 유효성 검사 규칙을 재사용한다.
		if (!Test.TestTrue(TEXT("Mass 적 정의 유효성 검사"),Definition.IsConfigured()))
		{
			return false;
		}

		// 체력 및 공격력 배율은 기본값인 1배를 사용한다.
		const FEnemyStatScaling Scaling;

		// 이번 테스트는 이동과 경로 탐색을 실행하지 않는다.
		// Spawn에서 참조만 저장하는 내비게이션 데이터 자리에는
		// 기본 객체를 읽기 전용으로 전달한다.
		const ARecastNavMesh* Nav = GetDefault<ARecastNavMesh>();

		if (!Test.TestNotNull(TEXT("내비게이션 기본 객체 조회"), Nav))
		{
			return false;
		}

		// 실제 Mass 서브시스템에 엔티티를 생성하고
		// 충돌 검사에 필요한 공간 인덱스까지 등록한다.
		const FEnemyTarget Target = Mass->Spawn(*Spawner,Definition,Scaling,TargetLocation,*Nav);

		// 실제 생성된 Mass 엔티티 핸들을 확인한다.
		if (!Test.TestTrue(TEXT("Mass 적 엔티티 생성"),Target.IsSet() && Target.Entity.IsSet()))
		{
			return false;
		}

		if (!Test.TestEqual(TEXT("생성된 Mass 적 수"),Mass->Count(),1))
		{
			return false;
		}

		// 피격 전 Mass 시뮬레이션 데이터에서 체력을 조회한다.
		float BeforeHealth = 0.0f;

		if (!Test.TestTrue(TEXT("피격 전 Mass 체력 조회"),
			TryGetMassHealth(Mass,Target,TargetLocation,BeforeHealth)))
		{
			return false;
		}

		if (!Test.TestTrue(TEXT("Mass 대상 초기 체력 확인"),
			FMath::IsNearlyEqual(BeforeHealth,InitialHealth,0.01f)))
		{
			return false;
		}

				// 공통 테스트 환경 구성이 완료되면
		// 호출자가 전달한 검증 함수를 실행한다.
		return Verify(
			World,
			Source,
			Mass,
			Target,
			TargetLocation,
			BeforeHealth);
	}

	/**
	 * 실제 기본 공격 발사 함수를 통해 생성된 투사체의
	 * 생성 수, 충돌 이후 잔여 수, 누적 피해량을 검증한다.
	 *
	 * 기존 Mass 테스트 환경과 투사체 서브시스템을 재사용한다.
	 */
	template <typename TFireFunction>
	static bool VerifyBasicFireDamage(FAutomationTestBase& Test, const FString& Label, const FWeaponMods& Mods,
		float Distance, int32 ExpectedShots, int32 ExpectedRemaining, float ExpectedDamage, TFireFunction FireFunction)
	{
		return WithMassTarget(Test, [&](UWorld* World, AEnemyCharacter* Source,
				UMassEnemySubsystem* Mass, const FEnemyTarget& Target, const FVector& TargetLocation, float BeforeHealth)
			{
				// 테스트 공격자가 기존 성장 컴포넌트를 보유하고 있다면 재사용한다.
				UGrowthComponent* Growth = Source->FindComponentByClass<UGrowthComponent>();

				// 성장 컴포넌트가 없는 경우 테스트 환경에서만 생성한다.
				if (!Growth)
				{
					Growth = NewObject<UGrowthComponent>(Source);
					Growth->RegisterComponent();
				}

				if (!Test.TestTrue(Label + TEXT(" 성장 컴포넌트 준비"), IsValid(Growth) && Growth->IsRegistered()))
				{
					return false;
				}

				// 실제 기본 공격이 조회하는 무기 개조 캐시를 설정한다.
				FWeaponModTestContext::SetCachedMods(*Growth, Mods);

				UProjectileSubsystem* Subsystem = World->GetSubsystem<UProjectileSubsystem>();

				if (!Test.TestNotNull(Label + TEXT(" 투사체 서브시스템"), Subsystem))
				{
					return false;
				}

				// 이전 투사체가 측정 결과에 영향을 주지 않아야 한다.
				if (!Test.TestEqual(Label + TEXT(" 초기 투사체 수"), Subsystem->GetActiveProjectileCount(), 0))
				{
					return false;
				}

				// 기존 기본 공격 테스트의 발사 설정을 재사용한다.
				FProjectileSpawnParams Params = MakeParams(Source);

				// 대상과 지정한 거리만큼 떨어진 위치에서 정면 발사한다.
				Params.Position = TargetLocation - FVector(Distance, 0.0, 0.0);

				Params.Direction = FVector::ForwardVector;

				// 실제 프로젝트의 투사체 피해 GameplayEffect를 사용한다.
				Params.DamageEffectClass = LoadClass<UGameplayEffect>(nullptr,
					TEXT("/Game/Game/AbilitySystem/Effects/GE_ProjectileDamage.GE_ProjectileDamage_C"));

				if (!Test.TestNotNull(Label + TEXT(" 피해 GameplayEffect"), Params.DamageEffectClass.Get()))
				{
					return false;
				}

				// 실제 GA_BasicFire의 발사 함수를 호출하고
				// 생성된 투사체 수가 예상값과 일치하는지 검증한다.
				if (!VerifyShot(Test, Label, Subsystem, Params, ExpectedShots, FireFunction))
				{
					return false;
				}

				// 투사체가 대상을 통과할 수 있도록 충분한 시간을 진행한다.
				const float SimulationTime = (Distance + 100.0f) / Params.Speed;

				Subsystem->Tick(SimulationTime);

				// 빗나간 탄환이 예상한 개수만큼 남아 있는지 확인한다.
				const int32 Remaining = Subsystem->GetActiveProjectileCount();

				bool bPassed = Test.TestEqual(Label + TEXT(" 잔여 투사체 수"), Remaining, ExpectedRemaining);

				float AfterHealth = 0.0f;

				// 동일한 Mass 엔티티의 피격 이후 체력을 조회한다.
				if (!Test.TestTrue(Label + TEXT(" 피격 이후 체력 조회"),
					TryGetMassHealth(Mass, Target, TargetLocation, AfterHealth)))
				{
					return false;
				}

				// 실제 감소한 체력으로 누적 피해량을 검증한다.
				const float ActualDamage = BeforeHealth - AfterHealth;

				bPassed &= Test.TestTrue(Label + TEXT(" 실제 누적 피해량"),
					FMath::IsNearlyEqual(ActualDamage, ExpectedDamage, 0.01f));

				Test.AddInfo(FString::Printf(
					TEXT("[BasicFireDamage] Case=%s | Distance=%.0f | Shots=%d | Remaining=%d | Expected=%.2f | Actual=%.2f"),
					*Label, Distance, ExpectedShots,Remaining, ExpectedDamage, ActualDamage));

				return bPassed;
			});
	}

	/**
	 * 기존 Mass 단일 및 다중 피격 검증.
	 * 공통 테스트 환경을 이용하여 실제 누적 피해량을 확인한다.
	 */
	static bool VerifyMassDamage(FAutomationTestBase& Test,int32 ProjectileCount,float DamagePerProjectile)
	{
		return WithMassTarget(Test,[&](UWorld* World,AEnemyCharacter* Source,UMassEnemySubsystem* Mass,
				const FEnemyTarget& Target,const FVector& TargetLocation,float BeforeHealth)
			{
				// 기존 투사체 생성 및 실제 충돌 처리 함수를 재사용한다.
				if (!FireAtTarget(Test,World,Source,TargetLocation,ProjectileCount,DamagePerProjectile))
				{
					return false;
				}

				// 대상은 이번 피해량으로 사망하지 않아야 한다.
				if (!Test.TestEqual(TEXT("피격 이후 생존한 Mass 적 수"),Mass->Count(),1))
				{
					return false;
				}

				float AfterHealth = 0.0f;

				// 동일한 엔티티의 피격 이후 체력을 조회한다.
				if (!Test.TestTrue(TEXT("피격 후 Mass 체력 조회"),
					TryGetMassHealth(Mass,Target,TargetLocation,AfterHealth)))
				{
					return false;
				}

				const float ExpectedDamage = ProjectileCount * DamagePerProjectile;

				const float ExpectedHealth = BeforeHealth - ExpectedDamage;

				const float ActualDamage = BeforeHealth - AfterHealth;

				const bool bPassed = Test.TestTrue(TEXT("Mass 동일 대상 누적 피해량 확인"),
					FMath::IsNearlyEqual(AfterHealth,ExpectedHealth,0.01f));

				Test.AddInfo(FString::Printf(TEXT("[MassDamage] Shots=%d | Before=%.2f | After=%.2f | ExpectedDamage=%.2f | ActualDamage=%.2f"),
					ProjectileCount,BeforeHealth,AfterHealth,ExpectedDamage,ActualDamage));

				return bPassed;
			});
	}

	/**
	 * 실제 DT_WeaponMod에서 병렬 총열 데이터를 조회하여
	 * 지정한 강화 단계의 무기 개조 수치를 계산한다.
	 */
	static bool TryGetParallelBarrelsMods(FAutomationTestBase& Test,int32 Rank,FWeaponMods& OutMods)
	{
		// 프로젝트에서 사용하는 실제 무기 개조 데이터테이블을 로드한다.
		UDataTable* WeaponModTable = LoadObject<UDataTable>
			(nullptr,TEXT("/Game/Game/Gameplay/Growth/Data/DT_WeaponMod.DT_WeaponMod"));

		if (!Test.TestNotNull(TEXT("DT_WeaponMod 로드"),WeaponModTable))
		{
			return false;
		}

		// 실제 병렬 총열 행을 조회한다.
		const FWeaponModRow* Row = WeaponModTable->FindRow<FWeaponModRow>
			(FName(TEXT("ParallelBarrels")),TEXT("ParallelBarrelsDistanceTest"),false);

		if (!Test.TestNotNull(TEXT("ParallelBarrels 데이터 조회"),Row))
		{
			return false;
		}

		// 기존 강화 단계별 수치 계산 함수를 사용한다.
		// CT_AugmentValue에 설정된 실제 수치를 반영한다.
		if (!Test.TestTrue(TEXT("병렬 총열 강화 단계별 수치 계산"),Row->Evaluate(Rank, OutMods)))
		{
			return false;
		}

		return true;
	}

	/**
	 * 실제 무기 개조 수치와 확산각을 적용하여 투사체를 발사한다.
	 *
	 * 고정된 대상을 향해 발사하고,
	 * 대상 위치를 통과한 시점의 남은 투사체 수를 확인한다.
	 */
	static bool FireParallelBarrels(FAutomationTestBase& Test,UWorld* World,AEnemyCharacter* Source,
		const FVector& TargetLocation,const FWeaponMods& Mods,float Distance,
		int32& OutShotCount,int32& OutHitCount,float& OutDamagePerProjectile)
	{
		UProjectileSubsystem* Subsystem = World->GetSubsystem<UProjectileSubsystem>();

		if (!Test.TestNotNull(TEXT("거리별 테스트 투사체 시스템 조회"),Subsystem))
		{
			return false;
		}

		// 다른 투사체가 측정에 영향을 주지 않도록 확인한다.
		if (!Test.TestEqual(TEXT("거리별 테스트 초기 투사체 수"),Subsystem->GetActiveProjectileCount(),0))
		{
			return false;
		}

		// 기존 기본 공격 테스트의 투사체 설정을 재사용한다.
		FProjectileSpawnParams BaseParams = MakeParams(Source);

		// 발사 지점에서 대상 중심까지의 거리를 설정한다.
		BaseParams.Position = TargetLocation - FVector(Distance, 0.0, 0.0);

		BaseParams.Direction = FVector::ForwardVector;

		// 실제 프로젝트의 피해 GameplayEffect를 사용한다.
		BaseParams.DamageEffectClass = LoadClass<UGameplayEffect>
			(nullptr,TEXT("/Game/Game/AbilitySystem/Effects/GE_ProjectileDamage.GE_ProjectileDamage_C"));

		if (!Test.TestNotNull(TEXT("거리별 테스트 피해 GameplayEffect 로드"),BaseParams.DamageEffectClass.Get()))
		{
			return false;
		}

		// 기존 무기 개조 계산 경로를 사용하여
		// 피해량, 탄속, 충돌 반경 등을 적용한다.
		FProjectileSpawnParams ModifiedParams;

		if (!Test.TestTrue(TEXT("병렬 총열 투사체 수치 적용"),Mods.TryApplyToProjectile(BaseParams,ModifiedParams)))
		{
			return false;
		}

		// 실제 기본 공격에서 사용하는 다중 발사 방향 계산을 재사용한다.
		TArray<FVector> Directions;

		if (!Test.TestTrue(TEXT("병렬 총열 발사 방향 계산"),Mods.TryBuildFireDirections(BaseParams.Direction,Directions)))
		{
			return false;
		}

		if (!Test.TestEqual(TEXT("병렬 총열 발사 방향 개수"),Directions.Num(),Mods.ExtraProjectiles + 1))
		{
			return false;
		}

		// 대상의 중심을 충분히 지나도록 이동 시간을 계산한다.
		// 탄환이 수명 만료로 사라지는 경우를 충돌로 오인하지 않도록 한다.
		const float SimulationTime = (Distance + 100.0f) / ModifiedParams.Speed;

		if (!Test.TestTrue(TEXT("충돌 측정 시간 동안 투사체 수명 유지"),SimulationTime < ModifiedParams.LifeTime))
		{
			return false;
		}

		// 계산된 각 방향으로 실제 투사체를 생성한다.
		for (const FVector& Direction : Directions)
		{
			ModifiedParams.Direction = Direction;

			if (!Test.TestTrue(TEXT("병렬 총열 투사체 생성"),Subsystem->SpawnProjectile(ModifiedParams)))
			{
				return false;
			}
		}

		const int32 ShotCount = Subsystem->GetActiveProjectileCount();

		if (!Test.TestEqual(TEXT("병렬 총열 실제 생성 수"),ShotCount,Directions.Num()))
		{
			return false;
		}

		// 실제 투사체 충돌 검사와 Mass 피해 처리를 실행한다.
		Subsystem->Tick(SimulationTime);

		// 독립 월드에서 충돌로 제거된 투사체 수를 계산한다.
		const int32 RemainingCount = Subsystem->GetActiveProjectileCount();

		OutShotCount = ShotCount;
		OutHitCount = ShotCount - RemainingCount;
		OutDamagePerProjectile = ModifiedParams.Damage;

		return true;
	}

	/**
	 * 병렬 총열의 강화 단계와 발사 거리에 따른
	 * 적중 수, 적중률 및 실제 피해량을 검증한다.
	 */
	static bool VerifyParallelBarrelsDistance(FAutomationTestBase& Test,int32 Rank,float Distance,const FWeaponMods& Mods)
	{
		// 각 측정마다 독립적인 테스트 월드와 Mass 적을 생성한다.
		return WithMassTarget(Test,[&](UWorld* World,AEnemyCharacter* Source,UMassEnemySubsystem* Mass,
				const FEnemyTarget& Target,const FVector& TargetLocation,float BeforeHealth)
			{
				int32 ShotCount = 0;
				int32 HitCount = 0;
				float DamagePerProjectile = 0.0f;

				// 실제 확산각과 투사체 수치를 적용하여 발사한다.
				if (!FireParallelBarrels(Test,World,Source,TargetLocation,Mods,Distance,ShotCount,HitCount,DamagePerProjectile))
				{
					return false;
				}

				float AfterHealth = 0.0f;

				// 동일한 Mass 엔티티의 실제 체력을 다시 확인한다.
				if (!Test.TestTrue(TEXT("거리별 테스트 피격 이후 체력 조회"),
					TryGetMassHealth(Mass,Target,TargetLocation,AfterHealth)))
				{
					return false;
				}

				// 충돌한 탄환 수를 기준으로 기대 피해량을 계산한다.
				const float ExpectedDamage = HitCount * DamagePerProjectile;

				const float ActualDamage = BeforeHealth - AfterHealth;

				// 전체 발사 수 대비 적중한 탄환 비율을 계산한다.
				const float HitRate = static_cast<float>(HitCount) / static_cast<float>(ShotCount) * 100.0f;

				// 기존 기본 공격 테스트의 피해량을 기준으로 비교한다.
				const float BaseDamage = MakeParams(Source).Damage;

				const float DamageRatio = ActualDamage / BaseDamage * 100.0f;

				bool bPassed = true;

				// 중앙 탄환은 고정된 대상 중심에 적중해야 한다.
				bPassed &= Test.TestTrue(TEXT("중앙 탄환을 포함한 최소 1발 적중"),
					HitCount >= 1);

				// 발사 수보다 많은 적중이 발생할 수 없다.
				bPassed &= Test.TestTrue(TEXT("적중 수 유효성 검사"),
					HitCount <= ShotCount);

				// 충돌로 제거된 탄환 수와 실제 체력 감소량을 대조한다.
				bPassed &= Test.TestTrue(TEXT("거리별 충돌 수와 실제 피해량 일치"),
					FMath::IsNearlyEqual(ActualDamage,ExpectedDamage,0.01f));

				// 이후 밸런스 변경 전후 비교를 위해 측정 결과를 기록한다.
				Test.AddInfo(FString::Printf(TEXT("[ParallelBarrels] Rank=%d | Distance=%.0f | Shots=%d | Hits=%d | HitRate=%.2f%% | Damage=%.2f | Relative=%.2f%%"),
					Rank,Distance,ShotCount,HitCount,HitRate,ActualDamage,DamageRatio));

				return bPassed;
			});
	}

	/**
	 * 병렬 총열 A/B 비교 실험의 공통 측정 거리.
	 * 기존 측정 조건을 유지하여 피해 계산 방식에 따른
	 * 전투 효율 차이만 비교할 수 있도록 한다.
	 *
	 * 단위는 Unreal Engine 기본 거리 단위인 cm이다.
	 */
	static constexpr float ParallelBarrelsDistances[] = {100.0f, 200.0f, 300.0f, 500.0f, 1000.0f, 1500.0f};

	/**
	 * 기존 병렬 총열 A안의 거리별 실제 적중 수.
	 *
	 * 행은 강화 단계 I, II, III에 대응한다.
	 * 열은 ParallelBarrelsDistances의 측정 순서에 대응한다.
	 *
	 * 피해량 계산 방식 변경으로 발사 수와 확산각,
	 * 실제 충돌 결과가 달라지는 문제를 검출한다.
	 */
	static constexpr int32 ParallelBarrelsExpectedHits[][6] =
	{
		// 100, 200, 300, 500, 1000, 1500cm
		{3, 3, 1, 1, 1, 1}, // I
		{5, 3, 1, 1, 1, 1}, // II
		{7, 3, 3, 1, 1, 1} // III
	};

	// 측정 거리와 기대 적중 수의 열 개수가 일치해야 한다.
	static_assert(UE_ARRAY_COUNT(ParallelBarrelsDistances) == UE_ARRAY_COUNT(ParallelBarrelsExpectedHits[0]),
	              "Parallel barrels measurement count mismatch.");

	/**
	 * 병렬 총열 최초 A안의 실험 기준 데이터.
	 *
	 * 실제 게임 데이터가 변경되어도 기존 실험을 재현할 수 있도록
	 * 당시의 발사 수, 확산각 및 공통 피해 배율을 보존한다.
	 */
	struct FParallelBarrelsBaseline
	{
		// 기본 탄환을 제외하고 추가로 발사하는 탄환 수.
		int32 ExtraProjectiles;

		// 전체 부채꼴 확산각.
		float SpreadAngle;

		// 모든 탄환에 동일하게 적용하던 기존 피해 배율.
		float DamageMultiplier;
	};

	/**
	 * 최초 병렬 총열 I, II, III의 데이터테이블 설정.
	 * 기존 A안 실험 재현에만 사용한다.
	 */
	static constexpr FParallelBarrelsBaseline ParallelBarrelsBaseline[] =
	{
		{ 2, 24.0f, 0.55f },
		{ 4, 40.0f, 0.40f },
		{ 6, 54.0f, 0.33f }
	};

	// 기존 적중 수 기준 데이터와 강화 단계 개수가 일치해야 한다.
	static_assert(UE_ARRAY_COUNT(ParallelBarrelsBaseline) == UE_ARRAY_COUNT(ParallelBarrelsExpectedHits),
		"Parallel barrels baseline rank count mismatch.");

	/**
	 * 기존 병렬 총열 비교 실험용 무기 개조 수치를 생성한다.
	 *
	 * 실제 게임 데이터테이블의 변경과 관계없이
	 * 동일한 발사 조건을 재현하기 위해 사용한다.
	 */
	static bool TryBuildParallelBarrelsBaseline(FAutomationTestBase& Test, int32 Rank, FWeaponMods& OutMods)
	{
		// 강화 단계 유효성 검사 이후 배열에 접근한다.
		if (!Test.TestTrue(TEXT("병렬 총열 기준 데이터 강화 단계 검증"),
			Rank >= 1 && Rank <= static_cast<int32>(UE_ARRAY_COUNT(ParallelBarrelsBaseline))))
		{
			return false;
		}

		// 최초 실험 당시의 강화 단계별 설정을 조회한다.
		const FParallelBarrelsBaseline& Baseline = ParallelBarrelsBaseline[Rank - 1];

		// 기본 생성값을 사용하여 나머지 무기 개조 수치를 초기화한다.
		FWeaponMods Mods;

		Mods.ExtraProjectiles = Baseline.ExtraProjectiles;
		Mods.SpreadAngle = Baseline.SpreadAngle;
		Mods.DamageMultiplier = Baseline.DamageMultiplier;

		// A안에서는 모든 탄환이 동일한 피해량을 갖는다.
		Mods.ExtraDamageMultiplier = 1.0f;

		// 정상적으로 구성된 경우에만 출력값을 변경한다.
		OutMods = Mods;

		return true;
	}

	/**
	 * 병렬 총열 검증에 사용할 데이터의 출처.
	 */
	enum class EParallelBarrelsSource : uint8
	{
		// 최초 발사 조건에 실험용 피해 배율을 적용한다.
		Experiment,

		// 실제 게임 데이터테이블에서 조회한 수치를 그대로 사용한다.
		GameData
	};

	/**
	 * 병렬 총열 B안의 피해 배율 비교 실험 설정.
	 *
	 * 동일한 발사 및 충돌 환경에서 추가 탄환의
	 * 강화 단계별 피해 배율만 변경하여 비교한다.
	 */
	struct FParallelBarrelsVariant
	{
		// 실행 로그에서 실험 방식을 구분하기 위한 이름.
		const TCHAR* Name;

		// 병렬 총열 I, II, III의 추가 탄환 피해 배율.
		float ExtraDamageMultipliers[3];

		// 기본 공격력 20을 기준으로 한 추가 탄환 1발의 기대 피해량.
		// 배율 설정과 별개로 기대값을 정의하여 잘못된 설정을 검출한다.
		float ExpectedExtraDamage[3];
	};

	/**
	 * B-1 고정형.
	 * 모든 강화 단계에서 추가 탄환의 피해 배율을 25%로 유지한다.
	 */
	static constexpr FParallelBarrelsVariant ParallelBarrelsB1 =
	{
		TEXT("ParallelB1"),

		// 추가 탄환 피해 배율.
		{ 0.25f, 0.25f, 0.25f },

		// 기본 공격력 20 기준 추가 탄환 기대 피해량.
		{ 5.0f, 5.0f, 5.0f }
	};

	/**
	 * B-2 성장형.
	 * 강화 단계가 상승할수록 추가 탄환의 피해 배율도 증가한다.
	 */
	static constexpr FParallelBarrelsVariant ParallelBarrelsB2 =
	{
		TEXT("ParallelB2"),

		// 추가 탄환 피해 배율.
		{ 0.20f, 0.25f, 0.30f },

		// 기본 공격력 20 기준 추가 탄환 기대 피해량.
		{ 4.0f, 5.0f, 6.0f }
	};

	// 기존 거리별 적중 결과와 실험 설정의 강화 단계 수가
	// 서로 다르면 컴파일 단계에서 문제를 검출한다.
	static_assert(
		UE_ARRAY_COUNT(ParallelBarrelsExpectedHits) ==
		UE_ARRAY_COUNT(ParallelBarrelsB1.ExtraDamageMultipliers),
		"Parallel barrels multiplier rank count mismatch.");

	static_assert(
		UE_ARRAY_COUNT(ParallelBarrelsExpectedHits) ==
		UE_ARRAY_COUNT(ParallelBarrelsB1.ExpectedExtraDamage),
		"Parallel barrels expected damage rank count mismatch.");

	/**
	 * 최초 병렬 총열 A안의 거리별 전투 효율을 검증한다.
	 * 게임 데이터테이블과 독립된 기준 데이터를 사용한다.
	 */
	static bool VerifyParallelBarrelsRank(FAutomationTestBase& Test, int32 Rank)
	{
		FWeaponMods Mods;

		// 실제 게임 데이터가 변경되어도
		// 최초 A안의 발사 조건을 유지한다.
		if (!TryBuildParallelBarrelsBaseline(Test, Rank, Mods))
		{
			return false;
		}

		bool bPassed = true;

		// 기존 6개 측정 거리와 실제 충돌 검증 함수를 재사용한다.
		for (const float Distance : ParallelBarrelsDistances)
		{
			bPassed &= VerifyParallelBarrelsDistance(Test, Rank, Distance, Mods);
		}

		return bPassed;
	}

	/**
	 * 병렬 총열 실험 설정 또는 실제 게임 데이터를 이용하여
	 * 강화 단계별 발사 수, 적중 수 및 누적 피해량을 검증한다.
	 */
	template <typename TFireFunction>
	static bool VerifyParallelBarrelsVariantB(FAutomationTestBase& Test, int32 Rank, const FParallelBarrelsVariant& Variant,
		TFireFunction FireFunction, EParallelBarrelsSource DataSource = EParallelBarrelsSource::Experiment)
	{
		// 측정 결과 배열에 접근하기 전에 강화 단계를 검증한다.
		if (!Test.TestTrue(TEXT("병렬 총열 B안 강화 단계 유효성"),
			Rank >= 1 && Rank <= static_cast<int32>(UE_ARRAY_COUNT(ParallelBarrelsExpectedHits))))
		{
			return false;
		}

		FWeaponMods Mods;

		// 실험과 실제 게임 데이터 검증 경로를 구분한다.
		const bool bUseGameData = DataSource == EParallelBarrelsSource::GameData;

		if (bUseGameData)
		{
			// 실제 게임 데이터의 평가 결과를 그대로 가져온다.
			if (!TryGetParallelBarrelsMods(Test, Rank, Mods))
			{
				return false;
			}
		}
		else
		{
			// 비교 실험은 기존 발사 조건을 독립적으로 재현한다.
			if (!TryBuildParallelBarrelsBaseline(Test, Rank, Mods))
			{
				return false;
			}
		}

		// 강화 단계는 1부터 시작하고 배열 인덱스는 0부터 시작한다.
		// 함수 진입 시 강화 단계의 유효성을 검증한 이후 사용한다.
		const int32 RankIndex = Rank - 1;

		// 기본 탄환은 모든 강화 단계에서 기존 공격력을 유지한다.
		constexpr float BaseMultiplier = 1.0f;

		// 실험 설정에서 현재 강화 단계의 추가 탄환 피해 배율을 조회한다.
		const float ExtraMultiplier = Variant.ExtraDamageMultipliers[RankIndex];

		// 실제 피해량 계산과 독립적으로 정의한 기대값을 조회한다.
		const float ExpectedExtraDamage = Variant.ExpectedExtraDamage[RankIndex];

		if (bUseGameData)
		{
			// 실제 게임 데이터는 수치를 덮어쓰지 않는다.
			// 데이터테이블에 입력된 값을 기대 설정과 직접 비교한다.
			const FParallelBarrelsBaseline& Baseline = ParallelBarrelsBaseline[RankIndex];

			bool bValid = true;

			bValid &= Test.TestTrue(TEXT("실제 병렬 총열 기본탄 피해 배율"),
				FMath::IsNearlyEqual(Mods.DamageMultiplier, BaseMultiplier, 0.0001f));

			bValid &= Test.TestTrue(TEXT("실제 병렬 총열 추가탄 피해 배율"),
				FMath::IsNearlyEqual(Mods.ExtraDamageMultiplier, ExtraMultiplier, 0.0001f));

			bValid &= Test.TestTrue(TEXT("실제 병렬 총열 확산각 유지"),
				FMath::IsNearlyEqual(Mods.SpreadAngle, Baseline.SpreadAngle, 0.0001f));

			bValid &= Test.TestEqual(TEXT("실제 병렬 총열 추가 탄환 수"), Mods.ExtraProjectiles, Baseline.ExtraProjectiles);

			if (!bValid)
			{
				return false;
			}
		}
		else
		{
			// 실험 경로에서만 피해 배율을 변경한다.
			Mods.DamageMultiplier = BaseMultiplier;
			Mods.ExtraDamageMultiplier = ExtraMultiplier;
		}

		// 기존 발사 수가 유지되는지 독립적으로 검증한다.
		const int32 ExpectedShots = Rank * 2 + 1;

		if (!Test.TestEqual(TEXT("병렬 총열 B안 강화 단계별 발사 수"), Mods.ExtraProjectiles + 1, ExpectedShots))
		{
			return false;
		}

		// 기존 기본 공격 테스트에서 사용하는 기본 피해량.
		constexpr float BaseDamage = 20.0f;

		// 설정된 추가 탄환 피해 배율과 기대 피해량의 일관성을 검증한다.
		// 실험 데이터를 잘못 입력한 경우 실제 발사 전에 검출한다.
		if (!Test.TestTrue(FString::Printf(TEXT("%s Rank%d 추가 탄환 피해 배율 검증"), Variant.Name, Rank),
			FMath::IsNearlyEqual(BaseDamage * ExtraMultiplier, ExpectedExtraDamage, 0.01f)))
		{
			return false;
		}

		bool bPassed = true;

		// 기존 A안과 동일한 6개 거리에서 측정한다.
		for (int32 Index = 0; Index < static_cast<int32>(UE_ARRAY_COUNT(ParallelBarrelsDistances)); ++Index)
		{
			const float Distance = ParallelBarrelsDistances[Index];

			// 동일한 강화 단계와 거리에서 측정한 기존 적중 수를 사용한다.
			const int32 ExpectedHits = ParallelBarrelsExpectedHits[RankIndex][Index];

			// 적중하지 않고 남아 있어야 하는 투사체 수.
			const int32 ExpectedRemaining = ExpectedShots - ExpectedHits;

			// 중앙 기본 탄환 1발을 제외한 추가 탄환의 적중 수.
			const int32 ExtraHits = ExpectedHits - 1;

			// 중앙 기본 탄환과 추가 탄환의 기대 피해량을 합산한다.
			// 실제 개별 탄환 피해량 계산 함수는 사용하지 않는다.
			const float ExpectedDamage = BaseDamage + ExtraHits * ExpectedExtraDamage;

			// 실제 게임 데이터와 비교 실험 결과를 로그에서 구분한다.
			const TCHAR* CaseName = bUseGameData ? TEXT("ParallelLive") : Variant.Name;

			const FString Label = FString::Printf(TEXT("%s_Rank%d_Distance%.0f"), CaseName, Rank, Distance);

			// 기존 실제 기본 공격 검증 헬퍼를 재사용한다.
			bPassed &= VerifyBasicFireDamage(Test, Label, Mods, Distance, ExpectedShots, ExpectedRemaining,
				ExpectedDamage, FireFunction);
		}

		return bPassed;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireDefaultTest, "ProjectYakuza.Growth.BasicFire.Default",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireDefaultTest::RunTest(const FString& Parameters)
{
	FWeaponModTestContext Context;

	// 테스트 성공 여부와 관계없이 임시 World를 정리한다.
	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("기본 공격 테스트 환경 생성"),
		Context.InitializeWeaponTest()))
	{
		return false;
	}

	UProjectileSubsystem* Subsystem = Context.World->GetSubsystem<UProjectileSubsystem>();

	if (!TestNotNull(TEXT("투사체 서브시스템 생성"), Subsystem))
	{
		return false;
	}

	bool bPassed = true;

	// 1. 성장 컴포넌트가 없는 기존 Actor를 생성한다.
	AActor* PlainActor = Context.World->SpawnActor<AActor>();

	if (!TestNotNull(TEXT("일반 Actor 생성"), PlainActor))
	{
		return false;
	}

	const FProjectileSpawnParams PlainParams = BasicFireTest::MakeParams(PlainActor);

	// 성장 시스템이 없는 경우에도 기존 기본 공격을 유지해야 한다.
	bPassed &= BasicFireTest::VerifyShot(*this, TEXT("NoGrowth"), Subsystem, PlainParams, 1, &UGA_BasicFire::FireWithWeaponMods);

	// 2. 성장 컴포넌트는 존재하지만 무기 개조는 없는 상태이다.
	const FProjectileSpawnParams GrowthParams = BasicFireTest::MakeParams(Context.Owner);

	bPassed &= TestEqual(TEXT("초기 추가 탄환 수"), Context.Growth->GetWeaponMods().ExtraProjectiles, 0);

	bPassed &= BasicFireTest::VerifyShot(*this, TEXT("NoWeaponMods"), Subsystem,
		GrowthParams, 1, &UGA_BasicFire::FireWithWeaponMods);

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireMultiShotTest, "ProjectYakuza.Growth.BasicFire.MultiShot",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireMultiShotTest::RunTest(const FString& Parameters)
{
	{
		// 실제 기본 공격의 탄환별 피해량 적용을 검증한다.
		FWeaponMods Mods;

		// 기본탄 1발과 추가 탄환 6발을 부채꼴로 발사한다.
		Mods.ExtraProjectiles = 6;
		Mods.SpreadAngle = 54.0f;

		// 추가 탄환은 기본 피해량의 25%를 적용한다.
		Mods.ExtraDamageMultiplier = 0.25f;

		const auto Fire = &UGA_BasicFire::FireWithWeaponMods;

		bool bIntegrationPassed = true;

		// 근거리에서는 모든 탄환이 적중해야 한다.
		// 기본탄 20 + 추가 탄환 5 × 6 = 50
		bIntegrationPassed &= BasicFireTest::VerifyBasicFireDamage(*this, TEXT("ParallelNear"), Mods,
			100.0f, 7, 0, 50.0f, Fire);

		// 원거리에서는 중앙 기본탄만 적중해야 한다.
		// 추가 탄환이 빗나가더라도 기본 피해량은 유지한다.
		bIntegrationPassed &= BasicFireTest::VerifyBasicFireDamage(*this, TEXT("ParallelFar"),
			Mods, 500.0f, 7, 6, 20.0f, Fire);

		// 공격력 증가와 병렬 총열의 조합을 검증한다.
		// 기본탄 36 + 추가 탄환 9 × 6 = 90
		Mods.DamageMultiplier = 1.8f;

		bIntegrationPassed &= BasicFireTest::VerifyBasicFireDamage(*this, TEXT("ParallelDamageCombo"), Mods,
			100.0f, 7, 0, 90.0f, Fire);

		// 병렬 총열 B-1 고정형과 B-2 성장형의 전투 효율을 비교한다.
		// 각 실험은 3개 강화 단계와 6개 측정 거리를 사용한다.
		// B-1 18개와 B-2 18개를 합산하여 총 36개 조건을 검증한다.
		for (int32 Rank = 1; Rank <= 3; ++Rank)
		{
			// B-1: 모든 강화 단계에서 추가 탄환 피해 배율 25% 유지.
			bIntegrationPassed &= BasicFireTest::VerifyParallelBarrelsVariantB(*this, Rank,
				BasicFireTest::ParallelBarrelsB1, Fire);

			// B-2: 강화 단계별 추가 탄환 피해 배율 20%, 25%, 30% 적용.
			bIntegrationPassed &= BasicFireTest::VerifyParallelBarrelsVariantB(*this, Rank,
				BasicFireTest::ParallelBarrelsB2, Fire);

			// 실제 DT_WeaponMod의 강화 단계별 설정을 검증한다.
			// B-2 채택 수치를 기대값으로 사용하되
			// 실제 데이터테이블의 값을 변경하지 않고 발사한다.
			bIntegrationPassed &= BasicFireTest::VerifyParallelBarrelsVariantB(*this, Rank,
				BasicFireTest::ParallelBarrelsB2, Fire, BasicFireTest::EParallelBarrelsSource::GameData);
		}

		if (!bIntegrationPassed)
		{
			return false;
		}
	}
	FWeaponModTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("다중 발사 테스트 환경 생성"), Context.InitializeWeaponTest()))
	{
		return false;
	}

	UProjectileSubsystem* Subsystem = Context.World->GetSubsystem<UProjectileSubsystem>();

	if (!TestNotNull(TEXT("투사체 서브시스템 생성"), Subsystem))
	{
		return false;
	}

	// 기존 임시 무기 개조 테이블의 다중 발사 증강을 선택한다.
	Context.PrepareSelection(Context.MultiId);

	if (!TestTrue(TEXT("다중 발사 증강 선택 성공"), Context.Growth->TrySelectAugment(Context.MultiId)))
	{
		return false;
	}

	// 실제 증강 선택 과정에서 무기 개조 캐시가 갱신되었는지 확인한다.
	if (!TestEqual(TEXT("추가 탄환 캐시 갱신"), Context.Growth->GetWeaponMods().ExtraProjectiles, 2))
	{
		return false;
	}

	const FProjectileSpawnParams Params = BasicFireTest::MakeParams(Context.Owner);

	// 기본 탄환 1발과 추가 탄환 2발이 실제로 생성되어야 한다.
	return BasicFireTest::VerifyShot(*this, TEXT("MultiShot"), Subsystem, Params, 3, &UGA_BasicFire::FireWithWeaponMods);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireUpgradeTest, "ProjectYakuza.Growth.BasicFire.Upgrade",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireUpgradeTest::RunTest(const FString& Parameters)
{
	FWeaponModTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("다중 발사 강화 테스트 환경 생성"), Context.InitializeWeaponTest()))
	{
		return false;
	}

	UProjectileSubsystem* Subsystem = Context.World->GetSubsystem<UProjectileSubsystem>();

	if (!TestNotNull(TEXT("투사체 서브시스템 생성"), Subsystem))
	{
		return false;
	}

	// 강화 단계별 추가 탄환 수를 제공하는 임시 커브를 생성한다.
	// 실제 프로젝트 CurveTable 에셋은 변경하지 않는다.
	TStrongObjectPtr<UCurveTable> CurveTable(NewObject<UCurveTable>());

	if (!TestNotNull(TEXT("강화 단계 커브 생성"), CurveTable.Get()))
	{
		return false;
	}

	const FName CurveName(TEXT("TestFireProjectiles"));

	FRichCurve& Curve = CurveTable->AddRichCurve(CurveName);

	Curve.AddKey(1.0f, 2.0f);
	Curve.AddKey(2.0f, 4.0f);
	Curve.AddKey(3.0f, 6.0f);

	// 강화 단계별 탄환 수와 확산각을 가진 무기 개조 데이터를 구성한다.
	FWeaponModRow WeaponRow;

	WeaponRow.ExtraProjectiles.Value = 1.0f;
	WeaponRow.ExtraProjectiles.Curve.CurveTable = CurveTable.Get();
	WeaponRow.ExtraProjectiles.Curve.RowName = CurveName;

	// 실제 확산 방향 계산 경로도 실행되도록 설정한다.
	WeaponRow.SpreadAngle.Value = 60.0f;

	const FName WeaponName(TEXT("TestFireBarrels"));
	const FName AugmentId(TEXT("TestFireUpgrade"));

	Context.WeaponTable->AddRow(WeaponName, WeaponRow);

	Context.AddWeaponAugment(AugmentId, WeaponName);

	const FProjectileSpawnParams Params = BasicFireTest::MakeParams(Context.Owner);

	bool bPassed = true;

	// 동일 증강을 연속으로 획득하여 단계별 발사 수를 검증한다.
	for (int32 Rank = 1; Rank <= 3; ++Rank)
	{
		Context.PrepareSelection(AugmentId);

		if (!TestTrue(FString::Printf(TEXT("%d단계 증강 선택 성공"), Rank), Context.Growth->TrySelectAugment(AugmentId)))
		{
			return false;
		}

		const FWeaponMods Mods = Context.Growth->GetWeaponMods();

		// 동일 증강의 이전 단계 수치가 중복 합산되지 않아야 한다.
		bPassed &= TestEqual(FString::Printf(TEXT("%d단계 보유 상태"), Rank), Context.Growth->GetAugmentRank(AugmentId), Rank);

		bPassed &= TestEqual(FString::Printf(TEXT("%d단계 추가 탄환 수"), Rank), Mods.ExtraProjectiles, Rank * 2);

		// 기본 탄환 1발을 포함한 최종 발사 수를 계산한다.
		const int32 ExpectedCount = 1 + Rank * 2;

		bPassed &= BasicFireTest::VerifyShot(*this, FString::Printf(TEXT("UpgradeRank%d"), Rank), Subsystem,
			Params, ExpectedCount, &UGA_BasicFire::FireWithWeaponMods);
	}

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireFallbackTest, "ProjectYakuza.Growth.BasicFire.Fallback",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireFallbackTest::RunTest(const FString& Parameters)
{
	{
		// 첫 번째 탄환 계산은 성공하지만
		// 두 번째 탄환 계산에서 오버플로가 발생하도록 구성한다.
		FWeaponMods Mods;

		Mods.ExtraProjectiles = 2;
		Mods.SpreadAngle = 0.0f;
		Mods.DamageMultiplier = 1.8f;

		// 유한한 최댓값을 사용하여 입력 검증은 통과시키고
		// 추가 탄환 피해량의 곱셈에서 실패를 유도한다.
		Mods.ExtraDamageMultiplier = std::numeric_limits<float>::max();

		float ProjectileDamage = 0.0f;

		// 기본탄은 정상적으로 계산되어야 한다.
		if (!TestTrue(TEXT("첫 번째 기본탄 피해량 계산 성공"),
			Mods.TryGetProjectileDamage(0, 36.0f, ProjectileDamage)))
		{
			return false;
		}

		if (!TestEqual(TEXT("첫 번째 기본탄 피해량"), ProjectileDamage, 36.0f))
		{
			return false;
		}

		// 추가 탄환은 피해량 오버플로로 계산에 실패해야 한다.
		if (!TestFalse(TEXT("두 번째 추가 탄환 피해량 계산 실패"),
			Mods.TryGetProjectileDamage(1, 36.0f, ProjectileDamage)))
		{
			return false;
		}

		// 계산 도중 실패하더라도 개조 탄환은 생성되지 않고
		// 개조 이전의 기본 공격 1발만 발사되어야 한다.
		if (!BasicFireTest::VerifyBasicFireDamage(*this, TEXT("LateDamageFailure"), Mods, 100.0f, 1,
			0, 20.0f, &UGA_BasicFire::FireWithWeaponMods))
		{
			return false;
		}
	}

	FWeaponModTestContext Context;

	ON_SCOPE_EXIT
	{
		Context.Cleanup();
	};

	if (!TestTrue(TEXT("기본 공격 복귀 테스트 환경 생성"), Context.InitializeWeaponTest()))
	{
		return false;
	}

	UProjectileSubsystem* Subsystem = Context.World->GetSubsystem<UProjectileSubsystem>();

	if (!TestNotNull(TEXT("투사체 서브시스템 생성"), Subsystem))
	{
		return false;
	}

	const FProjectileSpawnParams Params = BasicFireTest::MakeParams(Context.Owner);

	bool bPassed = true;

	// 테스트 전용 캐시에 비정상 데이터를 설정하고
	// 기본 탄환 1발로 복귀하는지 공통으로 확인한다.
	const auto VerifyFallback = [this, &Context, &Params, Subsystem, &bPassed]
		(const FString& Label, const FWeaponMods& InvalidMods)
	{
		Context.SetWeaponModsForTest(InvalidMods);

		bPassed &= BasicFireTest::VerifyShot(*this, Label, Subsystem, Params, 1, &UGA_BasicFire::FireWithWeaponMods);
	};

	// 1. 투사체 수치 계산에 실패하는 경우.
	{
		FWeaponMods Mods;
		Mods.ExtraProjectiles = 2;
		Mods.DamageMultiplier = 0.0f;

		VerifyFallback(TEXT("InvalidDamage"), Mods);
	}

	// 2. 추가 탄환 수가 음수인 경우.
	{
		FWeaponMods Mods;
		Mods.ExtraProjectiles = -1;

		VerifyFallback(TEXT("NegativeProjectiles"), Mods);
	}

	// 3. 최대 허용 발사 수를 초과하는 경우.
	{
		FWeaponMods Mods;
		Mods.ExtraProjectiles = 64;

		VerifyFallback(TEXT("ProjectileOverflow"), Mods);
	}

	// 4. 발사 방향 계산에 실패하는 경우.
	{
		FWeaponMods Mods;
		Mods.ExtraProjectiles = 2;
		Mods.SpreadAngle = 361.0f;

		VerifyFallback(TEXT("InvalidSpread"), Mods);
	}

	// 정상적인 무기 개조 상태로 복구한다.
	Context.SetWeaponModsForTest(FWeaponMods{});

	// 5. 발사 주체가 존재하지 않으면 발사를 차단해야 한다.
	const int32 Before = Subsystem->GetActiveProjectileCount();

	FProjectileSpawnParams InvalidParams = Params;
	InvalidParams.SourceActor = nullptr;

	bPassed &= TestFalse(TEXT("발사 주체 누락 시 발사 차단"), UGA_BasicFire::FireWithWeaponMods(Subsystem, InvalidParams));

	// 6. 투사체 서브시스템이 존재하지 않으면 발사를 차단한다.
	bPassed &= TestFalse(TEXT("서브시스템 누락 시 발사 차단"), UGA_BasicFire::FireWithWeaponMods(nullptr, Params));

	// 7. 피해량이 0인 투사체의 직접 생성을 차단한다.
	// 무기 개조 계산을 우회하여 서브시스템 자체의 검증을 확인한다.
	{
		FProjectileSpawnParams InvalidDamage = Params;
		InvalidDamage.Damage = 0.0f;

		bPassed &= TestFalse(TEXT("피해량 0인 투사체 생성 차단"),Subsystem->SpawnProjectile(InvalidDamage));
	}

	// 8. 음수 피해량을 가진 투사체의 생성을 차단한다.
	{
		FProjectileSpawnParams NegativeDamage = Params;
		NegativeDamage.Damage = -1.0f;

		bPassed &= TestFalse(TEXT("음수 피해량 투사체 생성 차단"),Subsystem->SpawnProjectile(NegativeDamage));
	}

	// 9. 음수 관통 횟수를 가진 투사체의 생성을 차단한다.
	{
		FProjectileSpawnParams InvalidPierce = Params;
		InvalidPierce.PierceCount = -1;

		bPassed &= TestFalse(TEXT("음수 관통 횟수 투사체 생성 차단"),Subsystem->SpawnProjectile(InvalidPierce));
	}

	// 발사 실패 시 잘못된 투사체가 추가되지 않아야 한다.
	bPassed &= TestEqual(TEXT("발사 실패 시 투사체 수 유지"), Subsystem->GetActiveProjectileCount(), Before);

	AddInfo(FString::Printf(TEXT("[BasicFireFallback] FallbackCases=5 | RejectedCases=5 | Passed=%s"),
		bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireGASSingleHitTest,"ProjectYakuza.Growth.BasicFire.GASSingleHit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireGASSingleHitTest::RunTest(const FString& Parameters)
{
	// 기본 공격 1발이 실제 GAS 체력을 20 감소시키는지 검증한다.
	return BasicFireTest::VerifyGASDamage(*this,1,20.0f);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireGASMultiHitTest,"ProjectYakuza.Growth.BasicFire.GASMultiHit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireGASMultiHitTest::RunTest(const FString& Parameters)
{
	// 병렬 총열 III의 발당 피해량을 기준으로
	// 7발이 동일한 프레임에 적중했을 때 피해 누적을 검증한다.
	return BasicFireTest::VerifyGASDamage(*this,7,6.6f);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireMassSingleHitTest,"ProjectYakuza.Growth.BasicFire.MassSingleHit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireMassSingleHitTest::RunTest(const FString& Parameters)
{
	// 기본 공격 1발이 Mass 적의 체력을 20 감소시키는지 검증한다.
	return BasicFireTest::VerifyMassDamage(*this,1,20.0f);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireMassMultiHitTest,"ProjectYakuza.Growth.BasicFire.MassMultiHit",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireMassMultiHitTest::RunTest(const FString& Parameters)
{
	// 병렬 총열 III의 발당 피해량을 적용한다.
	// 동일한 Mass 적에게 7발이 같은 Tick에 적중했을 때
	// 모든 투사체의 피해가 누적되는지 검증한다.
	return BasicFireTest::VerifyMassDamage(*this,7,6.6f);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireParallelBarrelsRank1Test,"ProjectYakuza.Growth.BasicFire.ParallelBarrelsRank1",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireParallelBarrelsRank1Test::RunTest(const FString& Parameters)
{
	// 병렬 총열 1단계의 거리별 적중률 및 피해량 검증
	return BasicFireTest::VerifyParallelBarrelsRank(*this,1);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireParallelBarrelsRank2Test,"ProjectYakuza.Growth.BasicFire.ParallelBarrelsRank2",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireParallelBarrelsRank2Test::RunTest(const FString& Parameters)
{
	// 병렬 총열 2단계의 거리별 적중률 및 피해량 검증
	return BasicFireTest::VerifyParallelBarrelsRank(*this,2);
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBasicFireParallelBarrelsRank3Test,"ProjectYakuza.Growth.BasicFire.ParallelBarrelsRank3",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FBasicFireParallelBarrelsRank3Test::RunTest(const FString& Parameters)
{
	// 병렬 총열 3단계의 거리별 적중률 및 피해량 검증
	return BasicFireTest::VerifyParallelBarrelsRank(*this,3);
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
