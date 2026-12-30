#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Combat/Projectile/ProjectileTypes.h"
#include "Combat/Enemy/EnemyTarget.h"
#include "Character/EnemyCharacter.h"
#include "Engine/World.h"

// 실제 Mass 적 충돌 후보 탐색 검증
#include "Combat/Projectile/ProjectileCollision.h"
#include "Combat/Enemy/MassEnemySubsystem.h"
#include "Combat/Enemy/EnemySpawner.h"
#include "Combat/Enemy/EnemySimulationFragment.h"
#include "Combat/Enemy/EnemySweep.h"
#include "Combat/Wave/StageWaveData.h"

// 실제 Mass 적 생성에 필요한 메시 및 내비게이션
#include "Engine/SkeletalMesh.h"
#include "NavMesh/RecastNavMesh.h"

// 기존 성장 자동화 테스트의 월드 생성 및 정리 기능
#include "GrowthTestHelpers.h"
#include "Misc/ScopeExit.h"

// 비정상적인 부동소수점 입력 검증
#include <limits>

// 실제 GAS 적의 체력 초기화 및 피해 미적용 검증
#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"

// 테스트용 월드 충돌체 및 중복 충돌 컴포넌트 생성
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/Actor.h"

// 피격 이력 테스트 전용 헬퍼 함수.
namespace ProjectilePierceTest
{
	/**
	 * GAS 적을 나타내는 테스트용 대상 식별자를 생성한다.
	 *
	 * 실제 몬스터 생성이나 게임 월드 초기화 없이
	 * 약한 액터 참조의 기록 및 비교 동작만 검증한다.
	 * 클래스 기본 객체의 상태는 변경하지 않는다.
	 */
	static FEnemyTarget MakeActorTarget()
	{
		AEnemyCharacter* Enemy = GetMutableDefault<AEnemyCharacter>();

		// 기존 TargetingComponent의 GAS 대상 생성 규칙을 따른다.
		return FEnemyTarget{Enemy, nullptr, {}};
	}

	/**
	 * Mass 적을 나타내는 테스트용 대상 식별자를 생성한다.
	 *
	 * 실제 Mass 엔티티를 등록하지 않고
	 * 엔티티 핸들의 인덱스와 일련번호 비교를 검증한다.
	 */
	static FEnemyTarget MakeMassTarget(int32 Index, int32 SerialNumber)
	{
		// 대상 식별에 필요한 유효한 월드 객체 참조만 사용한다.
		// 실제 월드 시뮬레이션은 수행하지 않는다.
		UWorld* World = GetMutableDefault<UWorld>();

		const FMassEntityHandle Entity(Index, SerialNumber);

		// 기존 TargetingComponent의 Mass 대상 생성 규칙을 따른다.
		return FEnemyTarget{nullptr, World, Entity};
	}
}

