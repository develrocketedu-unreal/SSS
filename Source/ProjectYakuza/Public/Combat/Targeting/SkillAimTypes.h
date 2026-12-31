#pragma once

#include "CoreMinimal.h"
#include "ScalableFloat.h"
#include "SkillAimTypes.generated.h"

/**
 * 액티브 스킬의 조준 범위 형태.
 *
 * 실제 피해 적용 방식은 개별 GameplayAbility에서 결정한다.
 * 동일한 부채꼴이라도 다중 투사체 또는 범위 공격으로 사용할 수 있다.
 */
UENUM(BlueprintType)
enum class ESkillAimShape : uint8
{
	// 조준 범위 표시가 필요하지 않은 스킬
	None UMETA(DisplayName = "None"),

	// 시전자 기준 부채꼴
	Cone UMETA(DisplayName = "Cone"),

	// 일정한 폭을 가진 직선 범위
	Line UMETA(DisplayName = "Line"),

	// 중심점을 기준으로 하는 원형 범위
	Circle UMETA(DisplayName = "Circle"),

	// 내부 반경과 외부 반경을 가진 도넛형 범위
	Ring UMETA(DisplayName = "Ring")
};

/**
 * 스킬 범위의 중심을 결정하는 기준.
 *
 * 범위 형태와 중심 위치를 분리하여
 * 동일한 모양을 여러 스킬에서 재사용한다.
 */
UENUM(BlueprintType)
enum class ESkillAimOrigin : uint8
{
	// 시전자의 현재 위치를 기준으로 한다.
	Caster UMETA(DisplayName = "Caster"),

	// 마우스로 지정한 위치를 기준으로 한다.
	Cursor UMETA(DisplayName = "Cursor")
};

/**
 * 액티브 스킬의 조준 설정 데이터.
 *
 * 기존 프로젝트의 FScalableFloat를 사용하여
 * 강화 단계별 범위 수치를 CurveTable에서 관리한다.
 */
USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FSkillAimConfig
{
	GENERATED_BODY()

	// 스킬 범위 형태
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim")
	ESkillAimShape Shape = ESkillAimShape::None;

	// 스킬 범위 중심점의 기준
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim")
	ESkillAimOrigin Origin = ESkillAimOrigin::Caster;

	// 최대 조준 사거리 또는 방향형 스킬의 길이(cm)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim")
	FScalableFloat Range = FScalableFloat(0.0f);

	// 원형 및 도넛형 범위의 외부 반경(cm)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim")
	FScalableFloat Radius = FScalableFloat(0.0f);

	// 도넛형 범위에서 피해가 적용되지 않는 내부 반경(cm)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim")
	FScalableFloat InnerRadius = FScalableFloat(0.0f);

	// 부채꼴의 전체 확산각(도)
	// 예: 60도인 경우 중심 방향 기준 좌우 30도
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim")
	FScalableFloat Angle = FScalableFloat(0.0f);

	// 직선형 스킬의 전체 폭(cm)
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim")
	FScalableFloat Width = FScalableFloat(0.0f);

	// 커서가 최대 사거리를 벗어난 경우
	// 최대 사거리 위치로 보정할지 여부
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Aim")
	bool bClampToRange = true;
};

/**
 * 현재 강화 단계의 조준 설정을 평가한 결과.
 *
 * 조준 시작 시 한 번 계산하고 조준이 유지되는 동안 재사용한다.
 * 매 프레임 CurveTable을 반복 조회하지 않도록 한다.
 */
USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FSkillAimValues
{
	GENERATED_BODY()

	// 평가된 범위 형태
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	ESkillAimShape Shape = ESkillAimShape::None;

	// 평가된 범위 중심 기준
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	ESkillAimOrigin Origin = ESkillAimOrigin::Caster;

	// 최종 사거리(cm)
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	float Range = 0.0f;

	// 최종 외부 반경(cm)
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	float Radius = 0.0f;

	// 최종 내부 반경(cm)
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	float InnerRadius = 0.0f;

	// 최종 전체 확산각(도)
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	float Angle = 0.0f;

	// 최종 직선 폭(cm)
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	float Width = 0.0f;

	// 최대 사거리 보정 여부
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	bool bClampToRange = true;
};

/**
 * 현재 커서 위치와 스킬 범위 설정을 바탕으로 계산한 조준 결과.
 *
 * 범위 표시와 실제 스킬 발동이 동일한 공간 정보를 사용하도록 한다.
 */
USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FSkillAimResult
{
	GENERATED_BODY()

	// 조준 계산에 사용된 시전자 기준 위치
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	FVector CasterLocation = FVector::ZeroVector;

	// 실제 범위 표시의 기준 위치
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	FVector Origin = FVector::ZeroVector;

	// 정규화된 수평 조준 방향
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	FVector Direction = FVector::ZeroVector;

	// 최종 목표 위치 또는 방향형 스킬의 사거리 끝점
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	FVector TargetLocation = FVector::ZeroVector;

	// 시전자에서 최종 목표 위치까지의 수평 거리
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	float Distance = 0.0f;

	// 최대 사거리 제한에 의해 위치가 보정되었는지 여부
	UPROPERTY(BlueprintReadOnly, Category = "Aim")
	bool bClamped = false;
};