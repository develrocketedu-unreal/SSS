// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XPOrb.generated.h"

class USphereComponent;
class UStaticMeshComponent;

/**
 * 몬스터 처치 시 생성되는 경험치 오브.
 * 플레이어와의 Overlap을 감지하여 경험치를 지급한다.
 */
UCLASS()
class PROJECTYAKUZA_API AXPOrb : public AActor
{
	GENERATED_BODY()

	// Mass 사망 보상은 오브의 BeginPlay 전에 확정해야 즉시 획득해도 올바른 양이 지급된다.
	friend class UMassEnemySubsystem;

public:
	AXPOrb();

	/**
	 * 오브 생성 시 지급할 경험치량을 초기화한다.
	 * 지연 생성된 오브의 BeginPlay 호출 전에 사용한다.
	 *
	 * @param InXPAmount 획득 시 지급할 경험치량
	 * @return 초기화 성공 여부
	 */
	bool Initialize(int32 InXPAmount);

	/**
	 * 지정된 위치에 경험치 오브를 생성한다.
	 *
	 * 생성 직후 플레이어와 접촉하는 경우에도 올바른 경험치가
	 * 지급되도록 BeginPlay 이전에 경험치량을 초기화한다.
	 *
	 * @param World 오브를 생성할 월드
	 * @param OrbClass 생성할 경험치 오브 클래스
	 * @param Location 오브 생성 위치
	 * @param InXPAmount 획득 시 지급할 경험치량
	 * @param OutOrb 생성 후 남아 있는 오브를 반환받을 선택적 인자
	 * @return 오브 생성 및 초기화 성공 여부
	 */
	static bool TrySpawn(UWorld* World,TSubclassOf<AXPOrb> OrbClass,const FVector& Location,int32 InXPAmount,AXPOrb** OutOrb = nullptr);

protected:
	virtual void BeginPlay() override;

private:
#if WITH_DEV_AUTOMATION_TESTS
	// 자동화 테스트에서 초기화된 경험치량을 직접 검증한다.
	friend class FXPOrbInitializationTest;

	// BeginPlay 이후 경험치량 변경 방지 여부를 검증한다.
	friend class FXPOrbLifecycleTest;

	// 경험치 지급 처리 중 추가 획득 요청이 차단되는지 검증한다.
	friend class FXPOrbDuplicateCollectionTest;

	// 몬스터 사망으로 생성된 오브의 경험치 지급량을 검증한다.
	friend class FXPDropSpawnOnDeathTest;
#endif

	// 플레이어의 경험치 획득 범위를 감지
	UPROPERTY(VisibleAnywhere, Category = "XP")
	TObjectPtr<USphereComponent> Collision;

	// 경험치 오브의 외형 담당
	UPROPERTY(VisibleAnywhere, Category = "XP")
	TObjectPtr<UStaticMeshComponent> Mesh;

	// 획득 시 플레이어에게 지급할 경험치, 몬스터 종류에 따라 생성 시 지급량을 지정할 수 있음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "XP", meta = (AllowPrivateAccess = "true", ClampMin = "1", ExposeOnSpawn = "true"))
	int32 XPAmount = 10;

	// 동일한 오브의 중복 획득 방지.
	bool bCollected = false;

	// 플레이어가 획득 범위에 진입했을 때 호출
	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
};
