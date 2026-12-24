// Fill out your copyright notice in the Description page of Project Settings.


#include "Growth/AugmentTypes.h"

#if WITH_EDITOR

#include "Misc/DataValidation.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayEffect.h"

EDataValidationResult FAugmentRow::IsDataValid(FDataValidationContext& Context) const
{
	//모든 오류를 한번에 확인 할수 있게
	bool bIsValid = true;

	//표시정보 검증
	//증강 선택 카드 이름 표시 확인
	if (DisplayName.IsEmptyOrWhitespace())
	{
		Context.AddError(FText::FromString(TEXT("DisplayName: 증강 이름이 비어 있습니다.")));

		bIsValid = false;
	}

	//플레이어가 증강 기능 식별
	if (EffectLabel.IsEmptyOrWhitespace())
	{
		Context.AddError(FText::FromString(TEXT("EffectLabel: 증강 기능명이 비어 있습니다.")));

		bIsValid = false;
	}

	//증강 선택 전에 효과 확인
	if (Description.IsEmptyOrWhitespace())
	{
		Context.AddError(FText::FromString(TEXT("Description: 증강 설명이 비어 있습니다.")));

		bIsValid = false;
	}

	//아이콘 경고
	if (Icon.IsNull())
	{
		Context.AddWarning(FText::FromString(TEXT("Icon: 증강 아이콘이 지정되지 않았습니다.")));
	}

	//증강 분류 및 수치 검증
	//음수, Nan, 무한대 가중치에 의한 확률 계산 오염 방지
	//0은 추첨에서 제외할 목적으로 사용
	if (!FMath::IsFinite(Weight) || Weight < 0.0f)
	{
		Context.AddError(FText::FromString(TEXT("Weight: 등장 가중치는 유한한 0 이상의 값이어야 합니다.")));

		bIsValid = false;
	}

	//최소 획득 단계는 1부터 시작
	if (MaxRank < 1)
	{
		Context.AddError(FText::FromString(TEXT("MaxRank: 최대 강화 단계는 1 이상이어야 합니다.")));

		bIsValid = false;
	}

	//등장 조건 검증
	//필수 태그와 차단 태그의 조건 충돌시 해당 증강은 정상 등장 불가
	if (RequiredTags.HasAny(BlockedTags))
	{
		Context.AddError(FText::FromString(TEXT("Tags: 필수 태그와 차단 태그의 조건이 충돌합니다.")));

		bIsValid = false;
	}

	//GAS 연동 검증
	//액티브 증강은 GameAbility 필요
	if (Kind == EAugmentKind::Active && !AbilityClass)
	{
		Context.AddError(FText::FromString(TEXT("AbilityClass: 액티브 증강에는 GameplayAbility가 필요합니다.")));

		bIsValid = false;
	}

	//패시브 증강은 GE, GA 필요
	if (Kind == EAugmentKind::Passive && !AbilityClass && !EffectClass)
	{
		Context.AddError(FText::FromString(TEXT("Passive: GameplayAbility 또는 GameplayEffect가 필요합니다.")));

		bIsValid = false;
	}

	//SetByCaller 태그 지정시 해당 수치를 전달받을 GameplayEffect 필요
	if (MagnitudeTag.IsValid() && !EffectClass)
	{
		Context.AddError(FText::FromString(TEXT("MagnitudeTag: 수치를 전달할 GameplayEffect가 없습니다.")));

		bIsValid = false;
	}

	//효과 수치 검증
	//Nan 및 무한대 수치가 적용되는것 방지.
	if (!FMath::IsFinite(Magnitude.Value))
	{
		Context.AddError(FText::FromString(TEXT("Magnitude: 기본 수치는 유한한 값이어야합니다.")));

		bIsValid = false;
	}

	//FScalableFloat에서 제공하는 엔진 기본 검증 기능 사용, CurveTable의 행 누락 및 잘못된 참조 검사
	if (Magnitude.IsDataValid(Context,TEXT("FAugmentRow.Magnitude")) == EDataValidationResult::Invalid)
	{
		bIsValid = false;
	}

	//모든 검증 결과 종합 후 반환
	return bIsValid ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
}
#endif
