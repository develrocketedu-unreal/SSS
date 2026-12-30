// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GameplayTagContainer.h"
#include "ScalableFloat.h"
#include "AugmentTypes.generated.h"

class UGameplayAbility;
class UGameplayEffect;
class UTexture2D;

/**
 * 증강의 사용 방식.
 *
 * Passive : 획득 후 지속적으로 적용되는 효과.
 * Active  : QWER 슬롯에 장착하여 직접 사용하는 스킬.
 * Reward  : 선택 즉시 지급되며 강화 단계가 없는 보상.
 */
UENUM(BlueprintType)
enum class EAugmentKind : uint8
{
	// 획득 후 지속적으로 적용되는 패시브 증강.
	Passive UMETA(DisplayName = "패시브"),

	// QWER 슬롯에 장착하여 사용하는 액티브 스킬.
	Active UMETA(DisplayName = "액티브"),

	// 반복 획득이 가능한 즉시 보상 또는 일시적인 효과.
	Reward UMETA(DisplayName = "보상")
};

/**
 * 증강의 희소성 등급.
 * 레벨별 등장 가중치와 카드 공개 연출에 사용한다.
 * 증강의 강화 단계(Rank)와는 독립적으로 관리한다.
 */
UENUM(BlueprintType)
enum class EAugmentGrade : uint8
{
	Bronze   UMETA(DisplayName = "브론즈"),
	Silver   UMETA(DisplayName = "실버"),
	Gold     UMETA(DisplayName = "골드"),
	Platinum UMETA(DisplayName = "플래티넘")
};

/**
 * 증강의 최초 획득 경로.
 * 이미 보유한 증강의 추가 강화 여부는
 * 플레이어의 현재 보유 상태를 기준으로 별도 판정한다.
 */
UENUM(BlueprintType)
enum class EAugmentSource : uint8
{
	// 레벨업 시 일반 추첨으로 획득한다.
	Normal UMETA(DisplayName = "일반 추첨"),

	// 특정 증강 조합을 통해 최초 획득한다.
	Evolution UMETA(DisplayName = "진화 전용"),

	// 일반 후보가 부족할 때 선택지를 보충한다.
	Fallback UMETA(DisplayName = "예비 후보")
};

/**
 * 일회성 보상의 지급 방식.
 *
 * GAS를 통해 적용하는 게임플레이 효과와
 * 게임 진행 시스템에서 처리하는 재화 지급을 구분한다.
 */
UENUM(BlueprintType)
enum class ERewardType : uint8
{
	// 일반 패시브 및 액티브 증강은 사용하지 않는다.
	None UMETA(DisplayName = "없음"),

	// 즉시 회복 또는 일정 시간 유지되는 GameplayEffect.
	Effect UMETA(DisplayName = "게임플레이 효과"),

	// 게임 종료 시 정산할 재화 획득.
	Currency UMETA(DisplayName = "재화")
};

/**
 * 증강 하나의 정적 정의 데이터.
 *
 * DataTable의 RowName을 증강의 고유 ID로 사용한다.
 * 현재 강화 단계, 보유 여부 등 플레이 중 변경되는 상태는
 * 데이터테이블과 분리하여 관리한다.
 */
USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FAugmentRow : public FTableRowBase
{
    GENERATED_BODY()

public:
    //표시 정보
    // 플레이어에게 표시되는 증강 고유 이름.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Display")
    FText DisplayName;

    // 증강의 기능을 직관적으로 설명하는 이름.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Display")
    FText EffectLabel;

    // 증강 효과 설명.
    // 강화 단계에 따른 실제 수치는 UI에서 별도로 표시한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Display")
    FText Description;

    // 증강 선택 카드에 표시할 아이콘.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Display")
    TSoftObjectPtr<UTexture2D> Icon;


    //증강 분류
    // 액티브 또는 패시브 구분.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment")
    EAugmentKind Kind = EAugmentKind::Passive;

    // 증강의 희소성 등급.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment")
    EAugmentGrade Grade = EAugmentGrade::Bronze;

    // 증강의 최초 획득 경로.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment")
    EAugmentSource Source = EAugmentSource::Normal;

	// 일회성 보상의 지급 방식.
	// 일반 패시브 및 액티브 증강에서는 None을 사용한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment",meta = (EditCondition = "Kind == EAugmentKind::Reward",EditConditionHides))
	ERewardType RewardType = ERewardType::None;

    // 동일 등급 내에서 사용하는 상대적 등장 가중치.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment", meta = (ClampMin = "0.0"))
    float Weight = 100.0f;

    // 동일 증강을 반복 획득하여 도달할 수 있는 최대 단계.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Augment", meta = (ClampMin = "1"))
    int32 MaxRank = 1;


    //증강 태그
    // 증강의 속성, 공격 방식 및 특성을 분류하는 태그.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tags")
    FGameplayTagContainer Tags;

    // 증강 후보에 포함되기 위해 모두 보유해야 하는 태그.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tags")
    FGameplayTagContainer RequiredTags;

    // 하나라도 보유하고 있으면 후보에서 제외하는 태그.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Tags")
    FGameplayTagContainer BlockedTags;


    //GAS 연동
    // 액티브 스킬 또는 조건부 패시브에 사용할 능력 클래스.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "GAS")
    TSubclassOf<UGameplayAbility> AbilityClass;

    // 능력치 변경 등에 사용할 GameplayEffect 클래스.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "GAS")
    TSubclassOf<UGameplayEffect> EffectClass;

    // GameplayEffect에 효과 수치를 전달하는 SetByCaller 태그.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "GAS")
    FGameplayTag MagnitudeTag;

    // 강화 단계에 따라 달라지는 효과 수치.
    // 고정값 또는 CurveTable 기반 수치를 지원한다.
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "GAS")
    FScalableFloat Magnitude;

	// 패시브 증강에 적용할 무기 개조 데이터.
	// 순수 무기 개조 또는 기존 GAS 효과와의 복합 적용에 사용한다.
	// 지정하지 않은 경우 기존 증강의 적용 방식을 유지한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Weapon", meta = (RowType = "/Script/ProjectYakuza.WeaponModRow"))
	FDataTableRowHandle WeaponMod;

#if WITH_EDITOR
	/**
	 * 에디터에서 증강 데이터의 유효성을 검사한다.
	 * 잘못된 설정을 실제 게임 실행 전에 발견하기 위한 검증 함수.
	 */
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};