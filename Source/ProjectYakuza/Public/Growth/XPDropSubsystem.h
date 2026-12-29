#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "XPDropSubsystem.generated.h"

class AEnemyCharacter;
class AXPOrb;
class UDataTable;

/**
 * 몬스터 사망에 따른 경험치 오브 드롭을 관리한다.
 *
 * 월드 단위로 몬스터의 사망 이벤트를 구독하고,
 * 전투 시스템과 경험치 드롭 처리의 의존성을 분리한다.
 *
 * 이벤트 기반으로 동작하므로 별도의 Tick을 사용하지 않는다.
 */
UCLASS(BlueprintType)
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

	/**
     * 몬스터별 경험치 드롭 데이터와 오브 클래스를 설정한다.
	 *
	 * 데이터테이블과 오브 클래스가 모두 유효한 경우에만
	 * 새로운 드롭 설정을 적용한다.
	 *
	 * 설정에 실패하면 기존 정상 설정을 유지한다.
	 *
	 * @param InDropTable 몬스터별 경험치 지급 데이터테이블
	 * @param InOrbClass 사망 위치에 생성할 경험치 오브 클래스
	 * @return 드롭 설정 성공 여부
	 */
	UFUNCTION(BlueprintCallable, Category = "Growth|XPDrop")
	bool ConfigureDrops(UDataTable* InDropTable,TSubclassOf<AXPOrb> InOrbClass);

	/**
	 * 경험치 드롭 데이터테이블을 기반으로 조회용 캐시를 구성한다.
	 *
	 * 유효하지 않은 데이터 또는 동일한 몬스터 클래스가
	 * 중복 등록된 경우 기존 캐시를 유지하고 실패를 반환한다.
	 *
	 * @param InDropTable 몬스터별 경험치 드롭 데이터테이블
	 * @return 전체 데이터의 캐시 구축 성공 여부
	 */
	bool BuildDropCache(const UDataTable* InDropTable);

	/**
	 * 몬스터 클래스에 등록된 경험치 지급량을 조회한다.
	 *
	 * 등록되지 않은 클래스는 경험치를 지급하지 않는다.
	 *
	 * @param EnemyClass 조회할 몬스터 클래스
	 * @param OutXPAmount 조회된 경험치 지급량
	 * @return 경험치 데이터 조회 성공 여부
	 */
	bool TryGetXPAmount(TSubclassOf<AEnemyCharacter> EnemyClass,int32& OutXPAmount) const;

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

	// 몬스터 클래스 경로별 경험치 지급량을 저장한다.
	// 사망 시 데이터테이블 전체 순회 및 클래스 동기 로딩을 방지한다.
	TMap<FSoftObjectPath, int32> XPDropCache;

	// 몬스터 사망 시 생성할 경험치 오브 클래스.
	// 월드가 유지되는 동안 클래스 참조를 보관한다.
	UPROPERTY(Transient)
	TSubclassOf<AXPOrb> XPOrbClass;

#if WITH_DEV_AUTOMATION_TESTS

	// 자동화 테스트에서 사망 이벤트 수신 횟수를 검증한다.
	friend class FXPDropDeathEventTest;
	friend class FXPDropDestroyWithoutDeathTest;
	friend class FXPDropDuplicateDeathTest;

	// 실제 드롭 설정 및 설정 실패 시 기존 참조 보존을 검증한다.
	friend class FXPDropConfigureDropsTest;
	friend class FXPDropInvalidConfigurationTest;

	// 개발 자동화 테스트에서만 사용하는 사망 이벤트 수신 횟수
	int32 DeathEventCount = 0;

#endif
};