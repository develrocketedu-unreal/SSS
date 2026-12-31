#pragma once

#if WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR

#include "Misc/AutomationTest.h"
#include "Combat/Enemy/EnemyTarget.h"
#include "Combat/Enemy/MassEnemyData.h"
#include "Combat/Wave/EnemyStatScaling.h"

class AEnemyCharacter;
class AEnemySpawner;
class ARecastNavMesh;
class UMassEnemySubsystem;
class UWorld;

namespace ProjectilePierceTest
{
	FEnemyTarget MakeActorTarget();
	FEnemyTarget MakeMassTarget(int32 Index, int32 SerialNumber);
	AEnemyCharacter* SpawnGasEnemy(UWorld* World, double X);
	AActor* SpawnTestWall(UWorld* World, double X);

	/**
 * Mass 적 생성에 필요한 테스트 전용 설정과 자원을 관리한다.
 *
 * 하나의 테스트에서 여러 적을 생성하더라도
 * 스포너와 메시 설정을 반복해서 초기화하지 않는다.
 */
	struct FMassTestSetup
	{
		UMassEnemySubsystem* Mass = nullptr;
		AEnemySpawner* Spawner = nullptr;

		FMassEnemyDefinition Definition;
		FEnemyStatScaling Scaling;

		const ARecastNavMesh* Nav = nullptr;

		/**
		 * 기존 Mass 충돌 테스트의 생성 조건을 초기화한다.
		 * 실제 게임의 데이터 에셋은 수정하지 않는다.
		 */
		bool Initialize(FAutomationTestBase& Test, UWorld* World);

		/**
		 * 지정한 위치에 실제 Mass 적 엔티티를 생성한다.
		 * 기존 Spawn 함수에서 공간 Grid 등록까지 수행한다.
		 */
		FEnemyTarget Spawn(double X) const;
	};
}

#endif // WITH_DEV_AUTOMATION_TESTS && WITH_EDITOR
