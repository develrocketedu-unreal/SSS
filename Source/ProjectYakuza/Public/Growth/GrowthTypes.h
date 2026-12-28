// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "GrowthTypes.generated.h"

class AEnemyCharacter;

/**
 *
 */
USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FLevelData : public FTableRowBase
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Growth", meta = (ClampMin = "1"))
	int32 RequiredXP = 0;

#if WITH_EDITOR
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif
};

/**
 * 몬스터 종류별 경험치 오브 지급량을 정의한다.
 *
 * 몬스터 클래스 정보를 이용해 처치 보상을 구분하며,
 * 웨이브 및 전투 스탯과 독립적으로 경험치 밸런스를 관리한다.
 */
USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FXPDropData : public FTableRowBase
{
	GENERATED_BODY()

public:
	// 경험치 드롭 대상 몬스터 클래스
	// 데이터 조회를 위해 모든 몬스터 BP가 로드되는 것을 방지한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly,Category = "Growth|XPDrop")
	TSoftClassPtr<AEnemyCharacter> EnemyClass;

	// 해당 몬스터가 사망했을 때 생성할 오브의 경험치 지급량
	UPROPERTY(EditAnywhere, BlueprintReadOnly,Category = "Growth|XPDrop",meta = (ClampMin = "1"))
	int32 XPAmount = 0;

#if WITH_EDITOR

	// 데이터테이블에 등록된 경험치 드롭 설정의 유효성을 검사한다.
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;

#endif
};