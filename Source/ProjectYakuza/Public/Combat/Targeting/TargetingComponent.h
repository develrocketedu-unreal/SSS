// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Combat/Enemy/EnemyTarget.h"
#include "TargetingComponent.generated.h"

class AEnemyCharacter;

UCLASS(ClassGroup=(Combat), meta=(BlueprintSpawnableComponent))
class PROJECTYAKUZA_API UTargetingComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UTargetingComponent();

	bool StartTargeting(float InSearchRadius, float InProjectileRadius, bool bInRequireClearShot);
	void StopTargeting();

	/**
	 * 현재 타기팅을 유지하면서 적 탐색 반경만 갱신한다.
	 *
	 * 탐색 반경이 변경된 경우 기존 대상 선정 규칙을 사용하여
	 * 현재 대상과 주변 적을 다시 평가한다.
	 *
	 * 기존 탐색 타이머와 공격 주기는 유지한다.
	 */
	bool UpdateSearchRadius(float InSearchRadius);

	UFUNCTION(BlueprintPure, Category = "Targeting")
	AEnemyCharacter* GetCurrentTarget() const;

	// Mass 대상은 Actor 조회 시 null을 반환하므로 공통 조준에는 위치 조회를 사용한다.
	bool GetTargetLocation(FVector& Out) const;
	bool GetTargetForShot(FVector& Out);

	// 첫 조준 또는 대상 교체가 확정되면 발사 전에 동기적으로 알린다.
	DECLARE_EVENT(UTargetingComponent, FOnTargetAcquired)
	FOnTargetAcquired& OnTargetAcquired() { return TargetAcquired; }
	
protected:
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

public:
	void RefreshTarget();

	bool CanTarget() const;
	bool IsCandidateValid(const AEnemyCharacter* Enemy) const;
	bool Resolve(const FEnemyTarget& Target, FVector& Out) const;
	bool HasClearShot(const FVector& Point) const;

	UPROPERTY(EditDefaultsOnly, Category = "Targeting", meta = (ClampMin = "0.05", Units = "s"))
	float TargetRefreshInterval = 0.1f;

	UPROPERTY(EditDefaultsOnly, Category = "Targeting", meta = (ClampMin = "0.1", ClampMax = "1.0"))
	float TargetSwitchDistanceRatio = 0.8f;

	FEnemyTarget CurrentTarget;
	FTimerHandle TargetRefreshTimerHandle;

	float SearchRadius = 0.0f;
	float ProjectileRadius = 0.0f;

	bool bRequireClearShot = true;
	bool bTargetingActive = false;

private:
	FOnTargetAcquired TargetAcquired;
};
