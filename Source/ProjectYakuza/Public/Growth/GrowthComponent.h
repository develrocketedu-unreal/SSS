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
	
	UPROPERTY(VisibleInstanceOnly, Category = "Growth")
	int32 XP = 0;
	
	UPROPERTY(VisibleInstanceOnly, Category = "Growth")
	int32 PendingChoices = 0;
};
