#pragma once

#include "CoreMinimal.h"
#include "Growth/AugmentTypes.h"
#include "AugmentCardData.generated.h"

class UTexture2D;

/**
 * 증강 카드에 표시할 효과 수치의 표현 방식.
 *
 * 실제 GameplayEffect에 전달하는 원본 수치는 유지하고,
 * UI에서는 해당 형식에 맞춰 단위와 표시 값을 변환한다.
 */
UENUM(BlueprintType)
enum class EAugmentValueFormat : uint8
{
	// 별도의 수치 표시가 필요하지 않은 효과.
	None UMETA(DisplayName = "없음"),

	// 고정 수치 증가. 예: 최대 체력 +20
	Flat UMETA(DisplayName = "고정 수치"),

	// 배율 증가. 예: 1.2 → +20%
	Multiplier UMETA(DisplayName = "배율"),

	// 비율 표시. 예: 0.3 → 30%
	Percent UMETA(DisplayName = "비율"),

	// 초당 적용되는 수치. 예: 초당 체력 +2
	PerSecond UMETA(DisplayName = "초당 수치"),

	// 게임 종료 시 정산할 재화. 예: +100
	Currency UMETA(DisplayName = "재화")
};

/**
 * 증강 선택 카드에 전달하는 표시 전용 데이터.
 *
 * 데이터테이블의 정적 정보와 플레이어의 현재 성장 상태를
 * 조합하여 생성한다.
 *
 * 카드 위젯은 이 데이터를 이용해 화면을 구성하며,
 * 직접 후보를 추첨하거나 GameplayEffect를 적용하지 않는다.
 */
USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FAugmentCardData
{
    GENERATED_BODY()

    // 증강 선택 요청에 사용할 데이터테이블 RowName.
    UPROPERTY(BlueprintReadOnly, Category = "Augment|Card")
    FName Id = NAME_None;

    // 카드에 표시할 증강 이름.
    UPROPERTY(BlueprintReadOnly, Category = "Augment|Card")
    FText DisplayName;

    // 공격속도 증가, 최대 체력 증가 등의 효과 분류.
    UPROPERTY(BlueprintReadOnly, Category = "Augment|Card")
    FText EffectLabel;

    // 플레이어에게 제공할 증강 효과 설명.
    UPROPERTY(BlueprintReadOnly, Category = "Augment|Card")
    FText Description;

    // 증강 아이콘. 에셋 로딩은 UI에서 처리한다.
    UPROPERTY(BlueprintReadOnly, Category = "Augment|Card")
    TSoftObjectPtr<UTexture2D> Icon;

    // 패시브, 액티브, 대체 보상을 구분한다.
    UPROPERTY(BlueprintReadOnly, Category = "Augment|Card")
    EAugmentKind Kind = EAugmentKind::Passive;

    // 카드 테두리 및 등장 연출에 사용할 증강 등급.
    UPROPERTY(BlueprintReadOnly, Category = "Augment|Card")
    EAugmentGrade Grade = EAugmentGrade::Bronze;

    // 즉시 효과 및 재화 보상 등의 지급 방식을 구분한다.
    UPROPERTY(BlueprintReadOnly, Category = "Augment|Card")
    ERewardType RewardType = ERewardType::None;

    // 현재 보유한 강화 단계. 미보유 및 대체 보상은 0이다.
    UPROPERTY(BlueprintReadOnly, Category = "Augment|Rank")
    int32 CurrentRank = 0;

    // 선택 성공 후 도달할 강화 단계. 대체 보상은 0이다.
    UPROPERTY(BlueprintReadOnly, Category = "Augment|Rank")
    int32 NextRank = 0;

    // 최대 강화 단계. 강화 단계가 없는 대체 보상은 0이다.
    UPROPERTY(BlueprintReadOnly, Category = "Augment|Rank")
    int32 MaxRank = 0;

    // 현재 강화 단계에 해당하는 원본 효과 수치.
    UPROPERTY(BlueprintReadOnly, Category = "Augment|Value")
    float CurrentValue = 0.0f;

    // 다음 강화 단계 또는 대체 보상에 해당하는 원본 효과 수치.
    UPROPERTY(BlueprintReadOnly, Category = "Augment|Value")
    float NextValue = 0.0f;

    // 원본 효과 수치를 화면에 표시하는 방식.
    UPROPERTY(BlueprintReadOnly, Category = "Augment|Value")
    EAugmentValueFormat ValueFormat = EAugmentValueFormat::None;

    // 기간제 효과 지속시간(초). 즉시 효과 및 영구 패시브는 0이다.
    UPROPERTY(BlueprintReadOnly, Category = "Augment|Value")
    float Duration = 0.0f;
};
