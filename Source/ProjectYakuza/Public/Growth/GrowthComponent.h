// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GrowthComponent.generated.h"

// 경험치 획득 후 현재 경험치와 다음 레벨 요구 경험치를 전달한다.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnXPChanged, int32, CurrentXP, int32, RequiredXP);

// 다중 레벨업을 포함하여 이전 레벨과 최종 레벨을 한 번만 전달한다.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FOnLevelUp, int32, OldLevel, int32, NewLevel);

// 사용 가능한 증강 선택권 수가 변경되었음을 알린다.
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FOnChoicesChanged, int32, PendingChoices);


class UDataTable;

UCLASS(ClassGroup=(Custom), meta=(BlueprintSpawnableComponent))
class PROJECTYAKUZA_API UGrowthComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	// Sets default values for this component's properties
	UGrowthComponent();
	
	UFUNCTION(BlueprintCallable, Category = "Growth")
	void AddXP(int32 Amount);
	
	//경험치 획득을 시도하고 실제 지급 성공 여부 반환, 경험치 오브 등 지급 결과가 필요한 시스템에서 사용
	UFUNCTION(BlueprintCallable, Category = "Growth")
	bool TryAddXP(int32 Amount);
	
	UFUNCTION(BlueprintPure, Category = "Growth")
	int32 GetRequiredXP() const;
	
	UFUNCTION(BlueprintPure, Category = "Growth")
	int32 GetLevel() const {return Level;}
	
	UFUNCTION(BlueprintPure, Category = "Growth")
	int32 GetXP() const {return XP;}
	
	UFUNCTION(BlueprintPure, Category = "Growth")
	int32 GetPendingChoices() const {return PendingChoices;}
	
	UPROPERTY(BlueprintAssignable, Category = "Growth")
	FOnXPChanged OnXPChanged;
	
	UPROPERTY(BlueprintAssignable, Category = "Growth")
	FOnLevelUp OnLevelUp;
	
	UPROPERTY(BlueprintAssignable, Category = "Growth")
	FOnChoicesChanged OnChoicesChanged;

private:
	UPROPERTY(EditDefaultsOnly, Category = "Growth|Data")
	TObjectPtr<UDataTable> LevelTable;
	
	UPROPERTY(VisibleInstanceOnly, Category = "Growth")
	int32 Level = 1;
	
	//지정된 레벨의 요구 경험치 조회, 데이터 누락 또는 잘못된 값은 조회 실패로 처리
	bool TryGetRequiredXP(int32 InLevel, int32& OutXP) const;
	
	// 데이터테이블에서 직접 관리하는 마지막 레벨. 해당 레벨 이후부터 선형 증가 공식을 적용
	UPROPERTY(EditDefaultsOnly, Category = "Growth|Data", meta = (ClampMin = "1"))
	int32 TableEndLevel = 20;

	// 데이터테이블 구간 이후 레벨당 추가되는 요구 경험치.
	UPROPERTY(EditDefaultsOnly, Category = "Growth|Data", meta = (ClampMin = "1"))
	int32 XPIncrement = 300;
	
	UPROPERTY(VisibleInstanceOnly, Category = "Growth")
	int32 XP = 0;
	
	UPROPERTY(VisibleInstanceOnly, Category = "Growth")
	int32 PendingChoices = 0;
};
