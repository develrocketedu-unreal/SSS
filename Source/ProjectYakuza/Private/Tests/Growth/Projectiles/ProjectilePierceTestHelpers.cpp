#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "ProjectilePierceTestHelpers.h"
#include "Character/EnemyCharacter.h"
#include "Engine/World.h"
#include "Combat/Enemy/MassEnemySubsystem.h"
#include "Combat/Enemy/EnemySpawner.h"

// 실제 Mass 적 생성에 필요한 메시 및 내비게이션
#include "Engine/SkeletalMesh.h"
#include "NavMesh/RecastNavMesh.h"

#include "Tests/Growth/Shared/GrowthTestHelpers.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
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
	FEnemyTarget MakeActorTarget()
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
	FEnemyTarget MakeMassTarget(int32 Index, int32 SerialNumber)
	{
		// 대상 식별에 필요한 유효한 월드 객체 참조만 사용한다.
		// 실제 월드 시뮬레이션은 수행하지 않는다.
		UWorld* World = GetMutableDefault<UWorld>();

		const FMassEntityHandle Entity(Index, SerialNumber);

		// 기존 TargetingComponent의 Mass 대상 생성 규칙을 따른다.
		return FEnemyTarget{nullptr, World, Entity};
	}

	/**
	 * 충돌 탐색 및 실제 피해 검증용 GAS 적을 생성한다.
	 *
	 * 기존 BP_TestEnemy 생성 기능을 재사용하고
	 * 체력과 충돌 조건을 테스트 기준으로 통일한다.
	 */
	AEnemyCharacter* SpawnGasEnemy(UWorld* World, double X)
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

		// 실제 GameplayEffect 적용 전 체력을 100으로 통일한다.
		constexpr float InitialHealth = 100.0f;

		ASC->SetNumericAttributeBase(UBaseAttributeSet::GetMaxHealthAttribute(), InitialHealth);

		ASC->SetNumericAttributeBase(UBaseAttributeSet::GetHealthAttribute(), InitialHealth);

		UCapsuleComponent* Capsule = Enemy->GetCapsuleComponent();

		if (!IsValid(Capsule))
		{
			return nullptr;
		}

		// 기존 충돌 탐색 테스트의 캡슐 설정을 유지한다.
		Capsule->SetCapsuleSize(42.0f, 88.0f);

		Capsule->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

		Capsule->SetCollisionObjectType(ECC_Pawn);
		Capsule->SetCollisionResponseToAllChannels(ECR_Block);

		return Enemy;
	}

	bool FMassTestSetup::Initialize(FAutomationTestBase& Test, UWorld* World)
	{
		if (!IsValid(World))
		{
			return false;
		}

		Mass = World->GetSubsystem<UMassEnemySubsystem>();

		if (!Test.TestNotNull(TEXT("Mass 서브시스템 조회"), Mass))
		{
			return false;
		}

		Spawner = World->SpawnActor<AEnemySpawner>();

		if (!Test.TestNotNull(TEXT("Mass 적 스포너 생성"), Spawner))
		{
			return false;
		}

		// 기존 Mass 적 충돌 테스트의 기본 체력 및 크기.
		Definition.MaxHealth = 100.0f;
		Definition.Radius = 42.0f;
		Definition.HalfHeight = 88.0f;

		// 관통 검증과 무관한 경험치 드롭을 비활성화한다.
		Definition.XP = 0;
		Definition.OrbClass = nullptr;

		// 실제 프로젝트의 Mass 몬스터 메시를 재사용한다.
		Definition.Mesh = LoadObject<USkeletalMesh>(
			nullptr,
			TEXT("/Game/Game/Enemies/Megaspikan/MegaspikanLarvae/Meshes/SK_MegaspikanLarvae.SK_MegaspikanLarvae"));

		if (!Test.TestNotNull(TEXT("Mass 적 메시 로드"), Definition.Mesh.Get()))
		{
			return false;
		}

		if (!Test.TestTrue(TEXT("Mass 적 설정 유효성"), Definition.IsConfigured()))
		{
			return false;
		}

		// 이동 처리 없이 실제 Mass 생성 기능만 사용한다.
		Nav = GetDefault<ARecastNavMesh>();

		return Test.TestNotNull(TEXT("내비게이션 기본 객체 조회"), Nav);
	}

	FEnemyTarget FMassTestSetup::Spawn(double X) const
	{
		if (!IsValid(Mass) || !IsValid(Spawner) || !IsValid(Nav))
		{
			return FEnemyTarget{};
		}

		const FVector Location(X, 0.0, 100.0);

		return Mass->Spawn(*Spawner, Definition, Scaling, Location, *Nav);
	}

	/**
	 * 투사체 충돌 탐색 및 실제 관통 피해 검증에 사용할
	 * 테스트 전용 월드 장애물을 생성한다.
	 *
	 * 기존 일반 탄환과 동일한 WorldStatic 채널을 사용한다.
	 */
	AActor* SpawnTestWall(UWorld* World, double X)
	{
		if (!IsValid(World))
		{
			return nullptr;
		}

		AActor* Wall = World->SpawnActor<AActor>();

		if (!IsValid(Wall))
		{
			return nullptr;
		}

		UBoxComponent* WallCollision = NewObject<UBoxComponent>(Wall);

		if (!IsValid(WallCollision))
		{
			Wall->Destroy();
			return nullptr;
		}

		Wall->SetRootComponent(WallCollision);

		// 기존 Wall 테스트와 동일한 충돌 크기를 유지한다.
		// X축 전체 두께는 40cm이다.
		WallCollision->SetBoxExtent(FVector(20.0, 200.0, 200.0));

		WallCollision->SetCollisionEnabled(ECollisionEnabled::QueryOnly);

		WallCollision->SetCollisionObjectType(ECC_WorldStatic);
		WallCollision->SetCollisionResponseToAllChannels(ECR_Block);
		WallCollision->SetGenerateOverlapEvents(false);

		WallCollision->RegisterComponent();

		Wall->SetActorLocation(FVector(X, 0.0, 100.0));

		return Wall;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
