// Fill out your copyright notice in the Description page of Project Settings.


#include "Growth/GrowthComponent.h"

#include "Growth/GrowthTypes.h"
#include "Engine/DataTable.h"
#include "Engine/CurveTable.h"
#include "Curves/RealCurve.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayAbilitySpec.h"
#include "AbilitySystem/AugmentTags.h"
#include "AbilitySystem/ProjectGameplayTags.h"
#include "Kismet/GameplayStatics.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "AbilitySystem/Abilities/GA_ActiveSkill.h"
#include "GameplayEffect.h"
#include "GameFramework/Actor.h"
#include "Templates/UnrealTemplate.h"

namespace
{
	/**
	 * 증강의 지급 방식과 기존 GameplayTag를 이용해
	 * 카드에 표시할 수치 형식을 결정한다.
	 *
	 * 개별 증강의 RowName에 의존하지 않으므로
	 * 같은 효과를 사용하는 다른 증강에도 재사용할 수 있다.
	 */
	EAugmentValueFormat ResolveValueFormat(const FAugmentRow& Row)
	{
		// 재화 보상에는 GameplayTag가 없으므로 지급 방식을 먼저 확인한다.
		if (Row.RewardType == ERewardType::Currency)
		{
			return EAugmentValueFormat::Currency;
		}

		// 공격속도 배율은 증가율로 변환하여 표시한다.
		if (Row.MagnitudeTag == AugmentTags::AttackSpeedMultiplier)
		{
			return EAugmentValueFormat::Multiplier;
		}

		// 최대 체력 증가는 고정 수치로 표시한다.
		if (Row.MagnitudeTag == AugmentTags::MaxHealthBonus)
		{
			return EAugmentValueFormat::Flat;
		}

		// 체력 재생은 초당 회복량으로 표시한다.
		if (Row.MagnitudeTag == AugmentTags::HealthRegen)
		{
			return EAugmentValueFormat::PerSecond;
		}

		// 긴급 수복은 최대 체력 대비 회복 비율을 표시한다.
		if (Row.MagnitudeTag == AugmentTags::HealAmount)
		{
			return EAugmentValueFormat::Percent;
		}

		// 표시 형식이 정의되지 않은 경우 원본 수치 노출을 생략한다.
		return EAugmentValueFormat::None;
	}
}

UGrowthComponent::UGrowthComponent()
{
	PrimaryComponentTick.bCanEverTick = false;

	// 모든 액티브 슬롯을 빈 상태로 초기화한다.
	// 슬롯 인덱스를 유지하기 위해 초기화 이후 배열 크기를 변경하지 않는다.
	ActiveSlots.Init(NAME_None, ActiveSlotCount);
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

bool UGrowthComponent::TryRollGrade(int32 InLevel,EAugmentGrade& OutGrade)
{
	// 전체 등급의 원본 확률을 검증하기 위한 추첨.
	// 실제 증강 보유 상태와 등록 여부의 영향을 받지 않는다.
	static const TSet<EAugmentGrade> AllGrades =
	{
		EAugmentGrade::Bronze,
		EAugmentGrade::Silver,
		EAugmentGrade::Gold,
		EAugmentGrade::Platinum
	};

	// 외부에는 기존 bool 반환 인터페이스를 유지한다.
	// 정상적인 등급 추첨에 성공한 경우에만 true를 반환한다.
	return RollGrade(InLevel, AllGrades, OutGrade) == EGradeRollResult::Success;
}

UGrowthComponent::EGradeRollResult UGrowthComponent::RollGrade(int32 InLevel,const TSet<EAugmentGrade>& AvailableGrades,EAugmentGrade& OutGrade)
{
	//추첨 실패시 출력값을 초기화, 호출자는 반드시 반환값 확인
	OutGrade = EAugmentGrade::Bronze;

	//등급별 가중치 테이블이 할당되어 있는지 확인
	if (!IsValid(AugmentRateTable))
	{
		UE_LOG(LogTemp, Error, TEXT("[Growth] AugmentRateTable is not assigned"));

		return EGradeRollResult::InvalidData;
	}

	//잘못된 레벨 입력 차단
	if (InLevel < 1)
	{
		UE_LOG(LogTemp, Error, TEXT("[Growth] Invalid roll level: %d"), InLevel);

		return EGradeRollResult::InvalidData;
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
		// 실제 추첨 후보가 없는 등급은 가중치 계산에서 제외한다.
		if (!AvailableGrades.Contains(Entry.Grade))
		{
			continue;
		}

		const FRealCurve* Curve = AugmentRateTable->FindCurve(Entry.RowName,TEXT("UGrowthComponent::RollGrade"),false);

		//필수 등급 데이터가 누락된 경우 추첨을 중단
		if (!Curve)
		{
			UE_LOG(LogTemp, Error, TEXT("[Growth] Missing grade curve : %s"), *Entry.RowName.ToString());

			return EGradeRollResult::InvalidData;
		}

		//CurveTable의 보간 기능을 사용하여 해당 레벨의 값을 계산
		Entry.Weight = Curve->Eval(static_cast<float>(InLevel));

		//잘못된 가중치가 확률 계산에 사용되는것 방지
		if (!FMath::IsFinite(Entry.Weight) || Entry.Weight < 0.0f)
		{
			UE_LOG(LogTemp, Error, TEXT("[Growth] InValid weight. Grade: %s, Weight: %f"), *Entry.RowName.ToString(),Entry.Weight);

			return EGradeRollResult::InvalidData;
		}

		TotalWeight += Entry.Weight;
	}

	// 음수 또는 유한하지 않은 가중치 합계는
	// 정상적인 밸런스 데이터로 사용할 수 없다.
	if (!FMath::IsFinite(TotalWeight) || TotalWeight < 0.0f)
	{
		UE_LOG(LogTemp, Error,TEXT("[Growth] Invalid total grade weight: %f"),TotalWeight);

		return EGradeRollResult::InvalidData;
	}

	// 현재 레벨에서 남은 모든 등급의 등장 확률이 0인 경우.
	// 정상적인 후보 소진으로 처리하고 대체 보상으로 보충한다.
	// 불필요한 난수 소비를 방지하기 위해 추첨 전에 반환한다.
	if (TotalWeight == 0.0f)
	{
		return EGradeRollResult::NoWeight;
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
			return EGradeRollResult::Success;
		}
	}

	// 부동소수점 반올림 등으로 구간 선택에 실패한 경우를 기록한다.
	UE_LOG(LogTemp, Error, TEXT("[Growth] Grade roll failed. Roll: %f, Total: %f"), Roll, TotalWeight);

	return EGradeRollResult::InvalidData;
}

int32 UGrowthComponent::GetAugmentRank(FName AugmentId) const
{
	// 보유하지 않은 증강은 0단계로 처리한다.
	return AugmentRanks.FindRef(AugmentId);
}

FName UGrowthComponent::GetActiveSlot(int32 SlotIndex) const
{
	// 잘못된 인덱스로 배열에 접근하는 것을 방지한다.
	if (!ActiveSlots.IsValidIndex(SlotIndex))
	{
		return NAME_None;
	}

	// 빈 슬롯은 초기화된 NAME_None을 그대로 반환한다.
	return ActiveSlots[SlotIndex];
}

int32 UGrowthComponent::FindActiveSlot(FName AugmentId) const
{
	// NAME_None은 빈 슬롯을 의미하므로
	// 실제 장착된 증강으로 검색하지 않는다.
	if (AugmentId.IsNone())
	{
		return INDEX_NONE;
	}

	// 미장착 상태라면 IndexOfByKey가 INDEX_NONE을 반환한다.
	return ActiveSlots.IndexOfByKey(AugmentId);
}

bool UGrowthComponent::HasEmptyActiveSlot() const
{
	// 빈 슬롯이 하나라도 있으면 신규 액티브를 장착할 수 있다.
	return ActiveSlots.Contains(NAME_None);
}

