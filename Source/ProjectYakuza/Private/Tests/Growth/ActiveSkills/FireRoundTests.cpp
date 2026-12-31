#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "GA_FireRoundTest.h"

#include "Algo/Find.h"
#include "Engine/DataTable.h"
#include "Growth/AugmentTypes.h"
#include "UObject/UnrealType.h"

#include "Misc/AutomationTest.h"
#include "Misc/ScopeExit.h"

#include "Tests/Growth/Shared/GrowthTestHelpers.h"
#include "Tests/Growth/Shared/GrowthTestCharacter.h"
#include "Tests/Growth/Projectiles/ProjectilePierceTestHelpers.h"

#include "AbilitySystemComponent.h"
#include "GameplayAbilitySpec.h"
#include "GameplayEffect.h"

#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "AbilitySystem/Tasks/AbilityTask_AimSkill.h"

#include "Combat/Projectile/ProjectileSubsystem.h"
#include "Combat/Targeting/SkillAim.h"

#include "Combat/Enemy/MassEnemySubsystem.h"
#include "Combat/Enemy/EnemySimulationFragment.h"

#include "Character/EnemyCharacter.h"

#include "Engine/World.h"

#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"

#include "UObject/UObjectIterator.h"

namespace FireRoundRankTest
{
	/**
	 * 실제 화염탄 에셋의 강화 단계별 검증 조건.
	 *
	 * 기대 체력은 실제 CurveTable과 독립적으로 관리한다.
	 * 잘못된 밸런스 데이터가 등록되면 테스트가 실패해야 한다.
	 */
	struct FCase
	{
		const TCHAR* Name;
		int32 Rank;
		float ExpectedHealth;
	};

	// 초기 체력 100 기준.
	// 근거리는 3발, 원거리는 1발 명중한다.
	static constexpr FCase Cases[] =
	{
		{ TEXT("GasRank1Near"), 1, 40.0f },
		{ TEXT("GasRank1Far"),  1, 80.0f },

		{ TEXT("GasRank2Near"), 2, 25.0f },
		{ TEXT("GasRank2Far"),  2, 75.0f },

		{ TEXT("GasRank3Near"), 3, 10.0f },
		{ TEXT("GasRank3Far"),  3, 70.0f },

		{ TEXT("MassRank1Near"), 1, 40.0f },
		{ TEXT("MassRank1Far"),  1, 80.0f },

		{ TEXT("MassRank2Near"), 2, 25.0f },
		{ TEXT("MassRank2Far"),  2, 75.0f },

		{ TEXT("MassRank3Near"), 3, 10.0f },
		{ TEXT("MassRank3Far"),  3, 70.0f }
	};
}

