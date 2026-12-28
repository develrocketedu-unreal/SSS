#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "XPDropSubsystem.generated.h"

class AEnemyCharacter;

/**
 * 몬스터 사망에 따른 경험치 오브 드롭을 관리한다.
 *
 * 월드 단위로 몬스터의 사망 이벤트를 구독하고,
 * 전투 시스템과 경험치 드롭 처리의 의존성을 분리한다.
 *
 * 이벤트 기반으로 동작하므로 별도의 Tick을 사용하지 않는다.
 */
UCLASS()
class PROJECTYAKUZA_API UXPDropSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	// 월드 초기화 시 액터 생성 이벤트를 등록한다.
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;

	// 월드 종료 시 등록한 이벤트를 해제한다.
	virtual void Deinitialize() override;

	// 월드 플레이 시작 시 기존에 배치된 몬스터를 등록한다.
	virtual void OnWorldBeginPlay(UWorld& InWorld) override;

protected:
	// 실제 게임 및 PIE 월드에서만 시스템을 생성한다.
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
	// 새로 생성되는 액터 중 몬스터의 사망 이벤트를 등록한다.
	void HandleActorPreSpawn(AActor* Actor);

	// 몬스터의 사망 이벤트를 중복 없이 등록한다.
	void RegisterEnemy(AEnemyCharacter* Enemy);

	// 사망이 확정된 몬스터의 경험치 드롭을 처리한다.
	void HandleEnemyDeath(AEnemyCharacter* Enemy);

	// 월드 액터 생성 이벤트 해제에 사용할 핸들
	FDelegateHandle ActorPreSpawnHandle;

#if WITH_DEV_AUTOMATION_TESTS

	// 자동화 테스트에서 사망 이벤트 수신 횟수를 검증한다.
	friend class FXPDropDeathEventTest;
	friend class FXPDropDestroyWithoutDeathTest;
	friend class FXPDropDuplicateDeathTest;

	// 개발 자동화 테스트에서만 사용하는 사망 이벤트 수신 횟수
	int32 DeathEventCount = 0;

#endif
};