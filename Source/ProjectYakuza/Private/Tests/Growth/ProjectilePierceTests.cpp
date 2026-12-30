#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Combat/Projectile/ProjectileTypes.h"
#include "Combat/Enemy/EnemyTarget.h"
#include "Character/EnemyCharacter.h"
#include "Engine/World.h"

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

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR