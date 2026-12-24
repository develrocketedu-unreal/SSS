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
	int32 RequiredXP = 0;
	
	// 현재 레벨에 필요한 경험치를 조회한다.
	TryGetRequiredXP(Level, RequiredXP);
	
	return RequiredXP;
}

bool UGrowthComponent::TryGetRequiredXP(int32 InLevel, int32& OutXP) const
{
	OutXP = 0;
	
	//데이터테이블 할당 여부를 확인한다.
	if (!IsValid(LevelTable))
	{
		UE_LOG(LogTemp, Error, TEXT("[Growth] LevelTable is not assigned"));
		
		return false;
	}
	
	// 잘못된 레벨 및 성장 설정을 차단한다.
	if (InLevel < 1 || TableEndLevel < 1 || XPIncrement <= 0)
	{
		UE_LOG(LogTemp, Error, TEXT("[Growth] Invalid growth settings."));

		return false;
	}
	
	// 테이블 범위 내에서는 현재 레벨을 조회. 범위를 초과하면 마지막 레벨을 공식의 기준으로 사용
	const int32 LookupLevel = FMath::Min(InLevel, TableEndLevel);
	
	// 실제 조회에 사용할 레벨을 행 이름으로 변환한다.
    const FName RowName(*FString::FromInt(LookupLevel));
	
	const FLevelData* Row = LevelTable->FindRow<FLevelData>(RowName,TEXT("UGrowthComponent::TryGetRequiredXP"),false);
	
	// 행 누락과 유효하지 않은 요구 경험치를 차단한다.
    if (!Row || Row->RequiredXP <= 0)
    {
        UE_LOG(LogTemp, Error, TEXT("[Growth] Invalid level data. Table=%s, Level=%d"), *GetNameSafe(LevelTable), LookupLevel);
    
        return false;
    }

	// 테이블에서 직접 관리하는 레벨 구간.
	if (InLevel <= TableEndLevel)
	{
		OutXP = Row->RequiredXP;
		return true;
	}

	// 테이블 마지막 레벨을 초과한 횟수를 계산
	const int32 ExtraLevels = InLevel - TableEndLevel;

	// 선형 증가 공식 적용. 곱셈 과정에서 발생할 수 있는 정수 오버플로를 방지
	const int64 CalculatedXP = static_cast<int64>(Row->RequiredXP) + static_cast<int64>(ExtraLevels) * XPIncrement;

	// int32가 표현할 수 있는 최대 요구 경험치로 제한
	OutXP = static_cast<int32>(FMath::Min<int64>(CalculatedXP, MAX_int32));
	
	return true;
}



void UGrowthComponent::AddXP(int32 Amount)
{
	// 기존 블루프린트 호출과의 호환성을 유지한다.
	TryAddXP(Amount);
}

bool UGrowthComponent::TryAddXP(int32 Amount)
{
	// 0 이하의 경험치 획득 요청은 무시한다..
	if (Amount <= 0)
	{
		return false;
	}
	
	const int32 OldLevel = Level;
	
	// 계산 중 데이터 오류가 발생해도 기존 상태를 보존한다.
	int32 NewLevel = Level;
	int32 RequiredXP = 0;

	// 경험치 덧셈 과정의 정수 오버플로를 방지한다.
	int64 RemainingXP = static_cast<int64>(XP) + Amount;
	
	// 잔여 경험치가 충분한 동안 다중 레벨업을 처리한다.
	while (true)
	{
		// 데이터 오류가 발생하면 이번 획득 처리를 취소.
		if (!TryGetRequiredXP(NewLevel, RequiredXP))
		{
			return false;
		}

		// 다음 레벨에 필요한 경험치가 부족하면 계산을 종료한다.
		if (RemainingXP < RequiredXP)
		{
			break;
		}

		// 레벨 변수의 정수 표현 범위를 보호한다.
		if (NewLevel == MAX_int32)
		{
			UE_LOG(LogTemp, Error, TEXT("[Growth] Level exceeds integer range."));

			return false;
		}
		
		RemainingXP -= RequiredXP;
		++NewLevel;
	}
	
	// 모든 검증이 완료된 이후 실제 성장 상태를 갱신한다.
	Level = NewLevel;
	XP = static_cast<int32>(RemainingXP);
	
	// 상승한 레벨 수를 계산한다.
	const int32 GainedLevels = NewLevel - OldLevel;

	// 레벨업 1회당 증강 선택권 1개를 지급한다.
	PendingChoices += GainedLevels;

	// 최종 경험치 상태를 UI에 전달한다.
	OnXPChanged.Broadcast(XP, RequiredXP);

	// 다중 레벨업 시 최종 결과를 한 번만 전달한다.
	if (GainedLevels > 0)
	{
		OnLevelUp.Broadcast(OldLevel, Level);
		OnChoicesChanged.Broadcast(PendingChoices);
	}
	
	//다중 레벨업 시 최종 결과를 한 번만 전달한다.
	if (GainedLevels > 0)
	{
		OnLevelUp.Broadcast(OldLevel, Level);
		OnChoicesChanged.Broadcast(PendingChoices);
	}
	
	//경험치 지급 및 성장 상태 갱신 완료
	return true;
}
