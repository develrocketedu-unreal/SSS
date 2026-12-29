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

	UFUNCTION(BlueprintPure, Category = "Targeting")
	AEnemyCharacter* GetCurrentTarget() const;

	// Actor getters return null for Mass. Position is shared by both paths.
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