/**
 * 새로 생성된 투사체의 기본 피격 이력 상태를 검증한다.
 *
 * 관통 증강이 없는 일반 탄환은
 * 관통 횟수와 피격 이력이 모두 없어야 한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectileHitHistoryDefaultTest, "ProjectYakuza.Growth.ProjectilePierce.HitHistoryDefault",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectileHitHistoryDefaultTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	// 별도의 관통 수치를 부여하지 않은 기본 투사체이다.
	FProjectileData Projectile;

	const FEnemyTarget Target = ProjectilePierceTest::MakeActorTarget();

	// 테스트 대상 자체가 유효한지 먼저 확인한다.
	if (!TestTrue(TEXT("테스트 대상 생성"), Target.IsSet()))
	{
		return false;
	}

	// 기본 관통 횟수는 0이어야 한다.
	bPassed &= TestEqual(TEXT("초기 관통 횟수"),
		Projectile.RemainingPierceCount, 0);

	// 새 탄환에는 피격 이력이 존재하지 않아야 한다.
	bPassed &= TestFalse(TEXT("초기 피격 이력 없음"),
		Projectile.HasHitHistory());

	// 아직 적중하지 않은 대상은 조회되지 않아야 한다.
	bPassed &= TestFalse(TEXT("초기 대상 피격 기록 없음"),
		Projectile.HasHitTarget(Target));

	// 관통 횟수가 없으므로 관통 기록을 거부해야 한다.
	bPassed &= TestFalse(TEXT("기본 탄환 관통 기록 차단"),
		Projectile.TryRecordPierce(Target));

	// 기록 실패 이후에도 초기 상태를 유지해야 한다.
	bPassed &= TestFalse(TEXT("기록 실패 후 이력 유지"), Projectile.HasHitHistory());

	bPassed &= TestEqual(TEXT("기록 실패 후 관통 횟수 유지"),
		Projectile.RemainingPierceCount, 0);

	AddInfo(FString::Printf(TEXT("[HitHistoryDefault] Remaining=%d | Passed=%s"),
		Projectile.RemainingPierceCount, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 서로 다른 대상을 정상적으로 관통할 때
 * 피격 이력과 잔여 관통 횟수가 함께 갱신되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectileHitHistoryRecordTest, "ProjectYakuza.Growth.ProjectilePierce.HitHistoryRecord",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectileHitHistoryRecordTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	// 두 대상을 관통할 수 있는 투사체를 준비한다.
	FProjectileData Projectile;
	Projectile.RemainingPierceCount = 2;

	const FEnemyTarget ActorTarget = ProjectilePierceTest::MakeActorTarget();

	const FEnemyTarget MassTarget = ProjectilePierceTest::MakeMassTarget(1, 1);

	// GAS 적을 처음 관통한다.
	bPassed &= TestTrue(TEXT("GAS 대상 관통 기록 성공"), Projectile.TryRecordPierce(ActorTarget));

	bPassed &= TestTrue(TEXT("피격 이력 생성"), Projectile.HasHitHistory());

	bPassed &= TestTrue(TEXT("GAS 대상 기록 확인"), Projectile.HasHitTarget(ActorTarget));

	bPassed &= TestEqual(TEXT("첫 번째 관통 후 잔여 횟수"), Projectile.RemainingPierceCount, 1);

	// 아직 관통하지 않은 Mass 적은 기록되어 있으면 안 된다.
	bPassed &= TestFalse(TEXT("미피격 Mass 대상 확인"), Projectile.HasHitTarget(MassTarget));

	// 두 번째 대상인 Mass 적을 관통한다.
	bPassed &= TestTrue(TEXT("Mass 대상 관통 기록 성공"), Projectile.TryRecordPierce(MassTarget));

	bPassed &= TestEqual(TEXT("두 번째 관통 후 잔여 횟수"), Projectile.RemainingPierceCount, 0);

	// 관통 횟수를 모두 소진해도 기존 피격 이력은 유지한다.
	bPassed &= TestTrue(TEXT("관통 소진 후 기존 GAS 대상 유지"), Projectile.HasHitTarget(ActorTarget));

	bPassed &= TestTrue(TEXT("관통 소진 후 Mass 대상 유지"), Projectile.HasHitTarget(MassTarget));

	bPassed &= TestTrue(TEXT("관통 소진 후 피격 이력 유지"), Projectile.HasHitHistory());

	AddInfo(FString::Printf(TEXT("[HitHistoryRecord] Remaining=%d | Passed=%s"),
		Projectile.RemainingPierceCount, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 동일한 대상에 여러 번 관통 기록을 요청하더라도
 * 최초 한 번만 성공하고 추가 관통 횟수를 소비하지 않는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectileHitHistoryDuplicateTest, "ProjectYakuza.Growth.ProjectilePierce.HitHistoryDuplicate",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectileHitHistoryDuplicateTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	constexpr int32 RepeatCount = 100;

	// GAS와 Mass 대상에 동일한 검증 규칙을 적용한다.
	const auto VerifyDuplicate = [this](const TCHAR* CaseName, const FEnemyTarget& Target)
	{
		FProjectileData Projectile;
		Projectile.RemainingPierceCount = 3;

		const FString Label(CaseName);

		// 최초 관통 기록은 반드시 성공해야 한다.
		if (!TestTrue(Label + TEXT(" - 최초 관통 성공"), Projectile.TryRecordPierce(Target)))
		{
			return false;
		}

		bool bValid = true;

		// 동일 대상을 반복해서 관통하려는 상황을 재현한다.
		for (int32 Index = 0; Index < RepeatCount; ++Index)
		{
			bValid &= TestFalse(FString::Printf(TEXT("%s - %d회차 중복 기록 차단"), CaseName, Index + 1),
				Projectile.TryRecordPierce(Target));
		}

		// 최초 한 번만 관통 횟수가 소비되어야 한다.
		bValid &= TestEqual(Label + TEXT(" - 잔여 관통 횟수 유지"),
			Projectile.RemainingPierceCount, 2);

		// 중복 기록을 거부하더라도 최초 기록은 유지한다.
		bValid &= TestTrue(Label + TEXT(" - 최초 기록 보존"),
			Projectile.HasHitTarget(Target));

		return bValid;
	};

	bPassed &= VerifyDuplicate(TEXT("GAS"), ProjectilePierceTest::MakeActorTarget());

	bPassed &= VerifyDuplicate(TEXT("Mass"), ProjectilePierceTest::MakeMassTarget(1, 1));

	AddInfo(FString::Printf(TEXT("[HitHistoryDuplicate] Repeats=%d | Passed=%s"),
		RepeatCount, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 유효하지 않은 대상과 잘못된 관통 횟수를 차단하고
 * 실패 이후에도 기존 피격 이력이 유지되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectileHitHistoryInvalidTest, "ProjectYakuza.Growth.ProjectilePierce.HitHistoryInvalid",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectileHitHistoryInvalidTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	FProjectileData Projectile;
	Projectile.RemainingPierceCount = 2;

	const FEnemyTarget ValidTarget = ProjectilePierceTest::MakeActorTarget();

	// 실패 전 기존 피격 이력을 구성한다.
	if (!TestTrue(TEXT("기존 관통 기록 생성"), Projectile.TryRecordPierce(ValidTarget)))
	{
		return false;
	}

	// 1. 액터와 Mass 정보가 모두 없는 대상.
	const FEnemyTarget EmptyTarget{};

	bPassed &= TestFalse(TEXT("빈 대상 기록 차단"), Projectile.TryRecordPierce(EmptyTarget));

	// 2. 월드 참조가 없는 Mass 대상.
	const FEnemyTarget MissingWorld{nullptr, nullptr, FMassEntityHandle(1, 1)};

	bPassed &= TestFalse(TEXT("월드 없는 Mass 대상 차단"), Projectile.TryRecordPierce(MissingWorld));

	// 3. 유효한 엔티티 핸들이 없는 Mass 대상.
	const FEnemyTarget InvalidEntity = ProjectilePierceTest::MakeMassTarget(0, 0);

	bPassed &= TestFalse(TEXT("유효하지 않은 Mass 핸들 차단"), Projectile.TryRecordPierce(InvalidEntity));

	// 잘못된 요청 이후에도 기존 상태를 유지해야 한다.
	bPassed &= TestEqual(TEXT("실패 후 관통 횟수 보존"), Projectile.RemainingPierceCount, 1);

	bPassed &= TestTrue(TEXT("실패 후 기존 피격 이력 보존"), Projectile.HasHitTarget(ValidTarget));

	// 4. 음수 관통 횟수를 가진 비정상적인 투사체.
	FProjectileData NegativeProjectile;
	NegativeProjectile.RemainingPierceCount = -1;

	bPassed &= TestFalse(TEXT("음수 관통 횟수 기록 차단"), NegativeProjectile.TryRecordPierce(ValidTarget));

	bPassed &= TestEqual(TEXT("음수 입력 상태 변경 방지"), NegativeProjectile.RemainingPierceCount, -1);

	bPassed &= TestFalse(TEXT("음수 관통 시 이력 생성 방지"), NegativeProjectile.HasHitHistory());

	AddInfo(FString::Printf(TEXT("[HitHistoryInvalid] Cases=4 | Passed=%s"),
		bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 동일한 적을 여러 탄환이 공격하더라도
 * 각 탄환의 피격 이력이 독립적으로 관리되는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectileHitHistoryIndependentTest, "ProjectYakuza.Growth.ProjectilePierce.HitHistoryIndependent",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectileHitHistoryIndependentTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	// 병렬 총열 3단계의 최대 발사 수를 가정한다.
	constexpr int32 ProjectileCount = 7;

	TArray<FProjectileData> Projectiles;
	Projectiles.SetNum(ProjectileCount);

	const FEnemyTarget Target = ProjectilePierceTest::MakeActorTarget();

	// 모든 탄환에 동일한 관통 횟수를 설정한다.
	for (FProjectileData& Projectile : Projectiles)
	{
		Projectile.RemainingPierceCount = 2;
	}

	int32 SuccessCount = 0;

	for (int32 Index = 0; Index < Projectiles.Num(); ++Index)
	{
		FProjectileData& Projectile = Projectiles[Index];

		// 앞에서 처리한 다른 탄환의 기록이 공유되면 안 된다.
		bPassed &= TestFalse(FString::Printf(TEXT("탄환 %d - 최초 피격 이력 없음"), Index + 1),
			Projectile.HasHitTarget(Target));

		// 서로 다른 탄환은 같은 적을 각각 관통할 수 있다.
		if (Projectile.TryRecordPierce(Target))
		{
			++SuccessCount;
		}

		// 동일 탄환의 두 번째 요청은 차단한다.
		bPassed &= TestFalse(FString::Printf(TEXT("탄환 %d - 동일 대상 중복 차단"), Index + 1),
			Projectile.TryRecordPierce(Target));

		bPassed &= TestEqual(FString::Printf(TEXT("탄환 %d - 개별 관통 횟수"), Index + 1),
			Projectile.RemainingPierceCount, 1);
	}

	// 7개의 독립적인 탄환은 각각 한 번씩 기록해야 한다.
	bPassed &= TestEqual(TEXT("독립적인 관통 성공 횟수"), SuccessCount, ProjectileCount);

	AddInfo(FString::Printf(TEXT("[HitHistoryIndependent] Projectiles=%d | Success=%d | Passed=%s"),
		ProjectileCount, SuccessCount, bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * Mass 엔티티 인덱스가 재사용되더라도
 * 일련번호가 다르면 새로운 대상으로 구분하는지 검증한다.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FProjectileHitHistoryMassIdentityTest, "ProjectYakuza.Growth.ProjectilePierce.HitHistoryMassIdentity",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FProjectileHitHistoryMassIdentityTest::RunTest(const FString& Parameters)
{
	bool bPassed = true;

	FProjectileData Projectile;
	Projectile.RemainingPierceCount = 3;

	// 최초 생성된 Mass 적을 가정한다.
	const FEnemyTarget Original = ProjectilePierceTest::MakeMassTarget(100, 1);

	// 동일한 인덱스와 일련번호를 가진 동일 대상이다.
	const FEnemyTarget Same = ProjectilePierceTest::MakeMassTarget(100, 1);

	// 기존 적 제거 이후 동일 인덱스를 재사용한 새로운 적이다.
	const FEnemyTarget Reused = ProjectilePierceTest::MakeMassTarget(100, 2);

	// 최초 대상은 정상적으로 기록되어야 한다.
	if (!TestTrue(TEXT("최초 Mass 대상 기록"), Projectile.TryRecordPierce(Original)))
	{
		return false;
	}

	// 같은 엔티티를 별도의 구조체로 생성해도 동일해야 한다.
	bPassed &= TestTrue(TEXT("동일 Mass 엔티티 조회"), Projectile.HasHitTarget(Same));

	bPassed &= TestFalse(TEXT("동일 Mass 엔티티 중복 차단"), Projectile.TryRecordPierce(Same));

	// 일련번호가 다른 엔티티는 새로운 적으로 취급한다.
	bPassed &= TestFalse(TEXT("재사용된 인덱스의 신규 대상 구분"), Projectile.HasHitTarget(Reused));

	bPassed &= TestTrue(TEXT("신규 Mass 엔티티 관통 성공"), Projectile.TryRecordPierce(Reused));

	// 두 개의 서로 다른 엔티티가 기록되어야 한다.
	bPassed &= TestTrue(TEXT("기존 Mass 기록 유지"), Projectile.HasHitTarget(Original));

	bPassed &= TestTrue(TEXT("신규 Mass 기록 유지"), Projectile.HasHitTarget(Reused));

	bPassed &= TestEqual(TEXT("서로 다른 두 대상 관통 이후 잔여 횟수"), Projectile.RemainingPierceCount, 1);

	AddInfo(FString::Printf(TEXT("[HitHistoryMassIdentity] Index=100 | Serials=1,2 | Passed=%s"),
		bPassed ? TEXT("True") : TEXT("False")));

	return bPassed;
}

/**
 * 실제 Mass 적을 대상으로 투사체 충돌 후보 탐색을 검증한다.
 *
 * 각 테스트 조건은 독립적인 월드를 사용하며,
 * 피해 적용 및 투사체 제거는 검증 범위에서 제외한다.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectileMassCollectTest, "ProjectYakuza.Growth.ProjectilePierce.MassCollect",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

void FProjectileMassCollectTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	// 자동화 테스트 창에서 각각 독립적으로 실행할 수 있도록
	// 검증 조건별 이름과 실행 매개변수를 등록한다.
	const TCHAR* Cases[] =
	{
		TEXT("Empty"),
		TEXT("Single"),
		TEXT("Order"),
		TEXT("IgnoreHistory"),
		TEXT("Before"),
		TEXT("Overlap"),
		TEXT("Invalid"),
		TEXT("Overflow")
	};

	for (const TCHAR* CaseName : Cases)
	{
		OutBeautifiedNames.Add(CaseName);
		OutTestCommands.Add(CaseName);
	}
}

bool FProjectileMassCollectTest::RunTest(const FString& Parameters)
{
	using namespace ProjectileCollision;

	// 실제 게임 맵과 분리된 독립 테스트 월드를 생성한다.
	UWorld* World = GrowthTest::CreateTestWorld();

	if (!TestNotNull(TEXT("Mass 충돌 테스트 월드 생성"), World))
	{
		return false;
	}

	// 테스트 도중 실패하더라도 생성된 월드를 정리한다.
	ON_SCOPE_EXIT
	{
		GrowthTest::DestroyTestWorld(World);
	};

	// 실제 프로젝트의 Mass 적 관리 기능을 사용한다.
	UMassEnemySubsystem* Mass = World->GetSubsystem<UMassEnemySubsystem>();

	if (!TestNotNull(TEXT("Mass 적 서브시스템 조회"), Mass))
	{
		return false;
	}

	if (!TestEqual(TEXT("초기 Mass 적 수"), Mass->Count(), 0))
	{
		return false;
	}

	// 모든 테스트에 동일한 투사체 이동 조건을 사용한다.
	const FVector Start(0.0, 0.0, 100.0);
	const FVector End(1000.0, 0.0, 100.0);

	// 적 반경 42cm와 합산하면 충돌 반경이 50cm가 된다.
	FProjectileData Projectile;
	Projectile.CollisionRadius = 8.0f;
	Projectile.RemainingPierceCount = 3;

	FMassHitList Hits;

	bool bPassed = true;

	// 기본적으로 이동 구간 전체를 탐색한다.
	// NoHit은 기존 EnemySweep에서 사용하는 충돌 없음 값이다.
	auto Collect = [&](double Before = EnemySweep::NoHit)
	{
		CollectMassHits(*Mass, Projectile, Start, End, Before, Hits);
	};

	// 적이 없는 환경에서도 이전 탐색 결과가 제거되어야 한다.
	if (Parameters == TEXT("Empty"))
	{
		// 이전 투사체의 결과가 남아 있는 상황을 재현한다.
		Hits.AddDefaulted();

		Collect();

		bPassed &= TestEqual(TEXT("적이 없는 경우 충돌 후보 수"), Hits.Num(), 0);

		bPassed &= TestEqual(TEXT("탐색 이후 관통 횟수 유지"), Projectile.RemainingPierceCount, 3);

		return bPassed;
	}

	// 실제 Mass 적의 표시 자원과 설정을 관리할 스포너를 생성한다.
	AEnemySpawner* Spawner = World->SpawnActor<AEnemySpawner>();

	if (!TestNotNull(TEXT("Mass 적 스포너 생성"), Spawner))
	{
		return false;
	}

	// 기존 Mass 피격 테스트와 동일한 적 설정을 사용한다.
	FMassEnemyDefinition Definition;

	Definition.MaxHealth = 100.0f;
	Definition.Radius = 42.0f;
	Definition.HalfHeight = 88.0f;

	// 충돌 탐색 검증과 관계없는 경험치 드롭을 비활성화한다.
	Definition.XP = 0;
	Definition.OrbClass = nullptr;

	// 실제 프로젝트에서 사용 중인 몬스터 메시를 재사용한다.
	Definition.Mesh = LoadObject<USkeletalMesh>(
		nullptr,
		TEXT("/Game/Game/Enemies/Megaspikan/MegaspikanLarvae/Meshes/SK_MegaspikanLarvae.SK_MegaspikanLarvae"));

	if (!TestNotNull(TEXT("Mass 적 메시 로드"), Definition.Mesh.Get()))
	{
		return false;
	}

	if (!TestTrue(TEXT("Mass 적 정의 검증"), Definition.IsConfigured()))
	{
		return false;
	}

	// 기본 체력 및 공격력 배율을 사용한다.
	const FEnemyStatScaling Scaling;

	// 이동과 경로 탐색을 수행하지 않으므로
	// 기존 테스트와 동일하게 읽기 전용 기본 객체를 사용한다.
	const ARecastNavMesh* Nav = GetDefault<ARecastNavMesh>();

	if (!TestNotNull(TEXT("내비게이션 기본 객체 조회"), Nav))
	{
		return false;
	}

	// 지정한 X 좌표에 실제 Mass 적을 생성한다.
	// Spawn 내부에서 기존 공간 Grid 등록까지 수행된다.
	auto SpawnEnemyAt = [&](double X) -> FEnemyTarget
	{
		const FVector Location(X, 0.0, 100.0);

		return Mass->Spawn(*Spawner, Definition, Scaling, Location, *Nav);
	};

	// 한 마리의 적과 충돌하는 위치 및 시각을 검증한다.
	if (Parameters == TEXT("Single"))
	{
		const FEnemyTarget Enemy = SpawnEnemyAt(500.0);

		if (!TestTrue(TEXT("단일 Mass 적 생성"), Enemy.IsSet()))
		{
			return false;
		}

		Collect();

		// 배열 접근 전에 반드시 후보 수를 검증한다.
		if (!TestEqual(TEXT("단일 충돌 후보 수"), Hits.Num(), 1))
		{
			return false;
		}

		bPassed &= TestTrue(TEXT("생성한 적과 충돌 대상 일치"), Hits[0].Target == Enemy);

		// (500 - 42 - 8) / 1000 = 0.45
		bPassed &= TestTrue(TEXT("최초 충돌 시각"),
			FMath::IsNearlyEqual(Hits[0].Time, 0.45, 0.000001));

		// 후보 탐색 단계에서는 관통 상태가 변경되지 않아야 한다.
		bPassed &= TestEqual(TEXT("관통 횟수 유지"), Projectile.RemainingPierceCount, 3);

		bPassed &= TestFalse(TEXT("탐색만으로 피격 이력이 생성되지 않음"), Projectile.HasHitHistory());

		// 실제 피해가 적용되지 않았는지 Mass 체력을 확인한다.
		float Health = -1.0f;

		Mass->Visit(Start, End, Projectile.CollisionRadius,
			[&](FMassEntityHandle Entity, const FEnemySimulationFragment& Fragment)
			{
				if (Entity == Enemy.Entity)
				{
					Health = Fragment.Health;
				}
			});

		bPassed &= TestEqual(TEXT("탐색 이후 적 체력 유지"), Health, 100.0f);

		return bPassed;
	}

	// 적 생성 순서와 관계없이 최초 충돌 순서로 정렬되는지 검증한다.
	if (Parameters == TEXT("Order"))
	{
		const FEnemyTarget FarEnemy = SpawnEnemyAt(800.0);
		const FEnemyTarget NearEnemy = SpawnEnemyAt(200.0);
		const FEnemyTarget MiddleEnemy = SpawnEnemyAt(500.0);

		if (!TestTrue(TEXT("정렬 검증용 적 생성"), FarEnemy.IsSet() && NearEnemy.IsSet() && MiddleEnemy.IsSet()))
		{
			return false;
		}

		Collect();

		if (!TestEqual(TEXT("정렬 대상 후보 수"), Hits.Num(), 3))
		{
			return false;
		}

		bPassed &= TestTrue(TEXT("첫 번째 충돌은 가까운 적"), Hits[0].Target == NearEnemy);

		bPassed &= TestTrue(TEXT("두 번째 충돌은 중간 적"), Hits[1].Target == MiddleEnemy);

		bPassed &= TestTrue(TEXT("세 번째 충돌은 먼 적"), Hits[2].Target == FarEnemy);

		// 실제 충돌 시각까지 함께 검증한다.
		bPassed &= TestTrue(TEXT("가까운 적 충돌 시각"),
			FMath::IsNearlyEqual(Hits[0].Time, 0.15, 0.000001));

		bPassed &= TestTrue(TEXT("중간 적 충돌 시각"),
			FMath::IsNearlyEqual(Hits[1].Time, 0.45, 0.000001));

		bPassed &= TestTrue(TEXT("먼 적 충돌 시각"),
			FMath::IsNearlyEqual(Hits[2].Time, 0.75, 0.000001));

		return bPassed;
	}

	// 관통 횟수가 소진됐더라도 기존 피격 대상은 제외해야 한다.
	if (Parameters == TEXT("IgnoreHistory"))
	{
		const FEnemyTarget FirstEnemy = SpawnEnemyAt(200.0);
		const FEnemyTarget SecondEnemy = SpawnEnemyAt(500.0);

		if (!TestTrue(TEXT("피격 이력 검증용 적 생성"), FirstEnemy.IsSet() && SecondEnemy.IsSet()))
		{
			return false;
		}

		// 이전 프레임에서 마지막 관통 횟수를 소비한 상황을 재현한다.
		Projectile.RemainingPierceCount = 1;

		if (!TestTrue(TEXT("첫 번째 적 관통 기록"), Projectile.TryRecordPierce(FirstEnemy)))
		{
			return false;
		}

		Collect();

		if (!TestEqual(TEXT("기존 피격 대상 제외 후 후보 수"),
			Hits.Num(), 1))
		{
			return false;
		}

		bPassed &= TestTrue(TEXT("새로운 적만 후보에 포함"), Hits[0].Target == SecondEnemy);

		bPassed &= TestTrue(TEXT("기존 피격 이력 유지"), Projectile.HasHitTarget(FirstEnemy));

		bPassed &= TestFalse(TEXT("후보 탐색만으로 새로운 피격 이력 생성 금지"), Projectile.HasHitTarget(SecondEnemy));

		bPassed &= TestEqual(TEXT("소진된 관통 횟수 유지"), Projectile.RemainingPierceCount, 0);

		return bPassed;
	}

	// 월드 충돌 시각 이전에 충돌하는 적만 반환해야 한다.
	if (Parameters == TEXT("Before"))
	{
		const FEnemyTarget FrontEnemy = SpawnEnemyAt(200.0);
		const FEnemyTarget BoundaryEnemy = SpawnEnemyAt(550.0);
		const FEnemyTarget BehindEnemy = SpawnEnemyAt(800.0);

		if (!TestTrue(TEXT("벽 충돌 검증용 적 생성"),
			FrontEnemy.IsSet() && BoundaryEnemy.IsSet() && BehindEnemy.IsSet()))
		{
			return false;
		}

		// 이동 구간의 정확히 절반에서 벽에 충돌하는 상황이다.
		Collect(0.5);

		if (!TestEqual(TEXT("벽 이전 충돌 후보 수"), Hits.Num(), 1))
		{
			return false;
		}

		bPassed &= TestTrue(TEXT("벽 앞의 적만 충돌 후보에 포함"), Hits[0].Target == FrontEnemy);

		// 상한을 조금 늘리면 기존 경계 대상이 포함되어야 한다.
		Collect(0.51);

		if (!TestEqual(TEXT("경계 확장 이후 후보 수"), Hits.Num(), 2))
		{
			return false;
		}

		bPassed &= TestTrue(TEXT("기존 경계 대상 포함"), Hits[1].Target == BoundaryEnemy);

		return bPassed;
	}

	// 동일한 시각에 충돌하는 적의 정렬 일관성을 검증한다.
	if (Parameters == TEXT("Overlap"))
	{
		TArray<FEnemyTarget> Enemies;

		for (int32 Index = 0; Index < 3; ++Index)
		{
			const FEnemyTarget Enemy = SpawnEnemyAt(500.0);

			if (!TestTrue(TEXT("중첩 Mass 적 생성"), Enemy.IsSet()))
			{
				return false;
			}

			Enemies.Add(Enemy);
		}

		// 동일한 입력에 대해 반복 실행해도 결과가 유지되어야 한다.
		for (int32 Repeat = 0; Repeat < 10; ++Repeat)
		{
			Collect();

			if (!TestEqual(TEXT("중첩 충돌 후보 수"), Hits.Num(), 3))
			{
				return false;
			}

			for (int32 Index = 0; Index < Hits.Num(); ++Index)
			{
				bPassed &= TestTrue(TEXT("생성한 대상만 반환"), Enemies.Contains(Hits[Index].Target));

				bPassed &= TestTrue(TEXT("동일한 최초 충돌 시각"),
					FMath::IsNearlyEqual(Hits[Index].Time, 0.45, 0.000001));

				if (Index > 0)
				{
					// 핸들 전체 값을 비교하여 중복 및 정렬을 검증한다.
					bPassed &= TestTrue(TEXT("동시 충돌 대상의 핸들 오름차순 정렬"),
						Hits[Index - 1].Target.Entity.AsNumber() < Hits[Index].Target.Entity.AsNumber());
				}
			}
		}

		return bPassed;
	}

	// 비정상 입력을 차단하고 기존 탐색 결과를 초기화하는지 검증한다.
	if (Parameters == TEXT("Invalid"))
	{
		const FEnemyTarget Enemy = SpawnEnemyAt(500.0);

		if (!TestTrue(TEXT("잘못된 입력 검증용 적 생성"), Enemy.IsSet()))
		{
			return false;
		}

		// 정상적인 조건에서는 충돌 후보가 존재해야 한다.
		Collect();

		if (!TestEqual(TEXT("정상 입력 기준 후보 수"), Hits.Num(), 1))
		{
			return false;
		}

		// 매 검증마다 이전 탐색 결과가 남아 있는 상황을 재현한다.
		auto CheckInvalid = [&](float Radius, double Before, const TCHAR* Description)
		{
			Projectile.CollisionRadius = Radius;

			Hits.Reset();
			Hits.AddDefaulted();

			Collect(Before);

			bPassed &= TestEqual(Description, Hits.Num(), 0);
		};

		CheckInvalid(0.0f, 2.0, TEXT("충돌 반경 0 차단"));

		CheckInvalid(-1.0f, 2.0, TEXT("음수 충돌 반경 차단"));

		CheckInvalid(std::numeric_limits<float>::quiet_NaN(), 2.0, TEXT("NaN 충돌 반경 차단"));

		CheckInvalid(std::numeric_limits<float>::infinity(), 2.0, TEXT("무한대 충돌 반경 차단"));

		CheckInvalid(8.0f, 0.0, TEXT("충돌 상한 0 차단"));

		CheckInvalid(8.0f, -1.0, TEXT("음수 충돌 상한 차단"));

		CheckInvalid(8.0f, std::numeric_limits<double>::quiet_NaN(), TEXT("NaN 충돌 상한 차단"));

		CheckInvalid(8.0f, std::numeric_limits<double>::infinity(), TEXT("무한대 충돌 상한 차단"));

		// 잘못된 입력 이후 정상적인 탐색이 가능한지 확인한다.
		Projectile.CollisionRadius = 8.0f;

		Collect();

		bPassed &= TestEqual(TEXT("정상 입력 복구 이후 후보 수"), Hits.Num(), 1);

		return bPassed;
	}

	// 인라인 저장 공간을 초과해도 충돌 후보가 유실되지 않아야 한다.
	if (Parameters == TEXT("Overflow"))
	{
		constexpr int32 EnemyCount = 12;

		TArray<FEnemyTarget> Enemies;

		// 100cm부터 80cm 간격으로 총 12마리를 생성한다.
		for (int32 Index = 0; Index < EnemyCount; ++Index)
		{
			const double X = 100.0 + Index * 80.0;

			const FEnemyTarget Enemy = SpawnEnemyAt(X);

			if (!TestTrue(TEXT("인라인 용량 초과 검증용 적 생성"), Enemy.IsSet()))
			{
				return false;
			}

			Enemies.Add(Enemy);
		}

		Collect();

		if (!TestEqual(TEXT("인라인 용량 초과 이후 후보 수"), Hits.Num(), EnemyCount))
		{
			return false;
		}

		for (int32 Index = 0; Index < EnemyCount; ++Index)
		{
			// 각 대상이 유실되거나 중복 등록되지 않았는지 확인한다.
			bPassed &= TestTrue(TEXT("충돌 후보 대상 및 순서 일치"), Hits[Index].Target == Enemies[Index]);

			const double ExpectedTime = (100.0 + Index * 80.0 - 50.0) / 1000.0;

			bPassed &= TestTrue(TEXT("충돌 후보 시각 일치"),
				FMath::IsNearlyEqual(Hits[Index].Time, ExpectedTime, 0.000001));
		}

		// 탐색 함수는 남은 관통 횟수와 관계없이 모든 후보를 수집한다.
		bPassed &= TestEqual(TEXT("대량 후보 탐색 이후 관통 횟수 유지"), Projectile.RemainingPierceCount, 3);

		// 같은 출력 배열을 재사용해도 이전 후보가 남지 않아야 한다.
		Collect(0.1);

		bPassed &= TestEqual(TEXT("출력 배열 재사용 이후 후보 수"), Hits.Num(), 1);

		return bPassed;
	}

	// 등록되지 않은 테스트 조건이 전달되면 명시적으로 실패시킨다.
	AddError(FString::Printf(TEXT("알 수 없는 Mass 충돌 테스트 조건: %s"), *Parameters));

	return false;
}

/**
 * 실제 GAS 적 및 월드 충돌체를 대상으로
 * 투사체 관통 충돌 후보 탐색을 검증한다.
 *
 * 각 테스트는 독립적인 월드를 사용하며,
 * 실제 피해 적용과 투사체 제거는 수행하지 않는다.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectileWorldCollectTest, "ProjectYakuza.Growth.ProjectilePierce.WorldCollect",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

void FProjectileWorldCollectTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	// 각각의 충돌 조건을 독립적으로 실행할 수 있도록 등록한다.
	const TCHAR* Cases[] =
	{
		TEXT("Empty"),
		TEXT("Single"),
		TEXT("Order"),
		TEXT("IgnoreSource"),
		TEXT("IgnoreHistory"),
		TEXT("Duplicate"),
		TEXT("Wall"),
		TEXT("Invalid")
	};

	for (const TCHAR* CaseName : Cases)
	{
		OutBeautifiedNames.Add(CaseName);
		OutTestCommands.Add(CaseName);
	}
}

bool FProjectileWorldCollectTest::RunTest(const FString& Parameters)
{
	using namespace ProjectileCollision;

	// 기존 성장 시스템의 독립 테스트 월드를 재사용한다.
	UWorld* World = GrowthTest::CreateTestWorld();

	if (!TestNotNull(TEXT("월드 충돌 테스트 월드 생성"), World))
	{
		return false;
	}

	// 중간 실패 시에도 생성한 액터와 월드를 정리한다.
	ON_SCOPE_EXIT
	{
		GrowthTest::DestroyTestWorld(World);
	};

	// 모든 테스트에서 동일한 투사체 이동 구간을 사용한다.
	const FVector Start(0.0, 0.0, 100.0);
	const FVector End(1000.0, 0.0, 100.0);

	// 일반 테스트에서는 발사자를 이동 구간 밖에 배치한다.
	const FVector SourceLocation(-500.0, 0.0, 100.0);

	AEnemyCharacter* Source = GrowthTest::SpawnEnemy(World, SourceLocation);

	if (!TestNotNull(TEXT("테스트 발사자 생성"), Source))
	{
		return false;
	}

	// 실제 투사체 런타임 데이터를 구성한다.
	FProjectileData Projectile;

	Projectile.SourceActor = Source;
	Projectile.CollisionRadius = 8.0f;
	Projectile.RemainingPierceCount = 3;

	FWorldHits Hits;

	bool bPassed = true;

	// 모든 테스트에서 동일한 충돌 탐색 함수를 호출한다.
	auto Collect = [&]()
	{
		CollectWorldHits(*World, Projectile, Start, End, Hits);
	};

	// 지정한 X 좌표에 실제 GAS 적을 생성한다.
	// Blueprint의 밸런스 수치가 변경되어도
	// 동일한 테스트 조건을 유지하도록 체력을 초기화한다.
	auto SpawnEnemyAt = [&](double X) -> AEnemyCharacter*
	{
		const FVector Location(X, 0.0, 100.0);

		AEnemyCharacter* Enemy = GrowthTest::SpawnEnemy(World, Location);

		if (!IsValid(Enemy))
		{
			return nullptr;
		}

		UAbilitySystemComponent* ASC = Enemy->GetAbilitySystemComponent();

		if (!IsValid(ASC))
		{
			return nullptr;
		}

		// 기존 GAS 피격 자동화 테스트와 동일한 체력을 사용한다.
		constexpr float InitialHealth = 100.0f;

		ASC->SetNumericAttributeBase(UBaseAttributeSet::GetMaxHealthAttribute(), InitialHealth);

		ASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(), InitialHealth);

		// 테스트용 캡슐 크기와 충돌 조건을 통일한다.
		UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();

		if (!IsValid(Capsule))
		{
			return nullptr;
		}

		Capsule->SetCapsuleSize(42.0f, 88.0f);
		Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
		Capsule->SetCollisionObjectType(ECC_Pawn);
		Capsule->SetCollisionResponseToAllChannels(ECR_Block);

		return Enemy;
	};

	// 이동 구간에 충돌 대상이 존재하지 않는 상황을 검증한다.
	if (Parameters == TEXT("Empty"))
	{
		// 이전 투사체의 탐색 결과가 남아 있는 상황을 재현한다.
		Hits.RawHits.AddDefaulted();
		Hits.ActorHits.AddDefaulted();

		Hits.BlockTime = 0.5;
		Hits.BlockHitIndex = 0;

		Collect();

		bPassed &= TestEqual(TEXT("원본 충돌 결과 초기화"), Hits.RawHits.Num(), 0);

		bPassed &= TestEqual(TEXT("GAS 적 충돌 후보 없음"), Hits.ActorHits.Num(), 0);

		bPassed &= TestEqual(TEXT("월드 충돌 시각 초기화"), Hits.BlockTime, EnemySweep::NoHit);

		bPassed &= TestEqual(TEXT("월드 충돌 인덱스 초기화"), Hits.BlockHitIndex, INDEX_NONE);

		return bPassed;
	}

	// 한 마리의 GAS 적과 충돌하는 상황을 검증한다.
	if (Parameters == TEXT("Single"))
	{
		AEnemyCharacter* Enemy = SpawnEnemyAt(500.0);

		if (!TestNotNull(TEXT("단일 GAS 적 생성"), Enemy))
		{
			return false;
		}

		Collect();

		if (!TestEqual(TEXT("단일 GAS 충돌 후보 수"),
			Hits.ActorHits.Num(), 1))
		{
			return false;
		}

		const FActorHit& Candidate = Hits.ActorHits[0];

		bPassed &= TestTrue(TEXT("충돌 대상과 생성한 적 일치"), Candidate.Target.Actor.Get() == Enemy);

		// 실제 캡슐 반경을 이용해 최초 접촉 시각을 계산한다.
		const double EnemyRadius = Enemy->GetCapsuleComponent()->GetScaledCapsuleRadius();

		const double ExpectedTime = (500.0 - EnemyRadius - Projectile.CollisionRadius) / 1000.0;

		bPassed &= TestTrue(TEXT("단일 GAS 적 최초 충돌 시각"),
			FMath::IsNearlyEqual(Candidate.Time, ExpectedTime, 0.005));

		// GAS 피해 적용 시 사용할 원본 충돌 정보가 유효해야 한다.
		if (!TestTrue(TEXT("원본 충돌 결과 인덱스 유효성"),
			Hits.RawHits.IsValidIndex(Candidate.HitIndex)))
		{
			return false;
		}

		const FHitResult& RawHit = Hits.RawHits[Candidate.HitIndex];

		bPassed &= TestTrue(TEXT("원본 충돌 대상 일치"), RawHit.GetActor() == Enemy);

		bPassed &= TestTrue(TEXT("원본 충돌 시각 유지"),
			FMath::IsNearlyEqual(Candidate.Time, static_cast<double>(RawHit.Time), 0.000001));

		bPassed &= TestEqual(TEXT("GAS 적을 월드 장애물로 처리하지 않음"), Hits.BlockHitIndex, INDEX_NONE);

		// 후보 탐색에서는 실제 피해가 발생하지 않아야 한다.
		const float Health =
			Enemy->GetAbilitySystemComponent()->GetNumericAttribute(UBaseAttributeSet::GetHealthAttribute());

		bPassed &= TestEqual(TEXT("탐색 이후 GAS 적 체력 유지"), Health, 100.0f);

		bPassed &= TestEqual(TEXT("탐색 이후 관통 횟수 유지"), Projectile.RemainingPierceCount, 3);

		bPassed &= TestFalse(TEXT("탐색만으로 피격 이력 생성 금지"), Projectile.HasHitHistory());

		return bPassed;
	}

	// 생성 순서와 무관하게 실제 충돌 시각 순서로 정렬해야 한다.
	if (Parameters == TEXT("Order"))
	{
		AEnemyCharacter* FarEnemy = SpawnEnemyAt(800.0);
		AEnemyCharacter* NearEnemy = SpawnEnemyAt(200.0);
		AEnemyCharacter* MiddleEnemy = SpawnEnemyAt(500.0);

		if (!TestTrue(TEXT("정렬 검증용 GAS 적 생성"),
			IsValid(FarEnemy) && IsValid(NearEnemy) && IsValid(MiddleEnemy)))
		{
			return false;
		}

		Collect();

		if (!TestEqual(TEXT("다중 GAS 충돌 후보 수"), Hits.ActorHits.Num(), 3))
		{
			return false;
		}

		bPassed &= TestTrue(TEXT("첫 번째 충돌 대상"), Hits.ActorHits[0].Target.Actor.Get() == NearEnemy);

		bPassed &= TestTrue(TEXT("두 번째 충돌 대상"), Hits.ActorHits[1].Target.Actor.Get() == MiddleEnemy);

		bPassed &= TestTrue(TEXT("세 번째 충돌 대상"), Hits.ActorHits[2].Target.Actor.Get() == FarEnemy);

		bPassed &= TestTrue(TEXT("충돌 시각 오름차순 정렬"),
			Hits.ActorHits[0].Time < Hits.ActorHits[1].Time && Hits.ActorHits[1].Time < Hits.ActorHits[2].Time);

		// 정렬 이후에도 원본 FHitResult와 연결이 유지되어야 한다.
		for (const FActorHit& Candidate : Hits.ActorHits)
		{
			if (!TestTrue(TEXT("정렬 이후 원본 인덱스 유효성"), Hits.RawHits.IsValidIndex(Candidate.HitIndex)))
			{
				return false;
			}

			bPassed &= TestTrue(TEXT("정렬 이후 원본 충돌 대상 일치"),
				Hits.RawHits[Candidate.HitIndex].GetActor() == Candidate.Target.Actor.Get());
		}

		return bPassed;
	}

	// 발사자의 충돌 컴포넌트가 이동 경로에 있어도
	// 자신의 탄환에 충돌하지 않아야 한다.
	if (Parameters == TEXT("IgnoreSource"))
	{
		Source->SetActorLocation(FVector(250.0, 0.0, 100.0),
			false, nullptr, ETeleportType::TeleportPhysics);

		UCapsuleComponent* SourceCapsule = Source->GetCapsuleComponent();

		// 발사자가 실제 충돌 질의 대상이 되도록 설정한다.
		SourceCapsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

		SourceCapsule->SetCollisionObjectType(ECC_Pawn);
		SourceCapsule->SetCollisionResponseToAllChannels(ECR_Block);

		AEnemyCharacter* Enemy = SpawnEnemyAt(700.0);

		if (!TestNotNull(TEXT("발사자 제외 검증용 적 생성"), Enemy))
		{
			return false;
		}

		Collect();

		if (!TestEqual(TEXT("발사자 제외 이후 후보 수"), Hits.ActorHits.Num(), 1))
		{
			return false;
		}

		bPassed &= TestTrue(TEXT("발사자 뒤의 적 검출"), Hits.ActorHits[0].Target.Actor.Get() == Enemy);

		// 엔진 질의 단계에서도 발사자가 제외되어야 한다.
		for (const FHitResult& Hit : Hits.RawHits)
		{
			bPassed &= TestTrue(TEXT("원본 충돌 결과에서 발사자 제외"), Hit.GetActor() != Source);
		}

		bPassed &= TestEqual(TEXT("발사자를 장애물로 처리하지 않음"), Hits.BlockHitIndex, INDEX_NONE);

		return bPassed;
	}

	// 마지막 관통 횟수를 소진한 이후에도
	// 이미 피격한 적을 다시 충돌 대상으로 선택하지 않아야 한다.
	if (Parameters == TEXT("IgnoreHistory"))
	{
		AEnemyCharacter* FirstEnemy = SpawnEnemyAt(200.0);
		AEnemyCharacter* SecondEnemy = SpawnEnemyAt(600.0);

		if (!TestTrue(TEXT("피격 이력 검증용 GAS 적 생성"), IsValid(FirstEnemy) && IsValid(SecondEnemy)))
		{
			return false;
		}

		const FEnemyTarget FirstTarget{FirstEnemy, nullptr, {}};

		const FEnemyTarget SecondTarget{SecondEnemy, nullptr, {}};

		// 첫 번째 적을 이미 관통한 상황을 재현한다.
		Projectile.RemainingPierceCount = 1;

		if (!TestTrue(TEXT("기존 GAS 적 관통 기록"), Projectile.TryRecordPierce(FirstTarget)))
		{
			return false;
		}

		Collect();

		if (!TestEqual(TEXT("기존 피격 대상 제외 이후 후보 수"), Hits.ActorHits.Num(), 1))
		{
			return false;
		}

		bPassed &= TestTrue(TEXT("새로운 GAS 적만 후보로 반환"), Hits.ActorHits[0].Target == SecondTarget);

		bPassed &= TestTrue(TEXT("기존 피격 이력 유지"), Projectile.HasHitTarget(FirstTarget));

		bPassed &= TestFalse(TEXT("새로운 후보의 피격 이력 생성 금지"), Projectile.HasHitTarget(SecondTarget));

		bPassed &= TestEqual(TEXT("소진된 관통 횟수 유지"), Projectile.RemainingPierceCount, 0);

		bPassed &= TestEqual(TEXT("기존 피격 대상을 장애물로 처리하지 않음"), Hits.BlockHitIndex, INDEX_NONE);

		return bPassed;
	}

	// 동일 액터의 여러 컴포넌트가 충돌해도
	// 하나의 관통 대상으로만 처리해야 한다.
	if (Parameters == TEXT("Duplicate"))
	{
		AEnemyCharacter* Enemy = SpawnEnemyAt(500.0);

		if (!TestNotNull(TEXT("중복 충돌 검증용 GAS 적 생성"), Enemy))
		{
			return false;
		}

		// 테스트 월드에서만 추가 충돌 컴포넌트를 생성한다.
		// 실제 몬스터 Blueprint와 클래스 기본값은 수정하지 않는다.
		UBoxComponent* ExtraCollision = NewObject<UBoxComponent>(Enemy);

		if (!TestNotNull(TEXT("추가 충돌 컴포넌트 생성"),
			ExtraCollision))
		{
			return false;
		}

		ExtraCollision->SetupAttachment(Enemy->GetRootComponent());

		ExtraCollision->SetBoxExtent(FVector(15.0, 30.0, 30.0));

		ExtraCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

		ExtraCollision->SetCollisionObjectType(ECC_Pawn);
		ExtraCollision->SetCollisionResponseToAllChannels(ECR_Block);
		ExtraCollision->SetGenerateOverlapEvents(false);

		ExtraCollision->RegisterComponent();

		// 기존 캡슐보다 먼저 탄환과 접촉하도록 배치한다.
		ExtraCollision->SetWorldLocation(FVector(400.0, 0.0, 100.0));

		Collect();

		int32 RawEnemyHitCount = 0;

		for (const FHitResult& Hit : Hits.RawHits)
		{
			if (Hit.GetActor() == Enemy)
			{
				++RawEnemyHitCount;
			}
		}

		// 실제로 중복 충돌 상황이 만들어졌는지 먼저 확인한다.
		if (!TestTrue(TEXT("동일 적의 원본 충돌 결과 2개 이상"), RawEnemyHitCount >= 2))
		{
			return false;
		}

		if (!TestEqual(TEXT("중복 제거 이후 GAS 후보 수"), Hits.ActorHits.Num(), 1))
		{
			return false;
		}

		const FActorHit& Candidate = Hits.ActorHits[0];

		if (!TestTrue(TEXT("최초 충돌 결과 인덱스 유효성"), Hits.RawHits.IsValidIndex(Candidate.HitIndex)))
		{
			return false;
		}

		bPassed &= TestTrue(TEXT("동일 적의 최초 접촉 컴포넌트 유지"),
			Hits.RawHits[Candidate.HitIndex].GetComponent() == ExtraCollision);

		bPassed &= TestTrue(TEXT("중복 제거 이후 대상 유지"), Candidate.Target.Actor.Get() == Enemy);

		return bPassed;
	}

		// 월드 장애물 뒤에 존재하는 GAS 적이
	// 관통 후보에 포함되지 않아야 한다.
	if (Parameters == TEXT("Wall"))
	{
		AEnemyCharacter* FrontEnemy = SpawnEnemyAt(200.0);
		AEnemyCharacter* BehindEnemy = SpawnEnemyAt(800.0);

		if (!TestTrue(TEXT("벽 충돌 검증용 GAS 적 생성"),
			IsValid(FrontEnemy) && IsValid(BehindEnemy)))
		{
			return false;
		}

		// 테스트 월드에 임시 장애물 액터를 생성한다.
		AActor* Wall = World->SpawnActor<AActor>();

		if (!TestNotNull(TEXT("월드 장애물 액터 생성"), Wall))
		{
			return false;
		}

		UBoxComponent* WallCollision = NewObject<UBoxComponent>(Wall);

		if (!TestNotNull(TEXT("월드 장애물 충돌체 생성"), WallCollision))
		{
			return false;
		}

		Wall->SetRootComponent(WallCollision);

		// X축 전체 두께 40cm의 장애물을 생성한다.
		WallCollision->SetBoxExtent(FVector(20.0, 200.0, 200.0));

		WallCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

		WallCollision->SetCollisionObjectType(ECC_WorldStatic);
		WallCollision->SetCollisionResponseToAllChannels(ECR_Block);
		WallCollision->SetGenerateOverlapEvents(false);

		WallCollision->RegisterComponent();

		Wall->SetActorLocation(FVector(500.0, 0.0, 100.0));

		Collect();

		if (!TestEqual(TEXT("벽 이전 GAS 충돌 후보 수"), Hits.ActorHits.Num(), 1))
		{
			return false;
		}

		bPassed &= TestTrue(TEXT("벽 앞의 GAS 적만 포함"), Hits.ActorHits[0].Target.Actor.Get() == FrontEnemy);

		if (!TestTrue(TEXT("월드 충돌 인덱스 유효성"), Hits.RawHits.IsValidIndex(Hits.BlockHitIndex)))
		{
			return false;
		}

		bPassed &= TestTrue(TEXT("월드 충돌 대상 일치"), Hits.RawHits[Hits.BlockHitIndex].GetActor() == Wall);

		// 벽 중심 500 - 반쪽 두께 20 - 탄환 반경 8
		// 최초 접촉 지점은 약 472cm이다.
		constexpr double ExpectedBlockTime = 0.472;

		bPassed &= TestTrue(TEXT("월드 장애물 최초 충돌 시각"),
			FMath::IsNearlyEqual(Hits.BlockTime, ExpectedBlockTime, 0.005));

		// 장애물 뒤의 적이 실제 원본 탐색에 포함됐는지 확인한다.
		// 이후 후보 필터링이 정상적으로 동작했음을 검증한다.
		const bool bFoundBehindEnemy = Hits.RawHits.ContainsByPredicate(
				[BehindEnemy](const FHitResult& Hit)
				{
					return Hit.GetActor() == BehindEnemy;
				});

		bPassed &= TestTrue(TEXT("원본 충돌 결과에 벽 뒤의 적 존재"), bFoundBehindEnemy);

		return bPassed;
	}

	// 비정상 입력 및 유효하지 않은 발사자가 전달되면
	// 이전 탐색 결과를 제거하고 탐색을 중단해야 한다.
	if (Parameters == TEXT("Invalid"))
	{
		AEnemyCharacter* Enemy = SpawnEnemyAt(500.0);

		if (!TestNotNull(TEXT("비정상 입력 검증용 적 생성"), Enemy))
		{
			return false;
		}

		Collect();

		if (!TestEqual(TEXT("정상 입력 기준 후보 수"),
			Hits.ActorHits.Num(), 1))
		{
			return false;
		}

		// 이전 충돌 결과가 남아 있는 상황을 반복해서 재현한다.
		auto CheckInvalid = [&](const TCHAR* Description)
		{
			Hits.RawHits.AddDefaulted();
			Hits.ActorHits.AddDefaulted();

			Hits.BlockTime = 0.5;
			Hits.BlockHitIndex = 0;

			Collect();

			const bool bReset = Hits.RawHits.IsEmpty() && Hits.ActorHits.IsEmpty()
				&& Hits.BlockTime == EnemySweep::NoHit && Hits.BlockHitIndex == INDEX_NONE;

			bPassed &= TestTrue(Description, bReset);
		};

		Projectile.CollisionRadius = 0.0f;
		CheckInvalid(TEXT("충돌 반경 0 차단"));

		Projectile.CollisionRadius = -1.0f;
		CheckInvalid(TEXT("음수 충돌 반경 차단"));

		Projectile.CollisionRadius = std::numeric_limits<float>::quiet_NaN();

		CheckInvalid(TEXT("NaN 충돌 반경 차단"));

		Projectile.CollisionRadius = std::numeric_limits<float>::infinity();

		CheckInvalid(TEXT("무한대 충돌 반경 차단"));

		// 반경을 정상화한 뒤 발사자 유효성 검사를 수행한다.
		Projectile.CollisionRadius = 8.0f;
		Projectile.SourceActor.Reset();

		CheckInvalid(TEXT("발사자 미지정 차단"));

		// 정상적인 입력으로 복구한 이후에도 탐색이 가능해야 한다.
		Projectile.SourceActor = Source;

		Collect();

		bPassed &= TestEqual(TEXT("정상 입력 복구 이후 후보 수"), Hits.ActorHits.Num(), 1);

		return bPassed;
	}

	// 등록되지 않은 검증 조건은 성공 처리하지 않는다.
	AddError(FString::Printf(
		TEXT("알 수 없는 월드 충돌 테스트 조건: %s"),
		*Parameters));

	return false;
}

/**
 * 정렬된 Mass 및 GAS 충돌 후보의 통합 탐색 순서를 검증한다.
 *
 * 실제 월드와 물리 충돌을 생성하지 않고
 * 미리 구성한 후보 배열을 이용하여 병합 알고리즘을 검증한다.
 */