bool UGrowthComponent::TryActivateActiveSlot(int32 SlotIndex)
{
	// 증강 선택 처리 중이거나 게임이 일시정지된 상태에서는
	// 액티브 스킬을 발동하지 않는다.
	if (bSelectingAugment || UGameplayStatics::IsGamePaused(this))
	{
		return false;
	}

	// 기존 슬롯 조회 함수를 재사용한다.
	// 잘못된 인덱스와 빈 슬롯은 NAME_None을 반환한다.
	const FName AugmentId = GetActiveSlot(SlotIndex);

	if (AugmentId.IsNone())
	{
		return false;
	}

	// 장착 정보만 남아 있는 잘못된 상태에서
	// 스킬이 실행되는 것을 방지한다.
	const int32 CurrentRank = GetAugmentRank(AugmentId);

	if (CurrentRank <= 0)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Growth] Invalid active skill rank: %s | Slot=%d"), *AugmentId.ToString(), SlotIndex);

		return false;
	}

	// 증강 획득 시 저장한 GameplayAbility 핸들을 조회한다.
	// 액티브 스킬을 발동할 때마다 새로 지급하지 않는다.
	const FGameplayAbilitySpecHandle* Handle = GrantedAbilities.Find(AugmentId);

	// 핸들이 없거나 유효하지 않으면 발동을 중단한다.
	if (!Handle || !Handle->IsValid())
	{
		UE_LOG(LogTemp, Warning, TEXT("[Growth] Active ability handle not found: %s | Slot=%d"),
			*AugmentId.ToString(), SlotIndex);

		return false;
	}

	// Ability 실행 도중 컨테이너가 변경되더라도
	// 기존 Map 내부의 포인터에 의존하지 않도록 핸들을 복사한다.
	const FGameplayAbilitySpecHandle AbilityHandle = *Handle;

	// 액티브 증강 지급 시 사용한 기존 ASC를 조회한다.
	UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner());

	if (!IsValid(ASC))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Growth] Active skill ASC not found: %s"), *AugmentId.ToString());

		return false;
	}

	// 저장된 핸들이 실제 ASC에도 존재하는지 확인한다.
	const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(AbilityHandle);

	// 제거 예정이거나 다른 시스템에서 지급한 Ability는
	// 성장 시스템의 액티브 스킬로 실행하지 않는다.
	if (!Spec || !IsValid(Spec->Ability) || Spec->SourceObject.Get() != this || Spec->PendingRemove ||
		Spec->RemoveAfterActivation)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Growth] Invalid active ability spec: %s | Slot=%d"),
			*AugmentId.ToString(), SlotIndex);

		return false;
	}

	// 성장 시스템의 보유 단계와 GAS의 강화 단계가
	// 서로 다른 상태에서는 실행을 중단한다.
	if (Spec->Level != CurrentRank)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Growth] Active ability rank mismatch: %s | Rank=%d | Level=%d"),
			*AugmentId.ToString(), CurrentRank, Spec->Level);

		return false;
	}

	// 기존 프로젝트에서 사용하는 캐릭터 상태 태그를 재사용한다.
	// 사망 및 기절 상태에서는 액티브 스킬 입력을 차단한다.
	if (ASC->HasMatchingGameplayTag(ProjectGameplayTags::State_Dead) ||
		ASC->HasMatchingGameplayTag(ProjectGameplayTags::State_Stunned))
	{
		return false;
	}

	// 기존에 지급된 GameplayAbility의 발동을 요청한다.
	// 개별 쿨타임, 비용 및 추가 발동 조건은 GAS에서 처리한다.
	const bool bActivated = ASC->TryActivateAbility(AbilityHandle, false);

	// 쿨타임 등으로 인한 발동 실패는 정상적인 게임 동작이므로
	// 일반 경고 대신 상세 로그로 기록한다.
	UE_LOG(LogTemp, Verbose, TEXT("[Growth] Active skill: %s | Slot=%d | Rank=%d | Activated=%s"),
		*AugmentId.ToString(),SlotIndex,CurrentRank,bActivated ? TEXT("True") : TEXT("False"));

	return bActivated;
}

UGA_ActiveSkill* UGrowthComponent::FindAimingSkill(int32& OutSlotIndex) const
{
	// 조회 실패 시 이전 슬롯 인덱스가 남지 않도록 초기화한다.
	OutSlotIndex = INDEX_NONE;

	// 기존 액티브 스킬 지급 및 발동에 사용하는 ASC를 재사용한다.
	UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner());

	if (!IsValid(ASC))
	{
		return nullptr;
	}

	// 현재 장착된 QWER 슬롯만 조회한다.
	// 전체 GameplayAbility 목록을 순회하지 않는다.
	for (int32 SlotIndex = 0; SlotIndex < ActiveSlots.Num(); ++SlotIndex)
	{
		const FName AugmentId = GetActiveSlot(SlotIndex);

		// 장착된 스킬이 없는 슬롯은 건너뛴다.
		if (AugmentId.IsNone())
		{
			continue;
		}

		// 증강 획득 시 저장한 기존 GAS 핸들을 조회한다.
		const FGameplayAbilitySpecHandle* Handle = GrantedAbilities.Find(AugmentId);

		if (!Handle || !Handle->IsValid())
		{
			continue;
		}

		// 실제 ASC에 등록된 AbilitySpec을 확인한다.
		const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(*Handle);

		// 실행 중인 성장 시스템 소유 스킬만 조회한다.
		if (!Spec || !Spec->IsActive() || Spec->SourceObject.Get() != this || Spec->PendingRemove || Spec->RemoveAfterActivation)
		{
			continue;
		}

		// 클래스 기본 객체가 아닌 실제 실행 인스턴스를 사용한다.
		UGA_ActiveSkill* ActiveSkill = Cast<UGA_ActiveSkill>(Spec->GetPrimaryInstance());

		// 현재 조준 Task를 실행 중인 스킬만 반환한다.
		if (!IsValid(ActiveSkill) || !ActiveSkill->IsAiming())
		{
			continue;
		}

		OutSlotIndex = SlotIndex;

		return ActiveSkill;
	}

	return nullptr;
}

void UGrowthComponent::HandleActiveSkillInput(int32 SlotIndex)
{
	// 잘못된 슬롯 인덱스는 처리하지 않는다.
	if (!ActiveSlots.IsValidIndex(SlotIndex))
	{
		return;
	}

	// 증강 선택 및 게임 일시정지 중에는
	// 액티브 스킬 입력을 처리하지 않는다.
	if (bSelectingAugment || UGameplayStatics::IsGamePaused(this))
	{
		return;
	}

	int32 AimingSlotIndex = INDEX_NONE;

	UGA_ActiveSkill* AimingSkill = FindAimingSkill(AimingSlotIndex);

	if (IsValid(AimingSkill))
	{
		// 현재 조준 중인 슬롯을 다시 입력하면 취소한다.
		if (AimingSlotIndex == SlotIndex)
		{
			AimingSkill->CancelAim();
		}

		// 다른 슬롯이 입력되더라도 기존 조준을 유지한다.
		// 동시에 여러 조준 Task가 실행되는 것을 방지한다.
		return;
	}

	// 조준 중인 스킬이 없으면 기존 발동 경로를 재사용한다.
	// 장착 여부, 사망, 기절, 강화 단계 및 GAS 검사는
	// TryActivateActiveSlot에서 처리한다.
	TryActivateActiveSlot(SlotIndex);
}

void UGrowthComponent::ConfirmActiveSkillAim()
{
	// 증강 선택창과 일시정지 상태에서 발생한
	// 마우스 입력으로 스킬이 발동되지 않도록 한다.
	if (bSelectingAugment || UGameplayStatics::IsGamePaused(this))
	{
		return;
	}

	int32 AimingSlotIndex = INDEX_NONE;

	UGA_ActiveSkill* AimingSkill = FindAimingSkill(AimingSlotIndex);

	// 조준 중인 스킬이 없다면 아무 동작도 수행하지 않는다.
	if (!IsValid(AimingSkill))
	{
		return;
	}

	// 실제 클릭 위치의 재계산과 발동 가능 여부 검사는
	// 기존 GA 및 조준 Task에 위임한다.
	AimingSkill->ConfirmAim();
}

void UGrowthComponent::CancelActiveSkillAim()
{
	int32 AimingSlotIndex = INDEX_NONE;

	UGA_ActiveSkill* AimingSkill = FindAimingSkill(AimingSlotIndex);

	if (!IsValid(AimingSkill))
	{
		return;
	}

	// 기존 GA의 취소 절차를 통해
	// 조준 Task와 캐시를 함께 정리한다.
	AimingSkill->CancelAim();
}

int32 UGrowthComponent::PickEmptyActiveSlot(FRandomStream& Random) const
{
	// 최대 슬롯 개수가 고정되어 있으므로
	// 빈 슬롯 후보를 인라인 저장해 불필요한 힙 할당을 방지한다.
	TArray<int32, TInlineAllocator<ActiveSlotCount>> EmptySlots;

	// 기존에 장착된 액티브 슬롯은 후보에서 제외한다.
	for (int32 Index = 0; Index < ActiveSlots.Num(); ++Index)
	{
		if (ActiveSlots[Index].IsNone())
		{
			EmptySlots.Add(Index);
		}
	}

	// 모든 슬롯이 사용 중이면 난수를 소비하지 않는다.
	if (EmptySlots.IsEmpty())
	{
		return INDEX_NONE;
	}

	// 빈 슬롯이 하나뿐이면 해당 슬롯을 그대로 사용한다.
	if (EmptySlots.Num() == 1)
	{
		return EmptySlots[0];
	}

	// 비어 있는 슬롯 중 하나를 동일한 확률로 선택한다.
	const int32 RandomIndex =
		Random.RandRange(0, EmptySlots.Num() - 1);

	return EmptySlots[RandomIndex];
}

bool UGrowthComponent::TryGetCardData(FName AugmentId, FAugmentCardData& OutCardData) const
{
    // 조회 실패 시 이전 카드 정보가 남지 않도록 초기화한다.
    OutCardData = FAugmentCardData{};

    // 현재 실제로 선택 가능한 후보만 카드로 구성한다.
    // 기존 선택권 및 후보 목록 검증 로직을 재사용한다.
    if (!CanSelectAugment(AugmentId))
    {
        return false;
    }

    // 데이터테이블에서 증강 정의를 조회한다.
    const FAugmentRow* Row = AugmentTable->FindRow<FAugmentRow>(AugmentId,TEXT("UGrowthComponent::TryGetCardData"),false);

    if (!Row)
    {
        return false;
    }

    // 모든 검증을 통과한 데이터만 최종 출력에 전달한다.
    FAugmentCardData CardData;

    // 카드에 표시할 기본 정보를 복사한다.
    CardData.Id = AugmentId;
    CardData.DisplayName = Row->DisplayName;
    CardData.EffectLabel = Row->EffectLabel;
    CardData.Description = Row->Description;
    CardData.Icon = Row->Icon;

    // 증강 종류와 등급, 지급 방식을 설정한다.
    CardData.Kind = Row->Kind;
    CardData.Grade = Row->Grade;
    CardData.RewardType = Row->RewardType;

    // 효과 수치의 표시 형식을 결정한다.
    CardData.ValueFormat = ResolveValueFormat(*Row);

    const bool bReward = Row->Kind == EAugmentKind::Reward;

    // 일반 증강만 현재 단계와 다음 강화 단계를 표시한다.
    // 대체 보상은 구조체 기본값인 0단계를 유지한다.
    if (!bReward)
    {
        CardData.CurrentRank = GetAugmentRank(AugmentId);
        CardData.NextRank = CardData.CurrentRank + 1;
        CardData.MaxRank = Row->MaxRank;
    }

    // 표시할 수치가 존재하는 증강만 커브를 평가한다.
    if (CardData.ValueFormat != EAugmentValueFormat::None)
    {
        const FRealCurve* EvaluatedCurve = nullptr;

        // 기존에 보유한 증강은 현재 단계의 효과 수치도 조회한다.
        // 신규 획득 및 대체 보상은 이전 단계 수치가 없다.
        if (CardData.CurrentRank > 0)
        {
            const bool bCurrentValid = Row->Magnitude.EvaluateCurveAtLevel(CardData.CurrentValue,EvaluatedCurve,
                static_cast<float>(CardData.CurrentRank),TEXT("UGrowthComponent::TryGetCardData"));

            if (!bCurrentValid || !FMath::IsFinite(CardData.CurrentValue))
            {
                UE_LOG(LogTemp, Warning,TEXT("[Growth] Invalid current card value: %s"),*AugmentId.ToString());

                return false;
            }
        }

        // 대체 보상은 항상 1단계 수치를 사용한다.
        // 일반 증강은 다음 강화 단계의 수치를 사용한다.
        const int32 ValueRank = bReward ? 1 : CardData.NextRank;

        EvaluatedCurve = nullptr;

        const bool bNextValid = Row->Magnitude.EvaluateCurveAtLevel(CardData.NextValue,EvaluatedCurve,static_cast<float>(ValueRank),
            TEXT("UGrowthComponent::TryGetCardData"));

        if (!bNextValid || !FMath::IsFinite(CardData.NextValue))
        {
            UE_LOG(LogTemp, Warning,TEXT("[Growth] Invalid next card value: %s"),*AugmentId.ToString());

            return false;
        }
    }

    // 기간제 효과의 지속시간은 GameplayEffect 원본에서 조회한다.
    // 데이터테이블에 동일한 지속시간을 중복 저장하지 않는다.
    if (Row->EffectClass)
    {
        const UGameplayEffect* EffectCDO = Row->EffectClass.GetDefaultObject();

        if (IsValid(EffectCDO) && EffectCDO->DurationPolicy == EGameplayEffectDurationType::HasDuration)
        {
            float EffectDuration = 0.0f;

            // 현재 프로젝트는 GE 레벨 1에서 효과를 적용한다.
            const bool bDurationValid = EffectCDO->DurationMagnitude.GetStaticMagnitudeIfPossible(1.0f, EffectDuration);

            // 정적으로 조회할 수 있는 유효한 지속시간만 표시한다.
            if (bDurationValid && FMath::IsFinite(EffectDuration) && EffectDuration > 0.0f)
            {
                CardData.Duration = EffectDuration;
            }
        }
    }

    // 생성이 완료된 카드 정보만 출력한다.
    OutCardData = MoveTemp(CardData);

    return true;
}

bool UGrowthComponent::CanOfferAugment(FName AugmentId,const FAugmentRow& Row) const
{
	// 유효하지 않은 증강 ID는 제외한다.
	if (AugmentId.IsNone())
	{
		return false;
	}

	// 히든 진화 및 대체 보상은 일반 추첨에서 제외한다.
	if (Row.Source != EAugmentSource::Normal)
	{
		return false;
	}

	// 등장 가중치가 유효하지 않거나 0 이하인 증강은 제외한다.
	if (!FMath::IsFinite(Row.Weight) || Row.Weight <= 0.0f)
	{
		return false;
	}

	// 보유 단계는 최대 강화 및 액티브 신규 획득 검사에 공통으로 사용한다.
	const int32 CurrentRank = GetAugmentRank(AugmentId);

	// 최대 강화 단계에 도달한 증강은 다시 제공하지 않는다.
	if (CurrentRank >= Row.MaxRank)
	{
		return false;
	}

	// 액티브 스킬은 신규 획득과 기존 스킬 강화를 구분한다.
	if (Row.Kind == EAugmentKind::Active)
	{
		const bool bOwned = CurrentRank > 0;
		const bool bEquipped = FindActiveSlot(AugmentId) != INDEX_NONE;

		// 보유 상태와 장착 상태가 일치하지 않는 후보는 제외한다.
		if (bOwned != bEquipped)
		{
			return false;
		}

		// 신규 액티브는 빈 슬롯이 있을 때만 제공한다.
		// 이미 장착된 액티브는 슬롯이 가득 차도 강화할 수 있다.
		if (!bOwned && !HasEmptyActiveSlot())
		{
			return false;
		}
	}

	return true;
}

bool UGrowthComponent::CanOfferFallback(FName AugmentId,const FAugmentRow& Row) const
{
	// 유효한 대체 보상 데이터만 허용한다.
	if (AugmentId.IsNone() || Row.Source != EAugmentSource::Fallback || Row.Kind != EAugmentKind::Reward)
	{
		return false;
	}

	// 일회성 보상은 강화 단계 및 GameplayAbility를 사용하지 않는다.
	if (Row.MaxRank != 1 || Row.AbilityClass)
	{
		return false;
	}

	// 보상 지급 방식에 따라 후보 등록 가능 여부를 검사한다.
	switch (Row.RewardType)
	{
	case ERewardType::Effect:
		{
			// GE 기반 보상에는 효과 클래스와 수치 전달 태그가 필요하다.
			if (!Row.EffectClass || !Row.MagnitudeTag.IsValid())
			{
				return false;
			}

			// 실제 GE를 생성하지 않고 기본 지속시간 정책을 확인한다.
			const UGameplayEffect* EffectCDO = Row.EffectClass.GetDefaultObject();

			// 즉시 적용 및 기간제 효과만 대체 보상으로 허용한다.
			return IsValid(EffectCDO) && EffectCDO->DurationPolicy != EGameplayEffectDurationType::Infinite;
		}

	case ERewardType::Currency:
		{
			// 재화 보상에는 GameplayEffect와 수치 전달 태그를 사용하지 않는다.
			if (Row.EffectClass || Row.MagnitudeTag.IsValid())
			{
				return false;
			}

			// 재화 보상은 강화 단계가 없으므로 1단계 지급량을 조회한다.
			float Amount = 0.0f;
			const FRealCurve* EvaluatedCurve = nullptr;

			const bool bEvaluated = Row.Magnitude.EvaluateCurveAtLevel(Amount,EvaluatedCurve,1.0f,
				TEXT("UGrowthComponent::CanOfferFallback"));

			// 지급할 수 없는 재화 보상을 후보에서 제외한다.
			if (!bEvaluated || !FMath::IsFinite(Amount) || Amount <= 0.0f || Amount != FMath::FloorToFloat(Amount) ||
				Amount >= static_cast<float>(MAX_int64))
			{
				return false;
			}

			// 현재 누적 재화에 지급량을 더할 수 있는지 검사한다.
			return RewardCurrency <= MAX_int64 - static_cast<int64>(Amount);
		}

	default:
		return false;
	}
}

bool UGrowthComponent::FillFallbacks(TArray<FName>& InOutOffers,TArray<FName>& Fallbacks)
{
	// 일반 증강만으로 선택지가 구성되었다면
	// 추가적인 난수 소비 없이 기존 결과를 유지한다.
	if (InOutOffers.Num() == OfferCount)
	{
		return true;
	}

	// 현재 부족한 선택지 개수를 계산한다.
	const int32 MissingCount =
		OfferCount - InOutOffers.Num();

	// 유효하지 않은 입력 또는 대체 보상 부족 시
	// 일부 보상만 추가되는 것을 방지한다.
	if (MissingCount < 0 || Fallbacks.Num() < MissingCount)
	{
		return false;
	}

	// 부족한 개수만큼 대체 보상을 비복원 추출한다.
	for (int32 Index = 0; Index < MissingCount; ++Index)
	{
		// 기존 난수 스트림을 재사용하여
		// 동일한 시드에서 추첨 결과를 재현할 수 있도록 한다.
		const int32 SelectedIndex = AugmentRandom.RandRange(0, Fallbacks.Num() - 1);

		// 선택된 대체 보상을 최종 후보 목록에 추가한다.
		InOutOffers.Add(Fallbacks[SelectedIndex]);

		// 선택된 후보를 제거하여 같은 선택창에서의 중복을 방지한다.
		// 후보 순서를 유지할 필요가 없으므로 RemoveAtSwap을 사용한다.
		Fallbacks.RemoveAtSwap(SelectedIndex);
	}

	return InOutOffers.Num() == OfferCount;
}

bool UGrowthComponent::TryRollAugments(TArray<FName>& OutAugments)
{
    // 이전 추첨 결과가 남지 않도록 초기화한다.
    OutAugments.Reset();

    if (!IsValid(AugmentTable))
    {
        UE_LOG(LogTemp, Error,TEXT("[Growth] AugmentTable is not assigned."));

        return false;
    }

    // 이번 추첨에서만 사용하는 후보 데이터.
    // 원본 DataTable의 데이터는 변경하지 않는다.
    struct FCandidate
    {
        FName Id;
        EAugmentGrade Grade;
        float Weight;
    };

    TArray<FCandidate> Candidates;

	// 일반 증강이 부족할 경우에만 사용할 대체 보상 목록.
	// 등급 및 가중치 추첨을 사용하지 않으므로 ID만 보관한다.
	TArray<FName> Fallbacks;

    // 데이터테이블의 행 순서에 따른 난수 결과 차이를 줄인다.
    TArray<FName> RowNames = AugmentTable->GetRowNames();
    RowNames.Sort(FNameLexicalLess());

    Candidates.Reserve(RowNames.Num());

    // 1. 현재 획득 가능한 증강만 후보 목록에 추가한다.
    for (const FName& RowName : RowNames)
    {
        const FAugmentRow* Row = AugmentTable->FindRow<FAugmentRow>(RowName,TEXT("UGrowthComponent::TryRollAugments"));

		// 유효하지 않은 데이터테이블 행은 제외한다.
		if (!Row)
		{
			continue;
		}

		// 대체 보상은 일반 증강의 등급 및 가중치 계산에서 제외한다.
		if (Row->Source == EAugmentSource::Fallback)
		{
			// 지급 방식에 필요한 조건을 만족한 보상만 별도로 수집한다.
			if (CanOfferFallback(RowName, *Row))
			{
				Fallbacks.Add(RowName);
			}

			continue;
		}

		// 기존 일반 증강의 획득 조건을 검사한다.
		// 진화 전용 증강 및 최대 강화 단계에 도달한 증강은 제외된다.
		if (!CanOfferAugment(RowName, *Row))
		{
			continue;
		}

		// 일반 증강의 등급과 가중치를 유지한다.
		Candidates.Add(FCandidate{RowName,Row->Grade,Row->Weight});
    }

	// 일반 증강과 대체 보상을 합쳐도
	// 선택지 3개를 만들 수 없는 경우에만 실패한다.
	const int32 TotalCandidates = Candidates.Num() + Fallbacks.Num();

	if (TotalCandidates < OfferCount)
	{
		UE_LOG(LogTemp, Warning,TEXT("[Growth] Not enough candidates: %d / %d"),TotalCandidates, OfferCount);

		return false;
	}

    TArray<FName> Selected;
    Selected.Reserve(OfferCount);

	// 일반 증강을 우선 추첨한다.
	// 일반 후보가 부족하면 실제 후보 수만큼만 추첨한다.
	const int32 NormalCount = FMath::Min(Candidates.Num(), OfferCount);

	// 2. 기존 등급 및 가중치 기반 일반 증강 추첨.
	for (int32 Slot = 0; Slot < NormalCount; ++Slot)
    {
        // 이전 선택으로 후보가 소진된 등급을 제외하기 위해
        // 매 슬롯마다 유효한 등급 목록을 다시 구성한다.
        TSet<EAugmentGrade> AvailableGrades;

        for (const FCandidate& Candidate : Candidates)
        {
            AvailableGrades.Add(Candidate.Grade);
        }

        // 3. 플레이어 레벨에 따라 증강 등급을 추첨한다.
		// 현재 남은 일반 증강의 등급을 대상으로 추첨한다.
		EAugmentGrade RolledGrade;

		const EGradeRollResult GradeResult = RollGrade(Level, AvailableGrades, RolledGrade);

		// 잘못된 밸런스 데이터는 대체 보상으로 숨기지 않는다.
		// 전체 추첨을 실패 처리하여 데이터 오류를 확인할 수 있도록 한다.
		if (GradeResult == EGradeRollResult::InvalidData)
		{
			return false;
		}

		// 현재 레벨에서 더 이상 추첨 가능한 일반 증강이 없다.
		// 기존에 선택한 후보를 유지하고 남은 슬롯은 대체 보상으로 채운다.
		if (GradeResult == EGradeRollResult::NoWeight)
		{
			break;
		}

        // 4. 당첨된 등급 내부의 가중치 총합을 계산한다.
        float TotalWeight = 0.0f;

        for (const FCandidate& Candidate : Candidates)
        {
            if (Candidate.Grade == RolledGrade)
            {
                TotalWeight += Candidate.Weight;
            }
        }

        if (!FMath::IsFinite(TotalWeight) || TotalWeight <= 0.0f)
        {
            return false;
        }

        // 5. 증강별 가중치를 이용하여 최종 후보를 결정한다.
        const float Roll = AugmentRandom.FRand() * TotalWeight;

        float AccumulatedWeight = 0.0f;
        int32 SelectedIndex = INDEX_NONE;

        for (int32 Index = 0; Index < Candidates.Num(); ++Index)
        {
            const FCandidate& Candidate = Candidates[Index];

            if (Candidate.Grade != RolledGrade)
            {
                continue;
            }

            AccumulatedWeight += Candidate.Weight;

            // 부동소수점 경계값에 대비해 마지막 유효 후보를 보존
            SelectedIndex = Index;

            if (Roll < AccumulatedWeight)
            {
                break;
            }
        }

        if (SelectedIndex == INDEX_NONE)
        {
            return false;
        }

        // 6. 결정된 증강을 결과에 추가
        Selected.Add(Candidates[SelectedIndex].Id);

        // 7. 이미 당첨된 증강을 제거하여 중복 추첨을 방지
        Candidates.RemoveAtSwap(SelectedIndex);
    }

	// 3. 일반 증강으로 채우지 못한 선택지를
	// 대체 보상을 통해 보충한다.
	if (!FillFallbacks(Selected, Fallbacks))
	{
		UE_LOG(LogTemp, Warning,TEXT("[Growth] Failed to fill fallback offers."));

		return false;
	}

    // 모든 슬롯의 추첨에 성공한 경우에만 결과를 전달
    OutAugments = MoveTemp(Selected);

    return true;
}

bool UGrowthComponent::TryGetOffers(TArray<FName>& OutOffers)
{
	// 이전 호출에서 전달된 결과가 남지 않도록 초기화
	OutOffers.Reset();

	// 사용할 수 있는 증강 선택권이 없으면 후보를 제공안함
	if (PendingChoices <= 0)
	{
		return false;
	}

	// 이미 생성된 후보가 있다면 동일한 목록을 반환
	// UI 재호출을 통한 의도하지 않은 재추첨을 방지
	if (CurrentOffers.Num() == OfferCount)
	{
		OutOffers = CurrentOffers;

		return true;
	}

	// 후보가 없는 경우에만 새로운 증강을 추첨
	TArray<FName> NewOffers;

	if (!TryRollAugments(NewOffers))
	{
		return false;
	}

	// 추첨 결과가 정상적인 후보 개수인지 확인
	if (NewOffers.Num() != OfferCount)
	{
		return false;
	}

	// 추첨이 성공한 경우에만 현재 후보 목록을 갱신
	CurrentOffers = MoveTemp(NewOffers);

	// UI에서 사용할 수 있도록 후보 목록을 전달
	OutOffers = CurrentOffers;

	return true;
}

bool UGrowthComponent::CanSelectAugment(FName AugmentId) const
{
	// 사용할 수 있는 선택권이 없는 경우.
	if (PendingChoices <= 0)
	{
		return false;
	}

	// 유효하지 않은 증강 ID는 선택불가
	if (AugmentId.IsNone())
	{
		return false;
	}

	// 정상적인 후보 목록이 생성되었는지 확인
	if (CurrentOffers.Num() != OfferCount)
	{
		return false;
	}

	// 현재 플레이어에게 제시된 증강만 선택가능
	if (!CurrentOffers.Contains(AugmentId))
	{
		return false;
	}

	// 증강 데이터테이블의 유효성 확인
	if (!IsValid(AugmentTable))
	{
		return false;
	}

	const FAugmentRow* Row = AugmentTable->FindRow<FAugmentRow>(AugmentId,TEXT("UGrowthComponent::CanSelectAugment"),false);

	// 데이터테이블에 존재하지 않는 증강은 선택할 수 없다.
	if (!Row)
	{
		return false;
	}

	// 대체 보상은 일반 증강의 최대 강화 단계 제한을 적용하지 않는다.
	// 현재 제시된 후보에 포함되어 있는지는 앞에서 이미 검사한다.
	if (Row->Source == EAugmentSource::Fallback)
	{
		return CanOfferFallback(AugmentId, *Row);
	}

	// 일반 증강은 기존 획득 조건을 다시 확인한다.
	return CanOfferAugment(AugmentId, *Row);
}

bool UGrowthComponent::TryBuildWeaponMods(const TMap<FName, int32>& Ranks, FWeaponMods& OutMods) const
{
	// 기존 캐시를 재사용하면 강화 수치가 중복 누적될 수 있으므로
	// 항상 기본 무기 상태에서 계산을 시작한다.
	FWeaponMods Result;

	// 보유한 증강이 없으면 기본 무기 수치를 반환한다.
	if (Ranks.IsEmpty())
	{
		OutMods = Result;

		return true;
	}

	// 보유 증강의 정의를 조회할 데이터테이블을 검증한다.
	if (!IsValid(AugmentTable) || AugmentTable->GetRowStruct() != FAugmentRow::StaticStruct())
	{
		return false;
	}

	// TMap의 내부 저장 순서에 의존하지 않도록
	// 증강 ID를 정렬하여 계산 순서를 고정한다.
	TArray<FName> AugmentIds;
	Ranks.GenerateKeyArray(AugmentIds);
	AugmentIds.Sort(FNameLexicalLess());

	for (const FName& AugmentId : AugmentIds)
	{
		// 현재 보유한 증강의 강화 단계를 조회한다.
		const int32 Rank = Ranks.FindRef(AugmentId);

		if (AugmentId.IsNone() || Rank < 1)
		{
			return false;
		}

		// 기존 증강 데이터테이블에서 증강 정의를 조회한다.
		const FAugmentRow* Row = AugmentTable->FindRow<FAugmentRow>(
			AugmentId, TEXT("UGrowthComponent::TryBuildWeaponMods"), false);

		if (!Row || Rank > Row->MaxRank)
		{
			return false;
		}

		// 무기 개조가 없는 일반 증강은 계산 대상에서 제외한다.
		if (Row->WeaponMod.IsNull())
		{
			continue;
		}

		// 현재 무기 개조는 패시브 증강에만 허용한다.
		if (Row->Kind != EAugmentKind::Passive)
		{
			return false;
		}

		const FDataTableRowHandle& Handle = Row->WeaponMod;

		// 잘못된 데이터테이블 및 불완전한 행 참조를 차단한다.
		if (!IsValid(Handle.DataTable.Get()) || Handle.RowName.IsNone()
			|| Handle.DataTable->GetRowStruct() != FWeaponModRow::StaticStruct())
		{
			return false;
		}

		// 증강에 연결된 무기 개조 설정을 조회한다.
		const FWeaponModRow* WeaponRow = Handle.DataTable->FindRow<FWeaponModRow>(
			Handle.RowName, TEXT("UGrowthComponent::TryBuildWeaponMods"), false);

		if (!WeaponRow)
		{
			return false;
		}

		// 현재 강화 단계에 해당하는 수치만 계산한다.
		// 이전 강화 단계의 수치는 별도로 누적하지 않는다.
		FWeaponMods EvaluatedMods;

		if (!WeaponRow->Evaluate(Rank, EvaluatedMods))
		{
			return false;
		}

		// 기존에 구현한 무기 개조 결합 규칙을 재사용한다.
		if (!Result.TryCombine(EvaluatedMods))
		{
			return false;
		}
	}

	// 모든 증강의 계산에 성공한 경우에만 결과를 전달한다.
	OutMods = Result;

	return true;
}

bool UGrowthComponent::ApplyPassive(FName AugmentId,const FAugmentRow& Row,int32 NewRank)
{
	// 패시브 증강의 공통 적용 조건을 확인한다.
	if (AugmentId.IsNone() || Row.Kind != EAugmentKind::Passive || NewRank < 1 || NewRank > Row.MaxRank)
	{
		UE_LOG(LogTemp, Warning,TEXT("[Growth] Invalid passive data: %s"),*AugmentId.ToString());

		return false;
	}

	const bool bHasAbility = Row.AbilityClass != nullptr;
	const bool bHasEffect = Row.EffectClass != nullptr;
	const bool bHasWeaponMod = !Row.WeaponMod.IsNull();

	// GA와 GE의 동시 지정 및 적용할 효과가 없는 증강을 차단한다.
	// 무기 개조는 GA 또는 GE와 함께 지정할 수 있다.
	if ((bHasAbility && bHasEffect) || (!bHasAbility && !bHasEffect && !bHasWeaponMod))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Growth] Invalid passive application type: %s"),*AugmentId.ToString());

		return false;
	}

	// 순수 무기 개조 증강은 별도의 GAS 효과를 적용하지 않는다.
	// 무기 개조 사전 계산 및 최종 캐시 갱신은 TrySelectAugment에서 처리한다.
	if (!bHasAbility && !bHasEffect)
	{
		return true;
	}

	// 캐릭터가 기존에 보유한 ASC를 재사용한다.
	UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner());

	if (!IsValid(ASC))
	{
		UE_LOG(LogTemp, Warning,TEXT("[Growth] AbilitySystemComponent not found."));

		return false;
	}

	// 조건부 패시브는 GameplayAbility 지급 및 강화 로직으로 전달한다.
	if (bHasAbility)
	{
		return GrantOrUpgradeAbility(AugmentId, Row, NewRank, ASC);
	}

	// 지속형 패시브는 SetByCaller 태그가 필요하다.
	if (!Row.MagnitudeTag.IsValid())
	{
		UE_LOG(LogTemp, Warning,TEXT("[Growth] Invalid passive magnitude tag: %s"),*AugmentId.ToString());

		return false;
	}

	// 현재 증강 시스템은 지속형 패시브 효과를 관리
	const UGameplayEffect* EffectCDO = Row.EffectClass.GetDefaultObject();

	if (!IsValid(EffectCDO) || EffectCDO->DurationPolicy != EGameplayEffectDurationType::Infinite)
	{
		UE_LOG(LogTemp, Warning,TEXT("[Growth] Passive effect must be infinite: %s"),*AugmentId.ToString());

		return false;
	}

	// CT_AugmentValue에서 다음 강화 단계의 최종 효과량을 조회
	float Magnitude = 0.0f;
	const FRealCurve* EvaluatedCurve = nullptr;

	const bool bEvaluated = Row.Magnitude.EvaluateCurveAtLevel(Magnitude,EvaluatedCurve,static_cast<float>(NewRank),
		TEXT("UGrowthComponent::ApplyPassive"));

	// 커브 조회 실패 및 잘못된 실수 값의 적용을 방지
	if (!bEvaluated || !FMath::IsFinite(Magnitude))
	{
		UE_LOG(LogTemp, Warning,TEXT("[Growth] Invalid magnitude: %s / Rank=%d"),*AugmentId.ToString(),NewRank);

		return false;
	}

	// 이미 획득한 증강이라면 기존 GameplayEffect를 조회한다.
	if (const FActiveGameplayEffectHandle* ExistingHandle = ActiveEffects.Find(AugmentId))
	{
		// ASC에 실제로 효과가 유지되고 있는지 확인한다.
		const FActiveGameplayEffect* ActiveEffect = ASC->GetActiveGameplayEffect(*ExistingHandle);
		if (ActiveEffect)
		{
			// 다른 종류의 효과를 잘못 갱신하지 않도록 확인한다.
			if (ActiveEffect->Spec.Def != EffectCDO)
			{
				UE_LOG(LogTemp, Warning,TEXT("[Growth] Passive effect mismatch: %s"),*AugmentId.ToString());

				return false;
			}

			// 기존 효과의 SetByCaller 수치를 새 강화 단계로 갱신한다.
			// 새로운 GameplayEffect를 추가로 생성하지 않는다.
			const FActiveGameplayEffectHandle Handle = *ExistingHandle;

			ASC->UpdateActiveGameplayEffectSetByCallerMagnitude(Handle,Row.MagnitudeTag,Magnitude);

			// 갱신 이후에도 효과가 유효한지 확인한다.
			const FActiveGameplayEffect* UpdatedEffect = ASC->GetActiveGameplayEffect(Handle);

			if (!UpdatedEffect)
			{
				return false;
			}

			const float UpdatedMagnitude = UpdatedEffect->Spec.GetSetByCallerMagnitude(Row.MagnitudeTag,false);

			if (!FMath::IsNearlyEqual(UpdatedMagnitude, Magnitude))
			{
				return false;
			}

			UE_LOG(LogTemp, Log,TEXT("[Growth] Passive upgraded: %s | Rank=%d | Magnitude=%.2f"),*AugmentId.ToString(),
				NewRank,Magnitude);

			return true;
		}

		// 외부 요인으로 제거된 효과의 오래된 핸들을 정리
		ActiveEffects.Remove(AugmentId);
	}

	// 최초 획득 또는 기존 효과 소실 시 새로운 효과를 생성
	FGameplayEffectContextHandle Context = ASC->MakeEffectContext();

	// 증강 효과의 출처를 성장 컴포넌트로 기록
	Context.AddSourceObject(this);

	// 강화 수치는 외부 커브에서 계산하므로 GE 레벨은 1로 유지
	FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(Row.EffectClass,1.0f,Context);

	if (!Spec.IsValid())
	{
		UE_LOG(LogTemp, Warning,TEXT("[Growth] Failed to create effect spec: %s"),*AugmentId.ToString());

		return false;
	}

	// 데이터테이블에서 조회한 효과량을 GameplayEffect에 전달
	Spec.Data->SetSetByCallerMagnitude(Row.MagnitudeTag,Magnitude);

	// 자신의 AbilitySystemComponent에 효과를 적용
	const FActiveGameplayEffectHandle NewHandle = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());

	// 실제로 지속 효과가 등록되었는지 확인
	if (!NewHandle.IsValid() || !ASC->GetActiveGameplayEffect(NewHandle))
	{
		UE_LOG(LogTemp, Warning,TEXT("[Growth] Failed to apply passive: %s"),*AugmentId.ToString());

		return false;
	}

	// 재획득 시 기존 효과를 식별할 수 있도록 핸들을 보관
	ActiveEffects.Add(AugmentId, NewHandle);

	UE_LOG(LogTemp, Log,TEXT("[Growth] Passive applied: %s | Rank=%d | Magnitude=%.2f"),*AugmentId.ToString(),
		NewRank,Magnitude);

	return true;
}

bool UGrowthComponent::ApplyActive(FName AugmentId, const FAugmentRow& Row, int32 NewRank)
{
	// 액티브 증강의 기본 적용 조건을 확인한다.
	if (AugmentId.IsNone() || Row.Kind != EAugmentKind::Active || NewRank < 1 || NewRank > Row.MaxRank)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Growth] Invalid active augment: %s | Rank=%d"), *AugmentId.ToString(), NewRank);

		return false;
	}

	// 액티브 증강은 GameplayAbility를 통해 실행한다.
	// 잘못된 데이터가 런타임에 전달되는 경우도 차단한다.
	if (!Row.AbilityClass || Row.EffectClass || Row.MagnitudeTag.IsValid() || !Row.WeaponMod.IsNull())
	{
		UE_LOG(LogTemp, Warning, TEXT("[Growth] Invalid active augment data: %s"), *AugmentId.ToString());

		return false;
	}

	// 기존 플레이어가 소유한 AbilitySystemComponent를 재사용한다.
	UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner());

	if (!IsValid(ASC))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Growth] Active ability ASC not found: %s"), *AugmentId.ToString());

		return false;
	}

	// 현재 보유 단계와 실제 장착 슬롯을 조회한다.
	const int32 CurrentRank = GetAugmentRank(AugmentId);
	const int32 ExistingSlot = FindActiveSlot(AugmentId);

	const bool bOwned = CurrentRank > 0;
	const bool bEquipped = ExistingSlot != INDEX_NONE;

	// 보유 정보와 슬롯 상태가 불일치하면 적용을 중단한다.
	// 잘못된 상태에서 중복 지급하거나 다른 슬롯을 덮어쓰는 것을 방지한다.
	if (bOwned != bEquipped)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Growth] Active slot mismatch: %s | Rank=%d | Slot=%d"),
			*AugmentId.ToString(), CurrentRank, ExistingSlot);

		return false;
	}

	// 일반 증강 획득은 한 번에 한 단계씩만 증가한다.
	if (CurrentRank < 0 || CurrentRank >= Row.MaxRank || NewRank != CurrentRank + 1)
	{
		UE_LOG(LogTemp, Warning, TEXT("[Growth] Invalid active rank: %s | Current=%d | New=%d"),
			*AugmentId.ToString(), CurrentRank, NewRank);

		return false;
	}

	// 이미 장착된 액티브는 기존 슬롯을 유지한다.
	// 신규 슬롯을 추첨하지 않으므로 난수 상태도 변경되지 않는다.
	if (bOwned)
	{
		// 기존 AbilitySpec 강화 및 오래된 핸들 복구 로직을 재사용한다.
		if (!GrantOrUpgradeAbility(AugmentId, Row, NewRank, ASC))
		{
			return false;
		}

		UE_LOG(LogTemp, Log, TEXT("[Growth] Active upgraded: %s | Slot=%d | Rank=%d"),
			*AugmentId.ToString(), ExistingSlot, NewRank);

		return true;
	}

	// 신규 액티브는 보유 단계와 지급 핸들이 모두 없어야 한다.
	// 슬롯에 없는 기존 Ability를 신규 획득으로 잘못 처리하지 않는다.
	if (GrantedAbilities.Contains(AugmentId))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Growth] Unexpected active ability handle: %s"), *AugmentId.ToString());

		return false;
	}

	// 원본 난수 상태를 유지한 채 슬롯 배정 후보를 결정한다.
	// Ability 지급에 실패하면 임시 난수 상태는 폐기된다.
	FRandomStream NextSlotRandom = SlotRandom;

	const int32 NewSlot = PickEmptyActiveSlot(NextSlotRandom);

	// 슬롯이 모두 사용 중이거나 잘못된 인덱스가 반환되면 지급하지 않는다.
	if (!ActiveSlots.IsValidIndex(NewSlot))
	{
		UE_LOG(LogTemp, Warning, TEXT("[Growth] No empty active slot: %s"), *AugmentId.ToString());

		return false;
	}

	// 실제 Ability 지급이 성공하기 전에는
	// 슬롯과 원본 난수 상태를 변경하지 않는다.
	if (!GrantOrUpgradeAbility(AugmentId, Row, NewRank, ASC))
	{
		return false;
	}

	// Ability 지급 성공 이후에만 슬롯 및 난수 상태를 확정한다.
	ActiveSlots[NewSlot] = AugmentId;
	SlotRandom = NextSlotRandom;

	UE_LOG(LogTemp, Log, TEXT("[Growth] Active equipped: %s | Slot=%d | Rank=%d"),
		*AugmentId.ToString(), NewSlot, NewRank);

	return true;
}

bool UGrowthComponent::GrantOrUpgradeAbility(FName AugmentId, const FAugmentRow& Row, int32 NewRank, UAbilitySystemComponent* ASC)
{
    // GameplayAbility 지급 및 강화는 권한을 가진 ASC에서 처리한다.
    if (!IsValid(ASC) || !ASC->IsOwnerActorAuthoritative())
    {
        UE_LOG(LogTemp, Warning, TEXT("[Growth] Augment ability requires authority: %s"), *AugmentId.ToString());

        return false;
    }

    // 추상 Ability 및 GE 전용 수치 태그가 지정된 데이터를 차단한다.
    if (!Row.AbilityClass || Row.AbilityClass->HasAnyClassFlags(CLASS_Abstract) || Row.MagnitudeTag.IsValid())
    {
        UE_LOG(LogTemp, Warning, TEXT("[Growth] Invalid augment ability data: %s"), *AugmentId.ToString());

        return false;
    }

    // 동일 증강으로 지급한 기존 Ability가 있는지 확인한다.
    if (const FGameplayAbilitySpecHandle* ExistingHandle = GrantedAbilities.Find(AugmentId))
    {
        // ASC에 실제로 등록된 Ability 정보를 조회한다.
        FGameplayAbilitySpec* ExistingSpec = ASC->FindAbilitySpecFromHandle(*ExistingHandle);

        if (ExistingSpec)
        {
            // 다른 Ability나 성장 시스템 외부에서 지급한
            // Ability를 잘못 강화하지 않도록 확인한다.
            if (!IsValid(ExistingSpec->Ability) || ExistingSpec->Ability->GetClass() != Row.AbilityClass.Get() ||
                ExistingSpec->SourceObject.Get() != this || ExistingSpec->PendingRemove || ExistingSpec->RemoveAfterActivation)
            {
                UE_LOG(LogTemp, Warning, TEXT("[Growth] Augment ability mismatch: %s"), *AugmentId.ToString());

                return false;
            }

            // 중복 지급 없이 기존 Ability의 강화 단계만 갱신한다.
            ExistingSpec->Level = NewRank;

            // 변경된 AbilitySpec을 GAS의 복제 대상에 반영한다.
            ASC->MarkAbilitySpecDirty(*ExistingSpec);

            UE_LOG(LogTemp, Log, TEXT("[Growth] Augment ability upgraded: %s | Rank=%d"), *AugmentId.ToString(), NewRank);

            return true;
        }

        // 외부 요인으로 제거된 Ability의 오래된 핸들을 정리한다.
        GrantedAbilities.Remove(AugmentId);
    }

    // 기본 지급 Ability 또는 다른 증강이 같은 클래스를 사용 중이면
    // 중복 지급하거나 외부 Ability를 임의로 강화하지 않는다.
    if (ASC->FindAbilitySpecFromClass(Row.AbilityClass))
    {
        UE_LOG(LogTemp, Warning, TEXT("[Growth] Augment ability already granted: %s"), *AugmentId.ToString());

        return false;
    }

    // 성장 컴포넌트를 Ability 지급 출처로 기록한다.
    // 액티브 스킬은 슬롯에 연결된 Ability 핸들로 실행하므로
    // 별도의 GAS 입력 ID를 할당하지 않는다.
    const FGameplayAbilitySpec NewSpec(Row.AbilityClass,NewRank,INDEX_NONE,this);

    // 캐릭터가 보유한 기존 ASC에 Ability를 지급한다.
    const FGameplayAbilitySpecHandle NewHandle = ASC->GiveAbility(NewSpec);

    // 지급 실패 시 강화 단계 및 선택권이 변경되지 않도록 한다.
    if (!NewHandle.IsValid())
    {
        UE_LOG(LogTemp, Warning, TEXT("[Growth] Failed to grant augment ability: %s"), *AugmentId.ToString());

        return false;
    }

    // 동일 증강 재획득 시 기존 Ability를 강화할 수 있도록 핸들을 저장한다.
    GrantedAbilities.Add(AugmentId, NewHandle);

    UE_LOG(LogTemp, Log, TEXT("[Growth] Augment ability granted: %s | Rank=%d"), *AugmentId.ToString(), NewRank);

    return true;
}

bool UGrowthComponent::ApplyReward(FName AugmentId, const FAugmentRow& Row)
{
	// 지급 가능한 대체 보상인지 검사한다.
	if (!CanOfferFallback(AugmentId, Row))
	{
		return false;
	}

    // 대체 보상은 강화 단계가 없으므로 항상 1단계 수치를 조회한다.
    float Magnitude = 0.0f;
    const FRealCurve* EvaluatedCurve = nullptr;

    const bool bEvaluated = Row.Magnitude.EvaluateCurveAtLevel(Magnitude,EvaluatedCurve,1.0f,
        TEXT("UGrowthComponent::ApplyReward"));

    // 커브 조회 실패 및 잘못된 보상 수치 적용을 방지한다.
    if (!bEvaluated || !FMath::IsFinite(Magnitude) || Magnitude <= 0.0f)
    {
        UE_LOG(LogTemp, Warning,TEXT("[Growth] Invalid reward magnitude: %s"),*AugmentId.ToString());

        return false;
    }

	// 재화 보상은 이번 게임의 정산 예정 재화에 직접 누적한다.
	if (Row.RewardType == ERewardType::Currency)
	{
		return ApplyCurrencyReward(AugmentId, Magnitude);
	}

	// 현재 지원하지 않는 지급 방식은 처리하지 않는다.
	if (Row.RewardType != ERewardType::Effect)
	{
		return false;
	}

	// GameplayEffect 기반 보상에 필요한 기존 ASC를 조회한다.
	UAbilitySystemComponent* ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(GetOwner());

	if (!IsValid(ASC))
	{
		UE_LOG(LogTemp, Warning,TEXT("[Growth] AbilitySystemComponent not found."));

		return false;
	}

    // 현재 대체 보상은 단일 Modifier를 사용하는 GE로 구성한다.
    const UGameplayEffect* EffectCDO = Row.EffectClass.GetDefaultObject();

    if (!IsValid(EffectCDO) || EffectCDO->Modifiers.Num() != 1)
    {
        return false;
    }

    const FGameplayModifierInfo& Modifier = EffectCDO->Modifiers[0];

    // 데이터테이블과 GE에 지정된 SetByCaller 태그가 일치해야 한다.
    if (Modifier.ModifierMagnitude.GetMagnitudeCalculationType() != EGameplayEffectMagnitudeCalculation::SetByCaller ||
        Modifier.ModifierMagnitude.GetSetByCallerFloat().DataTag != Row.MagnitudeTag)
    {
        UE_LOG(LogTemp, Warning,TEXT("[Growth] Reward magnitude tag mismatch: %s"),*AugmentId.ToString());

        return false;
    }

    // 긴급 수복은 최대 체력에 비례하여 최종 회복량을 계산한다.
    if (Row.MagnitudeTag == AugmentTags::HealAmount)
    {
        // 잘못된 GE 설정으로 다른 속성이 변경되는 것을 방지한다.
        if (EffectCDO->DurationPolicy != EGameplayEffectDurationType::Instant || Modifier.Attribute != UBaseAttributeSet::GetHealthAttribute()
            || Modifier.ModifierOp != EGameplayModOp::AddBase || Magnitude > 1.0f)
        {
            return false;
        }

        const float MaxHealth = ASC->GetNumericAttribute(UBaseAttributeSet::GetMaxHealthAttribute());

        if (!FMath::IsFinite(MaxHealth) || MaxHealth <= 0.0f)
        {
            return false;
        }

        // 예: 최대 체력 200 × 회복 비율 0.3 = 즉시 회복 60
        Magnitude *= MaxHealth;
    }
    // 전투 자극제는 커브에 입력된 공격속도 배율을 그대로 전달한다.
    else if (Row.MagnitudeTag == AugmentTags::AttackSpeedMultiplier)
    {
        if (EffectCDO->DurationPolicy != EGameplayEffectDurationType::HasDuration || Modifier.Attribute != UBaseAttributeSet::GetAttackSpeedAttribute()
            || Modifier.ModifierOp != EGameplayModOp::MultiplyCompound || Magnitude <= 1.0f)
        {
            return false;
        }
    }
    else
    {
        // 아직 지급 방식을 구현하지 않은 보상은 적용하지 않는다.
        UE_LOG(LogTemp, Warning,TEXT("[Growth] Unsupported reward tag: %s"),*Row.MagnitudeTag.ToString());

        return false;
    }

    // 보상의 출처를 성장 컴포넌트로 기록한다.
    FGameplayEffectContextHandle Context = ASC->MakeEffectContext();
    Context.AddSourceObject(this);

    // 보상 수치는 외부 커브에서 계산하므로 GE 레벨은 1로 유지한다.
    FGameplayEffectSpecHandle Spec = ASC->MakeOutgoingSpec(Row.EffectClass, 1.0f, Context);

    if (!Spec.IsValid())
    {
        UE_LOG(LogTemp, Warning,TEXT("[Growth] Failed to create reward spec: %s"),*AugmentId.ToString());

        return false;
    }

    // 계산된 최종 보상 수치를 GameplayEffect에 전달한다.
    Spec.Data->SetSetByCallerMagnitude(Row.MagnitudeTag, Magnitude);

    // 자신의 AbilitySystemComponent에 보상을 적용한다.
    const FActiveGameplayEffectHandle Handle = ASC->ApplyGameplayEffectSpecToSelf(*Spec.Data.Get());

    // Instant GE는 적용이 성공해도 유효한 ActiveHandle이 남지 않는다.
    if (!Handle.WasSuccessfullyApplied())
    {
        UE_LOG(LogTemp, Warning,TEXT("[Growth] Failed to apply reward: %s"),*AugmentId.ToString());

        return false;
    }

    UE_LOG(LogTemp, Log,TEXT("[Growth] Reward applied: %s | Magnitude=%.2f"),*AugmentId.ToString(), Magnitude);

    return true;
}

