// Fill out your copyright notice in the Description page of Project Settings.


#include "Growth/GrowthComponent.h"

#include "Growth/GrowthTypes.h"
#include "Engine/DataTable.h"
#include "Engine/CurveTable.h"
#include "Curves/RealCurve.h"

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
	
	//경험치 지급 및 성장 상태 갱신 완료
	return true;
}

bool UGrowthComponent::TryRollGrade(int32 InLevel, EAugmentGrade& OutGrade)
{
	//추첨 실패시 출력값을 초기화, 호출자는 반드시 반환값 확인
	OutGrade = EAugmentGrade::Bronze;
	
	//등급별 가중치 테이블이 할당되어 있는지 확인
	if (!IsValid(AugmentRateTable))
	{
		UE_LOG(LogTemp, Error, TEXT("[Growth] AugmentRateTable is not assigned"));
		
		return false;
	}
	
	//잘못된 레벨 입력 차단
	if (InLevel < 1)
	{
		UE_LOG(LogTemp, Error, TEXT("[Growth] Invalid roll level: %d"), InLevel);
		
		return false;
	}
	
	//증강 등급과 CurveTable 행 이름 연결, Enum의 내부 정수값 혹은 선언 순서에 의존하지 않음
	struct FGradeEntry
	{
		EAugmentGrade Grade;
		FName RowName;
		float Weight;
	};
	
	FGradeEntry Entries[] = 
	{
		{EAugmentGrade::Bronze, TEXT("Bronze"), 0.0f},
		{EAugmentGrade::Silver, TEXT("Silver"), 0.0f},
		{EAugmentGrade::Gold, TEXT("Gold"), 0.0f},
		{EAugmentGrade::Platinum, TEXT("Platinum"), 0.0f}
	};
	
	float TotalWeight = 0.0f;
	
	//현재 레벨에 해당하는 등급별 등장 가중치 조회
	for (FGradeEntry& Entry : Entries)
	{
		const FRealCurve* Curve = AugmentRateTable->FindCurve(Entry.RowName, TEXT("UGrowthComponent::TryRollGrade"),false);
		
		//필수 등급 데이터가 누락된 경우 추첨을 중단
		if (!Curve)
		{
			UE_LOG(LogTemp, Error, TEXT("[Growth] Missing grade curve : %s"), *Entry.RowName.ToString());
			
			return false;
		}
		
		//CurveTable의 보간 기능을 사용하여 해당 레벨의 값을 계산
		Entry.Weight = Curve->Eval(static_cast<float>(InLevel));
		
		//잘못된 가중치가 확률 계산에 사용되는것 방지
		if (!FMath::IsFinite(Entry.Weight) || Entry.Weight < 0.0f)
		{
			UE_LOG(LogTemp, Error, TEXT("[Growth] InValid weight. Grade: %s, Weight: %f"), *Entry.RowName.ToString(),Entry.Weight);
			
			return false;
		}
		
		TotalWeight += Entry.Weight;
	}
	
	//모든 등급의 가중치가 0이거나 합계가 유효하지 않은 경우 정상적 추첨 진행 불가
	if (!FMath::IsFinite(TotalWeight) || TotalWeight <= 0.0f)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Growth] Invalid total grade weight"));
		
		return false;
	}
	
	//0 이상 전체 가중치 미만 범위에서 난수 생성.
	const float Roll = AugmentRandom.FRand() * TotalWeight;
	
	float AccumulatedWeight = 0.0f;
	
	//가중치를 누적하면서 난수가 포함된 구간의 등급을 선택.
	for (const FGradeEntry& Entry : Entries)
	{
		//가중치가 0인 등급은 추첨 대상에서 제외
		if (Entry.Weight <= 0.0f)
		{
			continue;
		}
		
		AccumulatedWeight += Entry.Weight;
		
		if (Roll < AccumulatedWeight)
		{
			OutGrade = Entry.Grade;
			return true;
		}
	}
	
	// 부동소수점 반올림 등으로 구간 선택에 실패한 경우를 기록한다.
	UE_LOG(LogTemp, Error, TEXT("[Growth] Grade roll failed. Roll: %f, Total: %f"), Roll, TotalWeight);

	return false;
}