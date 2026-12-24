// Fill out your copyright notice in the Description page of Project Settings.


#include "Growth/GrowthComponent.h"

#include "Growth/GrowthTypes.h"
#include "Engine/DataTable.h"

UGrowthComponent::UGrowthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

int32 UGrowthComponent::GetRequiredXP() const
{
	if (!IsValid(LevelTable))
	{
		return 0;
	}
	
	const FName RowName(*FString::FromInt(Level));
	
	const FLevelData* Row = LevelTable->FindRow<FLevelData>(RowName,TEXT("UGrowthComponent::GetRequiredXP"),false);
	
	return Row ? Row->RequiredXP : 0;
}

void UGrowthComponent::AddXP(int32 Amount)
{
	if (Amount <= 0 || !IsValid(LevelTable))
	{
		return;
	}
	
	const int32 OldLevel = Level;
	
	int64 RemainingXP = static_cast<int64>(XP) + Amount;
	
	while (true)
	{
		const int32 RequiredXP = GetRequiredXP();
		
		if (RequiredXP <= 0)
		{
			RemainingXP = 0;
			break;
		}
		
		if (RemainingXP < RequiredXP)
		{
			break;
		}
		
		RemainingXP -= RequiredXP;
		
		++Level;
		++PendingChoices;
	}
	
	// 모든 레벨업 계산을 마친 후 잔여 경험치를 확정한다.
	XP = static_cast<int32>(RemainingXP);
	
	// 경험치 UI가 최종 상태를 표시하도록 갱신을 요청한다.
	OnXPChanged.Broadcast(XP, GetRequiredXP());
	
	// 한 번에 여러 레벨이 상승해도 이벤트는 한 번만 발생시킨다.
	if (Level != OldLevel)
	{
		OnLevelUp.Broadcast(OldLevel, Level);
		OnChoicesChanged.Broadcast(PendingChoices);
	}
}