bool UGrowthComponent::ApplyCurrencyReward(FName AugmentId, float Magnitude)
{
	// 재화 지급량은 유한한 양의 정수만 허용한다.
	// CSV 또는 CurveTable의 잘못된 데이터에 의한 지급을 방지한다.
	if (!FMath::IsFinite(Magnitude) || Magnitude <= 0.0f || Magnitude != FMath::FloorToFloat(Magnitude))
	{
		UE_LOG(LogTemp, Warning,TEXT("[Growth] Invalid currency amount: %s | Amount=%.2f"),*AugmentId.ToString(), Magnitude);

		return false;
	}

	// float에서 int64로 변환할 수 있는 범위인지 검사한다.
	if (Magnitude >= static_cast<float>(MAX_int64))
	{
		UE_LOG(LogTemp, Warning,TEXT("[Growth] Currency amount exceeds int64 range: %s"),*AugmentId.ToString());

		return false;
	}

	// 지급량 검증이 완료된 이후 정수형으로 변환한다.
	const int64 Amount = static_cast<int64>(Magnitude);

	// 반복 획득으로 누적 재화가 정수 표현 범위를 초과하는 것을 방지한다.
	if (RewardCurrency > MAX_int64 - Amount)
	{
		UE_LOG(LogTemp, Warning,TEXT("[Growth] Currency overflow prevented: %s"),*AugmentId.ToString());

		return false;
	}

	// 이번 게임에서 획득한 대체 보상 재화에 누적한다.
	// 영구 재화 반영은 결과 정산 시스템에서 담당한다.
	RewardCurrency += Amount;

	UE_LOG(LogTemp, Log,TEXT("[Growth] Currency reward applied: %s | Amount=%lld | Total=%lld"),*AugmentId.ToString(),
		static_cast<long long>(Amount),static_cast<long long>(RewardCurrency));

	return true;
}

bool UGrowthComponent::TrySelectAugment(FName AugmentId)
{
	// 효과 적용 중 발생하는 콜백에 의한 중복 선택을 방지
	if (bSelectingAugment)
	{
		return false;
	}

	// 증강 획득 및 능력치 변경은 권한을 가진 소유자만 처리
	if (!IsValid(GetOwner()) || !GetOwner()->HasAuthority())
	{
		return false;
	}

	// 선택권, 후보 포함 여부 및 최대 강화 단계를 확인
	if (!CanSelectAugment(AugmentId))
	{
		return false;
	}

	// 선택한 증강의 데이터테이블 정보를 조회
	const FAugmentRow* Row = AugmentTable->FindRow<FAugmentRow>(AugmentId,TEXT("UGrowthComponent::TrySelectAugment"),false);

	if (!Row)
	{
		return false;
	}

	// 함수가 종료되면 이전 값으로 자동 복구, 중간에 return false가 실행되어도 안전
	TGuardValue<bool> SelectionGuard(bSelectingAugment, true);

	// 대체 보상은 강화 단계를 보유하지 않는다.
	const bool bReward = Row->Kind == EAugmentKind::Reward;

	// 일반 증강만 기존 보유 단계에서 한 단계 증가시킨다.
	const int32 NewRank = bReward ? 0 : GetAugmentRank(AugmentId) + 1;

	// 무기 개조가 포함된 패시브를 선택했을 때만 재계산한다.
	const bool bUpdatesWeaponMods = Row->Kind == EAugmentKind::Passive && !Row->WeaponMod.IsNull();

	// 실제 선택이 확정되기 전까지 계산 결과를 임시 보관한다.
	FWeaponMods NextWeaponMods;

	if (bUpdatesWeaponMods)
	{
		// 기존 보유 상태를 변경하지 않고
		// 증강 획득 또는 강화 이후의 상태를 미리 구성한다.
		TMap<FName, int32> NextRanks = AugmentRanks;

		// 이미 보유한 증강은 기존 단계를 새로운 단계로 교체한다.
		NextRanks.Add(AugmentId, NewRank);

		// GAS 효과를 적용하기 전에 무기 개조 계산 가능 여부를 확인한다.
		// 계산 실패 시 기존 보유 상태와 선택권을 유지한다.
		if (!TryBuildWeaponMods(NextRanks, NextWeaponMods))
		{
			UE_LOG(LogTemp, Warning, TEXT("[Growth] Failed to build weapon mods: %s | Rank=%d"),*AugmentId.ToString(), NewRank);

			return false;
		}
	}

	bool bApplied = false;

	// 증강 종류에 따라 효과 적용 방식을 구분
	switch (Row->Kind)
	{
	case EAugmentKind::Passive:
		bApplied = ApplyPassive(AugmentId, *Row, NewRank);
		break;

	case EAugmentKind::Reward:
		// 일회성 또는 기간제 대체 보상을 지급한다.
		bApplied = ApplyReward(AugmentId, *Row);
		break;

	case EAugmentKind::Active:
		// 액티브 스킬 신규 지급 또는 기존 슬롯의 강화 처리
		bApplied = ApplyActive(AugmentId, *Row, NewRank);
		break;

	default:
		return false;
	}

	// 효과 적용 실패 시 선택권과 기존 후보를 유지
	if (!bApplied)
	{
		return false;
	}

	// 대체 보상은 반복 획득할 수 있도록 보유 목록에 저장하지 않는다.
	if (!bReward)
	{
		AugmentRanks.Add(AugmentId, NewRank);
	}

	// 무기 개조 계산 및 기존 패시브 적용에 모두 성공한 경우에만
	// 실제 공격에서 사용할 최종 캐시를 갱신한다.
	if (bUpdatesWeaponMods)
	{
		CachedWeaponMods = NextWeaponMods;
	}

	// 선택이 완료된 후보 목록을 제거
	CurrentOffers.Reset();

	// 증강 선택권을 정확히 1회 차감
	--PendingChoices;

	// 증강 보유 상태와 선택권 처리가 모두 완료된 후
	// 무기 개조 변경 사실을 전투 시스템에 전달한다.
	if (bUpdatesWeaponMods)
	{
		OnWeaponModsChanged.Broadcast();
	}

	UE_LOG(LogTemp, Log,TEXT("[Growth] Augment selected: %s | Rank=%d | Pending=%d"),*AugmentId.ToString(),
		NewRank,PendingChoices);

	// 선택권 변경 사실을 UI 및 외부 시스템에 전달
	OnChoicesChanged.Broadcast(PendingChoices);

	return true;
}