/**
 * 화염탄의 실제 GAS 시전 및 투사체 피해 검증.
 *
 * 발사 성공과 실패, 쿨다운 적용,
 * GAS 및 Mass 적의 거리별 피격 결과를 검사한다.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FFireRoundTest, "ProjectYakuza.Growth.ActiveSkill.FireRound",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter
)

void FFireRoundTest::GetTests(
	TArray<FString>& OutBeautifiedNames,
	TArray<FString>& OutTestCommands) const
{
	const TCHAR* Cases[] =
	{
		TEXT("Volley"),
		TEXT("Cancel"),
		TEXT("MissingDamageGE"),
		TEXT("InvalidCount"),
		TEXT("GasNear"),
		TEXT("GasFar"),
		TEXT("MassNear"),
		TEXT("MassFar")
	};

	// 독립적인 8개 테스트로 등록한다.
	for (const TCHAR* CaseName : Cases)
	{
		OutBeautifiedNames.Add(CaseName);
		OutTestCommands.Add(CaseName);
	}

	// 실제 화염탄 BP를 이용하는 강화 단계별 테스트를 추가한다.
	for (const FireRoundRankTest::FCase& Entry : FireRoundRankTest::Cases)
	{
		OutBeautifiedNames.Add(Entry.Name);
		OutTestCommands.Add(Entry.Name);
	}
}

bool FFireRoundTest::RunTest(const FString& Parameters)
{
	using namespace ProjectilePierceTest;

	// 현재 실행 중인 테스트가 실제 에셋 기반 검증인지 확인한다.
	// 기존 8종의 테스트에는 대응하는 조건이 없으므로 nullptr을 반환한다.
	const FireRoundRankTest::FCase* RankCase =
		Algo::FindByPredicate(FireRoundRankTest::Cases, [&Parameters](const FireRoundRankTest::FCase& Entry)
		{
			return Parameters == Entry.Name;
		});

	const bool bUseAsset = RankCase != nullptr;

	// 기존 테스트는 1단계를 유지한다.
	const int32 Rank = bUseAsset ? RankCase->Rank : 1;

	// 기존 성장 시스템의 독립 테스트 월드를 재사용한다.
	UWorld* World = GrowthTest::CreateTestWorld();

	if (!TestNotNull(TEXT("화염탄 테스트 월드 생성"), World))
	{
		return false;
	}

	// 테스트 실패 여부와 관계없이 생성한 월드를 정리한다.
	ON_SCOPE_EXIT
	{
		GrowthTest::DestroyTestWorld(World);
	};

	FActorSpawnParameters SpawnParams;

	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	// 실제 플레이어의 GAS와 전투 기능을 상속한
	// 기존 테스트용 캐릭터를 사용한다.
	AGrowthTestCharacter* Player =
		World->SpawnActor<AGrowthTestCharacter>(FVector(0.0, 0.0, 100.0), FRotator::ZeroRotator, SpawnParams);

	if (!TestNotNull(TEXT("테스트 플레이어 생성"), Player))
	{
		return false;
	}

	APlayerController* PC = World->SpawnActor<APlayerController>();

	if (!TestNotNull(TEXT("테스트 컨트롤러 생성"), PC))
	{
		return false;
	}

	// 독립 테스트 월드에서도 LocalOnly 실행 정책을
	// 만족하도록 로컬 컨트롤러를 구성한다.
	PC->SetAsLocalPlayerController();
	PC->Possess(Player);

	if (!TestTrue(TEXT("로컬 플레이어 소유 확인"), Player->IsLocallyControlled()))
	{
		return false;
	}

	// 기본 공격 탄환이 화염탄 측정에 섞이지 않도록 한다.
	Player->StopAutoAttack();

	UAbilitySystemComponent* ASC = Player->GetAbilitySystemComponent();

	UProjectileSubsystem* Projectiles = World->GetSubsystem<UProjectileSubsystem>();

	if (!TestNotNull(TEXT("플레이어 ASC"), ASC) || !TestNotNull(TEXT("투사체 서브시스템"), Projectiles))
	{
		return false;
	}

	// Possess 이후 갱신된 플레이어 정보를 GAS에 전달한다.
	ASC->InitAbilityActorInfo(Player, Player);

	ASC->SetNumericAttributeBase(UBaseAttributeSet::GetMaxHealthAttribute(), 100.0f);

	ASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(), 100.0f);

	if (!TestEqual(TEXT("초기 투사체 수"), Projectiles->GetActiveProjectileCount(), 0))
	{
		return false;
	}

	// 기존 기본 공격에서 사용하는 실제 피해 GE.
	UClass* DamageEffect = LoadClass<UGameplayEffect>(
		nullptr, TEXT("/Game/Game/AbilitySystem/Effects/GE_ProjectileDamage.GE_ProjectileDamage_C"));

	// 기존 GAS 공용 쿨다운 GE.
	UClass* CooldownEffect = LoadClass<UGameplayEffect>(
		nullptr, TEXT("/Game/Game/AbilitySystem/Effects/GE_CommonCooldown.GE_CommonCooldown_C"));

	if (!TestNotNull(TEXT("투사체 피해 GE 로드"), DamageEffect) || !TestNotNull(TEXT("공용 쿨다운 GE 로드"), CooldownEffect))
	{
		return false;
	}

	// 화염탄 CPP에 등록한 네이티브 태그를 조회한다.
	const FGameplayTag CooldownTag = FGameplayTag::RequestGameplayTag(FName(TEXT("Cooldown.FireRound")), false);

	if (!TestTrue(TEXT("화염탄 쿨다운 태그"), CooldownTag.IsValid()))
	{
		return false;
	}

	// 기존 실패 조건 테스트에는 테스트 전용 GA를 사용한다.
	TSubclassOf<UGameplayAbility> AbilityClass = UGA_FireRoundTest::StaticClass();

	if (bUseAsset)
	{
		// 실제 게임에서 사용하는 증강 데이터 테이블을 조회한다.
		const UDataTable* AugmentTable = LoadObject<UDataTable>(nullptr, TEXT("/Game/Game/Gameplay/Growth/Data/DT_Augment.DT_Augment"));

		if (!TestNotNull(TEXT("실제 증강 테이블 로드"), AugmentTable))
		{
			return false;
		}

		// 화염탄 증강에 등록된 실제 GameplayAbility를 사용한다.
		const FAugmentRow* Row = AugmentTable->FindRow<FAugmentRow>(FName(TEXT("FireRound")), TEXT("FFireRoundTest"));

		if (!TestNotNull(TEXT("화염탄 증강 데이터 조회"), Row))
		{
			return false;
		}

		if (!TestTrue(TEXT("화염탄 액티브 분류"),
			Row->Kind == EAugmentKind::Active))
		{
			return false;
		}

		if (!TestEqual(TEXT("화염탄 최대 강화 단계"), Row->MaxRank, 3))
		{
			return false;
		}

		UClass* RegisteredClass = Row->AbilityClass.Get();

		if (!TestNotNull(TEXT("화염탄 GA 클래스 등록"), RegisteredClass))
		{
			return false;
		}

		// 다른 종류의 스킬이 잘못 등록된 경우 차단한다.
		if (!TestTrue(TEXT("화염탄 부모 클래스 확인"), RegisteredClass->IsChildOf(UGA_FireRound::StaticClass())))
		{
			return false;
		}

		// 테스트 전용 GA나 다른 자식 BP의 오등록도 검출한다.
		if (!TestEqual(TEXT("실제 화염탄 BP 확인"), RegisteredClass->GetPathName(),
			FString(TEXT("/Game/Game/AbilitySystem/Abilities/GA_FireRound_Player.GA_FireRound_Player_C"))))
		{
			return false;
		}

		AbilityClass = Row->AbilityClass;
	}

	// 지정된 강화 단계로 실제 ASC에 GA를 지급한다.
	const FGameplayAbilitySpecHandle Handle = ASC->GiveAbility(FGameplayAbilitySpec(AbilityClass, Rank));

	if (!TestTrue(TEXT("화염탄 GA 지급"), Handle.IsValid()))
	{
		return false;
	}

	// 테스트가 끝나면 지급한 GA를 제거한다.
	ON_SCOPE_EXIT
	{
		if (IsValid(ASC))
		{
			ASC->CancelAbilityHandle(Handle);
			ASC->ClearAbility(Handle);
		}
	};

	FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handle);

	if (!TestNotNull(TEXT("화염탄 AbilitySpec"), Spec))
	{
		return false;
	}

	// 실제 AbilitySpec에 요청한 강화 단계가 적용됐는지 확인한다.
	if (!TestEqual(TEXT("화염탄 GA 강화 단계"), Spec->Level, Rank))
	{
		return false;
	}

	// 테스트용 GA와 실제 BP가 공통으로 상속하는 부모 클래스로 조회한다.
	UGA_FireRound* Ability = Cast<UGA_FireRound>(Spec->GetPrimaryInstance());

	if (!TestNotNull(TEXT("화염탄 GA 인스턴스"), Ability))
	{
		return false;
	}

	// 테스트 전용 기능이 필요한 경우에만 사용한다.
	UGA_FireRoundTest* TestAbility = nullptr;

	if (!bUseAsset)
	{
		TestAbility = Cast<UGA_FireRoundTest>(Ability);

		if (!TestNotNull(TEXT("테스트 전용 화염탄 GA"), TestAbility))
		{
			return false;
		}

		// 실제 BP의 GE와 쿨다운 설정을 덮어쓰지 않도록 한다.
		TestAbility->ConfigureTest(DamageEffect, CooldownEffect, CooldownTag);
	}

	// 실제 GAS 커밋 성공 횟수를 별도로 측정한다.
	int32 CommitCount = 0;

	const FDelegateHandle CommitHandle = ASC->AbilityCommittedCallbacks.AddLambda(
		[&CommitCount, Ability](UGameplayAbility* CommittedAbility)
		{
			// 다른 Ability의 커밋은 제외한다.
			if (CommittedAbility == Ability)
			{
				++CommitCount;
			}
		});

	// 지역 변수의 수명이 종료되기 전에
	// 커밋 감시 델리게이트를 해제한다.
	ON_SCOPE_EXIT
	{
		if (IsValid(ASC))
		{
			ASC->AbilityCommittedCallbacks.Remove(CommitHandle);
		}
	};

	const bool bCancel = Parameters == TEXT("Cancel");
	const bool bMissingDamageGE = Parameters == TEXT("MissingDamageGE");
	const bool bInvalidCount = Parameters == TEXT("InvalidCount");
	const bool bGas = Parameters.StartsWith(TEXT("Gas"));
	const bool bMass = Parameters.StartsWith(TEXT("Mass"));
	const bool bNear = Parameters.EndsWith(TEXT("Near"));

	// 테스트 전용 GA에서만 피해 GE 누락 상황을 재현한다.
	if (bMissingDamageGE && TestAbility)
	{
		TestAbility->ClearTestDamageEffect();
	}

	// 테스트 전용 GA에서만 최대 발사 수 초과 상황을 재현한다.
	if (bInvalidCount && TestAbility)
	{
		TestAbility->SetTestProjectileCount(65);
	}

	// 거리 외에는 동일한 충돌 조건을 사용한다.
	const double TargetDistance = bNear ? 150.0 : 400.0;

	AEnemyCharacter* GasEnemy = nullptr;

	FMassTestSetup MassSetup;
	FEnemyTarget MassTarget{};

	// 기존 관통 테스트의 GAS 적 생성 환경을 재사용한다.
	if (bGas)
	{
		GasEnemy = SpawnGasEnemy(World, TargetDistance);

		if (!TestNotNull(TEXT("GAS 적 생성"), GasEnemy))
		{
			return false;
		}
	}

	// 기존 관통 테스트의 Mass 적 생성 환경을 재사용한다.
	if (bMass)
	{
		if (!MassSetup.Initialize(*this, World))
		{
			return false;
		}

		MassTarget = MassSetup.Spawn(TargetDistance);

		if (!TestTrue(TEXT("Mass 적 생성"), MassTarget.Entity.IsSet()))
		{
			return false;
		}
	}

	// 실제 GAS 활성화 경로를 사용한다.
	if (!TestTrue(TEXT("화염탄 활성화"), ASC->TryActivateAbility(Handle, false)))
	{
		return false;
	}

	if (!TestTrue(TEXT("화염탄 조준 시작"), Ability->IsAiming()))
	{
		return false;
	}

	// 조준을 시작한 시점에는 아직 비용과 공격이 발생하지 않는다.
	TestEqual(TEXT("조준 중 커밋 횟수"), CommitCount, 0);

	// 실행 횟수는 테스트 전용 GA에서만 직접 측정한다.
	if (TestAbility)
	{
		TestEqual(TEXT("조준 중 실행 횟수"), TestAbility->ExecutionCount, 0);
	}

	TestEqual(TEXT("조준 중 투사체 수"), Projectiles->GetActiveProjectileCount(), 0);

	if (bCancel)
	{
		// 실제 조준 취소 경로를 실행한다.
		Ability->CancelAim();
	}
	else
	{
		UAbilityTask_AimSkill* AimTask = nullptr;

		// 이번 테스트 월드의 화염탄에 연결된
		// 실제 조준 Task만 조회한다.
		for (TObjectIterator<UAbilityTask_AimSkill> It; It; ++It)
		{
			UAbilityTask_AimSkill* Task = *It;

			if (IsValid(Task) && Task->IsActive() && Task->GetWorld() == World &&
				Task->OnAimConfirmed.IsBoundToObject(Ability))
			{
				AimTask = Task;
				break;
			}
		}

		if (!TestNotNull(TEXT("화염탄 조준 Task 조회"), AimTask))
		{
			return false;
		}

		FSkillAimValues AimValues{};

		if (TestAbility)
		{
			// 기존 테스트 전용 GA의 조준 평가 기능을 재사용한다.
			if (!TestTrue(TEXT("화염탄 조준 수치 평가"), TestAbility->GetTestAimValues(AimValues)))
			{
				return false;
			}
		}
		else
		{
			// 실제 BP가 상속받은 조준 설정을 리플렉션으로 조회한다.
			const FStructProperty* AimProperty =
				FindFProperty<FStructProperty>(Ability->GetClass(), TEXT("AimConfig"));

			// 조회한 프로퍼티가 올바른 조준 설정 구조체인지 검사한다.
			if (!TestTrue(TEXT("조준 설정 프로퍼티 확인"), AimProperty && AimProperty->Struct == FSkillAimConfig::StaticStruct()))
			{
				return false;
			}

			// 현재 GA 인스턴스에 적용된 실제 조준 설정을 읽는다.
			const FSkillAimConfig* Config = AimProperty->ContainerPtrToValuePtr<FSkillAimConfig>(Ability);

			if (!TestNotNull(TEXT("실제 BP 조준 설정 조회"), Config))
			{
				return false;
			}

			// 기존 SkillAim의 강화 단계별 수치 계산을 재사용한다.
			if (!TestTrue(TEXT("실제 BP 강화 단계별 조준 수치 평가"), SkillAim::TryEvaluate(*Config, Rank, AimValues)))
			{
				return false;
			}
		}

		// 기존 Task와 동일하게 캐릭터 발 위치를 기준으로 한다.
		const FVector Feet = Player->GetCharacterMovement()->GetActorFeetLocation();

		// 마우스가 시전자 정면 500cm에 있는 상황을 재현한다.
		const FVector Cursor = Feet + FVector(500.0, 0.0, 0.0);

		FSkillAimResult AimResult{};

		if (!TestTrue(TEXT("부채꼴 조준 결과 계산"), SkillAim::TryResolveAim(AimValues, Feet, Cursor, AimResult)))
		{
			return false;
		}

		// 커서가 가까워도 방향형 스킬은 최대 사거리를 사용한다.
		TestEqual(TEXT("화염탄 조준 거리"), AimResult.Distance, 800.0f);
		TestEqual(TEXT("화염탄 전체 확산각"), AimValues.Angle, 60.0f);

		// 실제 부모 GA가 수신하는 확정 이벤트를 전달한다.
		AimTask->OnAimConfirmed.Broadcast(AimResult);
	}

	// 취소 또는 잘못된 설정에서는 발사가 발생하면 안 된다.
	const bool bShouldFire =
		!bCancel && !bMissingDamageGE && !bInvalidCount;

	const int32 ExpectedExecutions = bShouldFire ? 1 : 0;
	const int32 ExpectedProjectiles = bShouldFire ? 5 : 0;

	TestEqual(TEXT("GAS 커밋 횟수"), CommitCount, ExpectedExecutions);

	// 테스트 전용 GA에서만 ExecuteSkill 호출 횟수를 검사한다.
	if (TestAbility)
	{
		TestEqual(TEXT("실제 화염탄 실행 횟수"), TestAbility->ExecutionCount, ExpectedExecutions);
	}
	TestEqual(TEXT("생성된 화염탄 수"), Projectiles->GetActiveProjectileCount(), ExpectedProjectiles);
	TestFalse(TEXT("시전 종료 확인"), Ability->IsActive());
	TestFalse(TEXT("조준 상태 해제"), Ability->IsAiming());
	TestEqual(TEXT("화염탄 쿨다운 태그 적용"), ASC->HasMatchingGameplayTag(CooldownTag), bShouldFire);

	if (TestAbility)
	{
		// 기존 테스트의 실행 로그 형식을 유지한다.
		AddInfo(FString::Printf(TEXT("[FireRound] Case=%s | Commit=%d | Execute=%d | Spawned=%d"),
			*Parameters, CommitCount, TestAbility->ExecutionCount, Projectiles->GetActiveProjectileCount()));
	}
	else
	{
		// 실제 BP에서는 강화 단계와 발사 결과를 기록한다.
		AddInfo(FString::Printf(TEXT("[FireRound Asset] Case=%s | Rank=%d | Commit=%d | Spawned=%d"),
			*Parameters, Rank, CommitCount, Projectiles->GetActiveProjectileCount()));
	}

	// 취소 및 실패 테스트는 여기서 검증을 종료한다.
	if (!bShouldFire)
	{
		return !HasAnyErrors();
	}

	// 정상 발사 이후에는 재사용 대기시간이 존재해야 한다.
	const float RemainingCooldown = Ability->GetCooldownTimeRemaining(ASC->AbilityActorInfo.Get());

	TestTrue(TEXT("화염탄 쿨다운 적용 확인"), RemainingCooldown > 0.0f);

	// 실제 화염탄 BP에 설정된 초기 쿨다운을 검사한다.
	if (bUseAsset)
	{
		TestTrue(TEXT("실제 화염탄 BP 쿨다운 4초"), FMath::IsNearlyEqual(RemainingCooldown, 4.0f, 0.01f));
	}

	// 적이 없는 환경에서 실제 투사체 수명을 검증한다.
	if (Parameters == TEXT("Volley"))
	{
		// 800cm / 1600cm/s = 0.5초.
		Projectiles->Tick(0.49f);

		TestEqual(TEXT("0.49초 이후 탄환 유지"), Projectiles->GetActiveProjectileCount(), 5);

		Projectiles->Tick(0.02f);

		TestEqual(TEXT("수명 종료 후 탄환 제거"), Projectiles->GetActiveProjectileCount(), 0);

		return !HasAnyErrors();
	}

	// 0.3초 동안 480cm를 이동한다.
	// 원거리 테스트 대상인 400cm 지점까지 도달할 수 있다.
	Projectiles->Tick(0.30f);

	// 실제 에셋 테스트는 강화 단계별 기대 체력을 사용한다.
	// 기존 테스트는 1단계 검증 기준을 유지한다.
	const float ExpectedHealth = RankCase ? RankCase->ExpectedHealth : (bNear ? 40.0f : 80.0f);

	const int32 ExpectedRemaining = bNear ? 2 : 4;

	float ActualHealth = -1.0f;

	// GAS 적은 실제 AttributeSet에서 체력을 조회한다.
	if (bGas)
	{
		if (!TestTrue(TEXT("GAS 적 유효성"), IsValid(GasEnemy)))
		{
			return false;
		}

		UAbilitySystemComponent* EnemyASC = GasEnemy->GetAbilitySystemComponent();

		if (!TestNotNull(TEXT("GAS 적 ASC"), EnemyASC))
		{
			return false;
		}

		ActualHealth = EnemyASC->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute());
	}

	// Mass 적은 실제 공간 Grid에서 대상의 체력을 조회한다.
	if (bMass)
	{
		FVector Location;

		if (!TestTrue(TEXT("Mass 적 위치 조회"), MassSetup.Mass->Location(MassTarget, Location)))
		{
			return false;
		}

		bool bFound = false;

		MassSetup.Mass->Visit(Location, Location, 1.0f,
			[&](FMassEntityHandle Entity, const FEnemySimulationFragment& Enemy)
			{
				if (Entity == MassTarget.Entity)
				{
					ActualHealth = Enemy.Health;
					bFound = true;
				}
			});

		if (!TestTrue(TEXT("Mass 체력 Fragment 조회"), bFound))
		{
			return false;
		}
	}

	// 실제 피해량과 수학적 기대값을 비교한다.
	TestTrue(TEXT("거리별 적 체력 검증"), FMath::IsNearlyEqual(ActualHealth, ExpectedHealth, 0.01f));

	// 명중한 탄환만 제거되었는지 함께 확인한다.
	TestEqual(TEXT("충돌 이후 잔여 탄환 수"), Projectiles->GetActiveProjectileCount(), ExpectedRemaining);

	AddInfo(FString::Printf(TEXT("[FireRound Damage] Case=%s | Distance=%.0f | ")
		TEXT("ExpectedHP=%.2f | ActualHP=%.2f | Remaining=%d"),
		*Parameters, TargetDistance, ExpectedHealth, ActualHealth, Projectiles->GetActiveProjectileCount()));

	// 적을 빗나간 탄환도 최대 사거리 도달 후 제거되어야 한다.
	Projectiles->Tick(0.25f);

	TestEqual(TEXT("모든 탄환 수명 종료"), Projectiles->GetActiveProjectileCount(), 0);

	return !HasAnyErrors();
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
