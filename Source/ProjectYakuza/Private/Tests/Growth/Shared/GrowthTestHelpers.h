#pragma once

#if WITH_DEV_AUTOMATION_TESTS

#include "CoreMinimal.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Character/EnemyCharacter.h"

/**
 * 성장 시스템 자동화 테스트에서 공통으로 사용하는 헬퍼 함수.
 *
 * 테스트 월드 생성 및 종료, 몬스터 생성 등의
 * 반복되는 준비 작업을 공통으로 관리한다.
 */
namespace GrowthTest
{
	/**
	 * 실제 게임 맵과 분리된 테스트용 월드를 생성한다.
	 * 충돌 이벤트가 발생하도록 월드 초기화와 BeginPlay를 수행한다.
	 */
	inline UWorld* CreateTestWorld()
	{
		if (!GEngine)
		{
			return nullptr;
		}

		UWorld* World = UWorld::CreateWorld(EWorldType::Game, false);

		if (!World)
		{
			return nullptr;
		}

		// 테스트 월드를 엔진에 등록한다.
		// 액터 생성 및 제거 시 월드 컨텍스트를 정상적으로 조회할 수 있게 한다.
		FWorldContext& WorldContext = GEngine->CreateNewWorldContext(EWorldType::Game);

		WorldContext.SetCurrentWorld(World);

		// 테스트 월드에 존재하는 액터를 초기화한다.
		World->InitializeActorsForPlay(World->URL);

		// 실제 Overlap 이벤트를 처리할 수 있도록 플레이를 시작한다.
		World->GetWorldSettings()->NotifyBeginPlay();

		return World;
	}

	/**
	 * 테스트 종료 시 월드와 월드 컨텍스트를 정리한다.
	 * 테스트 간 상태가 공유되지 않도록 생성한 자원을 반환한다.
	 */
	inline void DestroyTestWorld(UWorld* World)
	{
		if (!World)
		{
			return;
		}

		// BeginPlay를 수행한 액터의 종료 처리를 진행한다.
		World->EndPlay(EEndPlayReason::Quit);

		// 테스트용 월드 컨텍스트를 엔진에서 제거한다.
		if (GEngine)
		{
			GEngine->DestroyWorldContext(World);
		}

		// 테스트 월드를 제거한다.
		World->DestroyWorld(false);
	}

	/**
	 * 실제 몬스터 Blueprint를 이용해 비플레이어 캐릭터를 생성한다.
	 * 경험치 오브의 몬스터 획득 차단을 검증하는 데 사용한다.
	 */
	inline AEnemyCharacter* SpawnEnemy(UWorld* World, const FVector& Location)
	{
		if (!World)
		{
			return nullptr;
		}

		// 프로젝트에서 사용 중인 테스트 몬스터 클래스를 불러온다.
		UClass* EnemyClass = LoadClass<AEnemyCharacter>(nullptr,TEXT("/Game/Game/Enemies/BP_TestEnemy.BP_TestEnemy_C"));

		if (!EnemyClass)
		{
			return nullptr;
		}

		const FTransform SpawnTransform(FRotator::ZeroRotator, Location);

		// AI 초기화 전에 테스트에 필요한 설정을 적용한다.
		AEnemyCharacter* Enemy = World->SpawnActorDeferred<AEnemyCharacter>(EnemyClass,SpawnTransform,
				nullptr,nullptr,ESpawnActorCollisionHandlingMethod::AlwaysSpawn);

		if (!IsValid(Enemy))
		{
			return nullptr;
		}

		// 이번 테스트에서는 AI 이동과 행동이 필요하지 않다.
		Enemy->AutoPossessAI = EAutoPossessAI::Disabled;

		Enemy->FinishSpawning(SpawnTransform);

		return IsValid(Enemy) ? Enemy : nullptr;
	}
}

#endif // WITH_DEV_AUTOMATION_TESTS