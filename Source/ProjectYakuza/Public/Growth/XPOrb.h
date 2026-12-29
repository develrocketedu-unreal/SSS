// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "XPOrb.generated.h"

class USphereComponent;
class UStaticMeshComponent;

/**
 * 몬스터 처치 시 드랍되는 경험치 오브
 * 플레이어와의 충들을 감지하여 경험치를 지급
 */
UCLASS()
class PROJECTYAKUZA_API AXPOrb : public AActor
{
	GENERATED_BODY()

	// Mass 사망 보상은 오브의 BeginPlay 전에 확정해야 즉시 획득해도 올바른 양이 지급된다.
	friend class UMassEnemySubsystem;

public:
	AXPOrb();

protected:
	virtual void BeginPlay() override;

private:
	//플레이어의 경험치 획듣 범위를 감지
	UPROPERTY(VisibleAnywhere, Category = "XP")
	TObjectPtr<USphereComponent> Collision;

	//경험치 오브의 외형 담당
	UPROPERTY(VisibleAnywhere, Category = "XP")
	TObjectPtr<UStaticMeshComponent> Mesh;

	//획득 시 플레이어에게 지급할 경험치, 몬스터 종류에 따라 생성 시 지급량을 지정할 수 잇음
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "XP", meta = (AllowPrivateAccess = "true", ClampMin = "1", ExposeOnSpawn = "true"))
	int32 XPAmount = 10;

	//동일한 오브의 중복 획득 방지.
	bool bCollected = false;

	//플레이어가 획득 범위에 진입했을때 호출
	UFUNCTION()
	void OnOverlap(UPrimitiveComponent* OverlappedComponent, AActor* OtherActor, UPrimitiveComponent* OtherComp,
		int32 OtherBodyIndex, bool bFromSweep, const FHitResult& SweepResult);
};