IMPLEMENT_COMPLEX_AUTOMATION_TEST(FProjectileHitOrderTest, "ProjectYakuza.Growth.ProjectilePierce.HitOrder",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter
)

void FProjectileHitOrderTest::GetTests(TArray<FString>& OutBeautifiedNames, TArray<FString>& OutTestCommands) const
{
	// 충돌 순서 및 예외 처리 조건을 각각 독립적으로 등록한다.
	const TCHAR* Cases[] =
	{
		TEXT("Empty"),
		TEXT("MassOnly"),
		TEXT("ActorOnly"),
		TEXT("Mixed"),
		TEXT("EqualTime"),
		TEXT("Wall"),
		TEXT("Exhausted"),
		TEXT("InvalidCursor"),
		TEXT("InvalidHitIndex"),
		TEXT("PreserveOutput")
	};

	for (const TCHAR* CaseName : Cases)
	{
		OutBeautifiedNames.Add(CaseName);
		OutTestCommands.Add(CaseName);
	}
}

bool FProjectileHitOrderTest::RunTest(const FString& Parameters)
{
	using namespace ProjectileCollision;
	using namespace ProjectilePierceTest;

	// 기존 충돌 후보 구조를 그대로 사용한다.
	FMassHitList MassHits;
	FWorldHits WorldHits;

	// 현재 병합 위치 및 반환 결과.
	FHitCursor Cursor;
	FOrderedHit Hit;

	bool bPassed = true;

	// 기존 피격 이력 테스트의 대상 생성 헬퍼를 재사용한다.
	// 실제 Mass 엔티티를 생성하지 않고 식별 정보만 구성한다.
	const FEnemyTarget MassA = MakeMassTarget(100, 1);
	const FEnemyTarget MassB = MakeMassTarget(200, 1);
	const FEnemyTarget MassC = MakeMassTarget(300, 1);

	// 기존 GAS 대상 생성 헬퍼를 재사용한다.
	// 클래스 기본 객체의 상태는 변경하지 않는다.
	const FEnemyTarget ActorTarget = MakeActorTarget();

	// 지정한 대상과 충돌 시각으로 Mass 후보를 추가한다.
	auto AddMassHit = [&](const FEnemyTarget& Target, double Time)
	{
		MassHits.Add(FMassHit{Target, Time});
	};

	// GAS 후보와 연결되는 원본 충돌 결과를 함께 생성한다.
	// 실제 피해 적용 없이 원본 인덱스 전달만 검증한다.
	auto AddActorHit = [&](double Time)
	{
		const int32 HitIndex = WorldHits.RawHits.AddDefaulted();

		WorldHits.RawHits[HitIndex].Time = static_cast<float>(Time);

		WorldHits.ActorHits.Add(FActorHit{ActorTarget, HitIndex, Time});

		return HitIndex;
	};

	// 실제 프로젝트의 통합 충돌 탐색 함수를 호출한다.
	auto Next = [&]()
	{
		return TryGetNextHit(MassHits, WorldHits, Cursor, Hit);
	};

	// 다음 충돌 결과의 대상, 시각, 원본 인덱스를 함께 검증한다.
	auto ExpectNext = [&](const FEnemyTarget& ExpectedTarget, double ExpectedTime, int32 ExpectedHitIndex)
	{
		// 다음 후보가 없으면 이전 결과를 잘못 검증하지 않도록 중단한다.
		if (!TestTrue(TEXT("다음 충돌 후보 반환"), Next()))
		{
			return false;
		}

		bool bValid = true;

		bValid &= TestTrue(TEXT("충돌 대상 일치"), Hit.Target == ExpectedTarget);

		bValid &= TestTrue(TEXT("충돌 시각 일치"),
			FMath::IsNearlyEqual(Hit.Time, ExpectedTime, 0.000001));

		bValid &= TestEqual(TEXT("원본 충돌 인덱스 일치"), Hit.HitIndex, ExpectedHitIndex);

		return bValid;
	};

	// 선택된 배열의 탐색 위치만 증가했는지 확인한다.
	auto ExpectCursor = [&](int32 ExpectedMass, int32 ExpectedActor)
	{
		bool bValid = true;

		bValid &= TestEqual(TEXT("Mass 탐색 위치"), Cursor.MassIndex, ExpectedMass);

		bValid &= TestEqual(TEXT("GAS 탐색 위치"), Cursor.ActorIndex, ExpectedActor);

		return bValid;
	};

	// 양쪽 배열에 충돌 후보가 없는 경우 탐색을 종료한다.
	if (Parameters == TEXT("Empty"))
	{
		bPassed &= TestFalse(TEXT("빈 충돌 후보 반환 차단"), Next());

		bPassed &= ExpectCursor(0, 0);

		bPassed &= TestFalse(TEXT("빈 결과의 대상 미설정"), Hit.Target.IsSet());

		bPassed &= TestEqual(TEXT("빈 결과의 원본 인덱스"), Hit.HitIndex, INDEX_NONE);

		return bPassed;
	}

	// GAS 후보가 없어도 모든 Mass 후보를 순서대로 반환한다.
	if (Parameters == TEXT("MassOnly"))
	{
		AddMassHit(MassA, 0.10);
		AddMassHit(MassB, 0.40);
		AddMassHit(MassC, 0.80);

		bPassed &= ExpectNext(MassA, 0.10, INDEX_NONE);
		bPassed &= ExpectCursor(1, 0);

		bPassed &= ExpectNext(MassB, 0.40, INDEX_NONE);
		bPassed &= ExpectCursor(2, 0);

		bPassed &= ExpectNext(MassC, 0.80, INDEX_NONE);
		bPassed &= ExpectCursor(3, 0);

		// 모든 후보를 소비한 이후에는 추가 대상이 없어야 한다.
		bPassed &= TestFalse(TEXT("Mass 후보 소진 이후 종료"), Next());

		bPassed &= ExpectCursor(3, 0);

		return bPassed;
	}

	// Mass 후보가 없어도 GAS 후보와 원본 인덱스를 유지한다.
	if (Parameters == TEXT("ActorOnly"))
	{
		const int32 FirstIndex = AddActorHit(0.20);
		const int32 SecondIndex = AddActorHit(0.50);
		const int32 ThirdIndex = AddActorHit(0.90);

		bPassed &= ExpectNext(ActorTarget, 0.20, FirstIndex);
		bPassed &= ExpectCursor(0, 1);

		bPassed &= ExpectNext(ActorTarget, 0.50, SecondIndex);
		bPassed &= ExpectCursor(0, 2);

		bPassed &= ExpectNext(ActorTarget, 0.90, ThirdIndex);
		bPassed &= ExpectCursor(0, 3);

		bPassed &= TestFalse(TEXT("GAS 후보 소진 이후 종료"), Next());

		bPassed &= ExpectCursor(0, 3);

		return bPassed;
	}

	// Mass 및 GAS 후보가 교차하는 경우
	// 실제 충돌 시각 순서대로 통합하여 반환한다.
	if (Parameters == TEXT("Mixed"))
	{
		AddMassHit(MassA, 0.10);
		AddMassHit(MassB, 0.40);
		AddMassHit(MassC, 0.70);

		const int32 FirstIndex = AddActorHit(0.20);
		const int32 SecondIndex = AddActorHit(0.50);
		const int32 ThirdIndex = AddActorHit(0.90);

		bPassed &= ExpectNext(MassA, 0.10, INDEX_NONE);
		bPassed &= ExpectCursor(1, 0);

		bPassed &= ExpectNext(ActorTarget, 0.20, FirstIndex);
		bPassed &= ExpectCursor(1, 1);

		bPassed &= ExpectNext(MassB, 0.40, INDEX_NONE);
		bPassed &= ExpectCursor(2, 1);

		bPassed &= ExpectNext(ActorTarget, 0.50, SecondIndex);
		bPassed &= ExpectCursor(2, 2);

		bPassed &= ExpectNext(MassC, 0.70, INDEX_NONE);
		bPassed &= ExpectCursor(3, 2);

		bPassed &= ExpectNext(ActorTarget, 0.90, ThirdIndex);
		bPassed &= ExpectCursor(3, 3);

		bPassed &= TestFalse(TEXT("혼합 충돌 후보 소진 이후 종료"), Next());

		// 통합 과정에서 원본 배열의 후보를 제거하지 않아야 한다.
		bPassed &= TestEqual(TEXT("Mass 원본 후보 수 유지"), MassHits.Num(), 3);

		bPassed &= TestEqual(TEXT("GAS 원본 후보 수 유지"), WorldHits.ActorHits.Num(), 3);

		bPassed &= TestEqual(TEXT("원본 월드 충돌 결과 수 유지"), WorldHits.RawHits.Num(), 3);

		return bPassed;
	}

	// 동일 충돌 시각에서는 기존 월드 충돌 우선 규칙에 따라
	// GAS 대상을 먼저 반환한다.
	if (Parameters == TEXT("EqualTime"))
	{
		AddMassHit(MassA, 0.30);
		AddMassHit(MassB, 0.60);

		const int32 FirstIndex = AddActorHit(0.30);
		const int32 SecondIndex = AddActorHit(0.60);

		// 첫 번째 동일 시각 충돌.
		bPassed &= ExpectNext(ActorTarget, 0.30, FirstIndex);
		bPassed &= ExpectCursor(0, 1);

		bPassed &= ExpectNext(MassA, 0.30, INDEX_NONE);
		bPassed &= ExpectCursor(1, 1);

		// 두 번째 동일 시각 충돌.
		bPassed &= ExpectNext(ActorTarget, 0.60, SecondIndex);
		bPassed &= ExpectCursor(1, 2);

		bPassed &= ExpectNext(MassB, 0.60, INDEX_NONE);
		bPassed &= ExpectCursor(2, 2);

		bPassed &= TestFalse(TEXT("동일 시각 후보 처리 완료"), Next());

		return bPassed;
	}

	// 월드 장애물과 동일하거나 이후에 충돌한 적은 제외한다.
	if (Parameters == TEXT("Wall"))
	{
		AddMassHit(MassA, 0.10);
		AddMassHit(MassB, 0.50);
		AddMassHit(MassC, 0.80);

		const int32 FirstIndex = AddActorHit(0.20);

		AddActorHit(0.50);
		AddActorHit(0.90);

		// 이동 구간의 절반 지점에서 벽에 충돌하는 상황이다.
		WorldHits.BlockTime = 0.50;

		bPassed &= ExpectNext(MassA, 0.10, INDEX_NONE);
		bPassed &= ExpectNext(ActorTarget, 0.20, FirstIndex);

		// 벽과 동일한 시각의 충돌 후보는 반환하지 않는다.
		bPassed &= TestFalse(TEXT("벽과 동일한 시각의 충돌 차단"), Next());

		bPassed &= ExpectCursor(1, 1);

		// 벽 이후 후보만 남아 있는 상황도 별도로 확인한다.
		Cursor.MassIndex = 2;
		Cursor.ActorIndex = 2;

		bPassed &= TestFalse(TEXT("벽 뒤의 충돌 후보 차단"), Next());

		bPassed &= ExpectCursor(2, 2);

		// 시작 지점부터 벽에 접촉한 상황을 검증한다.
		Cursor = FHitCursor{};
		WorldHits.BlockTime = 0.0;

		bPassed &= TestFalse(TEXT("시작 지점 월드 충돌 우선"), Next());

		bPassed &= ExpectCursor(0, 0);

		return bPassed;
	}

	// 한쪽 배열을 먼저 소비해도 다른 쪽의 탐색은 계속한다.
	if (Parameters == TEXT("Exhausted"))
	{
		// Mass 후보가 먼저 소진되는 경우.
		AddMassHit(MassA, 0.10);

		const int32 FirstIndex = AddActorHit(0.20);
		const int32 SecondIndex = AddActorHit(0.30);
		const int32 ThirdIndex = AddActorHit(0.40);

		bPassed &= ExpectNext(MassA, 0.10, INDEX_NONE);
		bPassed &= ExpectCursor(1, 0);

		bPassed &= ExpectNext(ActorTarget, 0.20, FirstIndex);
		bPassed &= ExpectNext(ActorTarget, 0.30, SecondIndex);
		bPassed &= ExpectNext(ActorTarget, 0.40, ThirdIndex);

		bPassed &= ExpectCursor(1, 3);

		bPassed &= TestFalse(TEXT("Mass 선소진 이후 전체 종료"), Next());

		// 동일한 테스트 환경을 초기화하여 반대 상황을 검증한다.
		MassHits.Reset();
		WorldHits.Reset();

		Cursor = FHitCursor{};
		Hit = FOrderedHit{};

		// GAS 후보가 먼저 소진되는 경우.
		AddMassHit(MassA, 0.20);
		AddMassHit(MassB, 0.30);
		AddMassHit(MassC, 0.40);

		const int32 ActorIndex = AddActorHit(0.10);

		bPassed &= ExpectNext(ActorTarget, 0.10, ActorIndex);
		bPassed &= ExpectCursor(0, 1);

		bPassed &= ExpectNext(MassA, 0.20, INDEX_NONE);
		bPassed &= ExpectNext(MassB, 0.30, INDEX_NONE);
		bPassed &= ExpectNext(MassC, 0.40, INDEX_NONE);

		bPassed &= ExpectCursor(3, 1);

		bPassed &= TestFalse(TEXT("GAS 선소진 이후 전체 종료"), Next());

		return bPassed;
	}

	// 음수 및 배열 범위를 초과한 탐색 위치를 차단한다.
	if (Parameters == TEXT("InvalidCursor"))
	{
		AddMassHit(MassA, 0.10);

		const int32 ActorIndex = AddActorHit(0.20);

		auto CheckInvalidCursor = [&](int32 MassIndex, int32 GasIndex)
		{
			Cursor.MassIndex = MassIndex;
			Cursor.ActorIndex = GasIndex;

			bPassed &= TestFalse(TEXT("잘못된 탐색 위치 차단"), Next());

			// 실패한 호출에서 탐색 위치를 임의로 변경하지 않는다.
			bPassed &= ExpectCursor(MassIndex, GasIndex);
		};

		CheckInvalidCursor(-1, 0);
		CheckInvalidCursor(0, -1);

		CheckInvalidCursor(2, 0);
		CheckInvalidCursor(0, 2);

		CheckInvalidCursor(MAX_int32, 0);
		CheckInvalidCursor(0, MAX_int32);

		// 배열 크기와 동일한 탐색 위치는 정상적인 소진 상태이다.
		Cursor = FHitCursor{1, 0};

		bPassed &= ExpectNext(ActorTarget, 0.20, ActorIndex);
		bPassed &= ExpectCursor(1, 1);

		Cursor = FHitCursor{0, 1};

		bPassed &= ExpectNext(MassA, 0.10, INDEX_NONE);
		bPassed &= ExpectCursor(1, 1);

		return bPassed;
	}

	// GAS 후보가 잘못된 원본 충돌 인덱스를 참조하면
	// 탐색 위치를 유지하고 반환을 중단한다.
	if (Parameters == TEXT("InvalidHitIndex"))
	{
		const int32 ValidIndex = AddActorHit(0.30);

		// 음수 인덱스를 참조하는 상황.
		WorldHits.ActorHits[0].HitIndex = INDEX_NONE;

		bPassed &= TestFalse(TEXT("원본 충돌 인덱스 미설정 차단"), Next());

		bPassed &= ExpectCursor(0, 0);

		// 배열 크기와 동일한 인덱스는 유효하지 않다.
		WorldHits.ActorHits[0].HitIndex = WorldHits.RawHits.Num();

		bPassed &= TestFalse(TEXT("원본 충돌 배열 범위 초과 차단"), Next());

		bPassed &= ExpectCursor(0, 0);

		// 극단적으로 큰 인덱스도 차단한다.
		WorldHits.ActorHits[0].HitIndex = MAX_int32;

		bPassed &= TestFalse(TEXT("비정상적으로 큰 원본 인덱스 차단"), Next());

		bPassed &= ExpectCursor(0, 0);

		// 정상 인덱스로 복구하면 기존 후보를 다시 조회할 수 있다.
		WorldHits.ActorHits[0].HitIndex = ValidIndex;

		bPassed &= ExpectNext(ActorTarget, 0.30, ValidIndex);
		bPassed &= ExpectCursor(0, 1);

		return bPassed;
	}

	// 충돌 후보 반환에 실패하더라도
	// 마지막으로 성공한 출력 결과와 탐색 위치를 유지한다.
	if (Parameters == TEXT("PreserveOutput"))
	{
		const int32 ActorIndex = AddActorHit(0.20);

		AddMassHit(MassA, 0.60);

		// 정상적으로 첫 번째 충돌 결과를 반환받는다.
		if (!ExpectNext(ActorTarget, 0.20, ActorIndex))
		{
			return false;
		}

		// 마지막 성공 결과를 별도로 보관한다.
		const FOrderedHit PreviousHit = Hit;

		// 실패 시 기존 결과가 유지되는지 반복 검증한다.
		auto CheckPreserved = [&]()
		{
			const FHitCursor PreviousCursor = Cursor;

			bPassed &= TestFalse(TEXT("잘못된 충돌 후보 반환 차단"), Next());

			bPassed &= TestTrue(TEXT("실패 시 기존 충돌 대상 유지"), Hit.Target == PreviousHit.Target);

			bPassed &= TestEqual(TEXT("실패 시 기존 충돌 시각 유지"), Hit.Time, PreviousHit.Time);

			bPassed &= TestEqual(TEXT("실패 시 기존 충돌 인덱스 유지"), Hit.HitIndex, PreviousHit.HitIndex);

			bPassed &= ExpectCursor(PreviousCursor.MassIndex, PreviousCursor.ActorIndex);
		};

		// 다음 충돌 후보가 벽 뒤에 있는 상황.
		WorldHits.BlockTime = 0.50;
		CheckPreserved();

		// 월드 충돌 시각이 비정상적인 상황.
		WorldHits.BlockTime = std::numeric_limits<double>::quiet_NaN();

		CheckPreserved();

		WorldHits.BlockTime = std::numeric_limits<double>::infinity();

		CheckPreserved();

		// 정상적인 월드 충돌 조건으로 복구한다.
		WorldHits.BlockTime = EnemySweep::NoHit;

		// Mass 충돌 시각이 비정상적인 상황.
		MassHits[0].Time = -0.10;
		CheckPreserved();

		MassHits[0].Time = 1.10;
		CheckPreserved();

		MassHits[0].Time = std::numeric_limits<double>::quiet_NaN();

		CheckPreserved();

		// 잘못된 탐색 위치에서도 기존 결과를 유지한다.
		MassHits[0].Time = 0.60;

		Cursor.MassIndex = -1;
		CheckPreserved();

		// 탐색 조건을 정상화하면 다음 후보를 반환할 수 있어야 한다.
		Cursor.MassIndex = 0;

		bPassed &= ExpectNext(MassA, 0.60, INDEX_NONE);
		bPassed &= ExpectCursor(1, 1);

		return bPassed;
	}

	// 등록되지 않은 테스트 조건은 명시적으로 실패 처리한다.
	AddError(FString::Printf(TEXT("알 수 없는 통합 충돌 순서 테스트 조건: %s"), *Parameters));

	return false;
}



#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR