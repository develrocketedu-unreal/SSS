// Fill out your copyright notice in the Description page of Project Settings.


#include "Growth/AugmentTypes.h"

#if WITH_EDITOR

#include "Misc/DataValidation.h"
#include "Abilities/GameplayAbility.h"
#include "GameplayEffect.h"
#include "Growth/WeaponModTypes.h"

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
	// 대체 보상 분류 검증.

	// 현재 기획에서는 대체 후보를 일회성 보상으로만 사용한다.
	// Fallback으로 등록된 일반 증강이 추첨되는 것을 방지한다.
	if (Source == EAugmentSource::Fallback && Kind != EAugmentKind::Reward)
	{
		Context.AddError(FText::FromString(TEXT("Source: 대체 후보는 Reward 타입이어야 합니다.")));

		bIsValid = false;
	}

	// 일회성 보상이 일반 추첨이나 히든 진화에 포함되는 것을 방지한다.
	if (Kind == EAugmentKind::Reward && Source != EAugmentSource::Fallback)
	{
		Context.AddError(FText::FromString(TEXT("Kind: 일회성 보상은 Fallback으로 설정해야 합니다.")));

		bIsValid = false;
	}

	// 일반 증강에 보상 지급 방식이 잘못 지정된 경우를 검사한다.
	if (Kind != EAugmentKind::Reward && RewardType != ERewardType::None)
	{
		Context.AddError(FText::FromString(TEXT("RewardType: 일반 증강의 지급 방식은 None이어야 합니다.")));

		bIsValid = false;
	}

	// 테이블 또는 행 이름 중 하나라도 지정된 경우
	// 무기 개조 데이터를 사용하도록 설정한 것으로 판단한다.
	// 불완전한 참조도 검증 대상에 포함한다.
	const bool bHasWeaponMod = !WeaponMod.IsNull();

	// 무기 개조 데이터는 현재 패시브 증강에서만 사용한다.
	if (bHasWeaponMod)
	{
		if (Kind != EAugmentKind::Passive)
		{
			Context.AddError(FText::FromString(TEXT("WeaponMod: 무기 개조 데이터는 패시브 증강에만 지정할 수 있습니다.")));

			bIsValid = false;
		}
		else if (!IsValid(WeaponMod.DataTable.Get()))
		{
			// 행 이름만 지정하고 데이터테이블을 누락한 경우를 차단한다.
			Context.AddError(FText::FromString(TEXT("WeaponMod: 무기 개조 데이터테이블이 지정되지 않았습니다.")));

			bIsValid = false;
		}
		else if (WeaponMod.RowName.IsNone())
		{
			// 데이터테이블만 지정하고 행 이름을 누락한 경우를 차단한다.
			Context.AddError(FText::FromString(TEXT("WeaponMod: 무기 개조 행 이름이 지정되지 않았습니다.")));

			bIsValid = false;
		}
		else if (WeaponMod.DataTable->GetRowStruct() != FWeaponModRow::StaticStruct())
		{
			// 다른 종류의 데이터테이블을 잘못 참조하는 것을 방지한다.
			Context.AddError(FText::FromString(TEXT("WeaponMod: FWeaponModRow 타입의 데이터테이블이 필요합니다.")));

			bIsValid = false;
		}
		else
		{
			// 실제 데이터테이블에 해당 무기 개조 행이 존재하는지 확인한다.
			const FWeaponModRow* WeaponRow = WeaponMod.DataTable->FindRow<FWeaponModRow>(WeaponMod.RowName,
				TEXT("FAugmentRow::IsDataValid"),false);

			if (!WeaponRow)
			{
				Context.AddError(FText::FromString(FString::Printf
					(TEXT("WeaponMod: 무기 개조 행 '%s'을 찾을 수 없습니다."),*WeaponMod.RowName.ToString())));

				bIsValid = false;
			}
			else if (WeaponRow->IsDataValid(Context) == EDataValidationResult::Invalid)
			{
				// 기존 무기 개조 검증 함수를 재사용한다.
				// 오류 내용은 WeaponRow의 검증 함수에서 Context에 기록한다.
				bIsValid = false;
			}
		}
	}

	// 액티브 증강의 GameplayAbility 설정을 검증한다.
	// 일반 추첨과 히든 진화로 획득하는 액티브에 동일한 규칙을 적용한다.
	if (Kind == EAugmentKind::Active)
	{
		// 액티브 스킬은 플레이어의 ASC에 지급할 Ability가 필요하다.
		if (!AbilityClass)
		{
			Context.AddError(FText::FromString(TEXT("AbilityClass: 액티브 증강에는 GameplayAbility가 필요합니다.")));

			bIsValid = false;
		}
		// 추상 클래스는 실제 스킬로 지급할 수 없으므로 차단한다.
		else if (AbilityClass->HasAnyClassFlags(CLASS_Abstract))
		{
			Context.AddError(FText::FromString(TEXT("AbilityClass: 액티브 증강에 추상 GameplayAbility를 지정할 수 없습니다.")));

			bIsValid = false;
		}

		// 액티브 스킬의 피해, 상태 이상, 쿨다운은 GA 내부에서 처리한다.
		// 증강 획득 시 별도의 GE가 함께 적용되는 모호한 설정을 차단한다.
		if (EffectClass)
		{
			Context.AddError(FText::FromString(TEXT("Active: 액티브 증강에는 EffectClass를 직접 지정할 수 없습니다.")));

			bIsValid = false;
		}
	}

	// 패시브 증강의 적용 방식과 GAS 설정을 검증한다.
	if (Kind == EAugmentKind::Passive)
	{
		const bool bHasAbility = AbilityClass != nullptr;
		const bool bHasEffect = EffectClass != nullptr;

		// 패시브 증강에는 GA, GE 또는 무기 개조 데이터 중
		// 최소 하나의 적용 방식이 필요하다.
		if (!bHasAbility && !bHasEffect && !bHasWeaponMod)
		{
			Context.AddError(FText::FromString(TEXT("Passive: GameplayAbility, GameplayEffect 또는 무기 개조 데이터가 필요합니다.")));

			bIsValid = false;
		}
		else if (bHasAbility && bHasEffect)
		{
			// 동일한 증강이 GA와 GE로 중복 적용되는 것을 방지한다.
			Context.AddError(FText::FromString(TEXT("Passive: AbilityClass와 EffectClass를 동시에 지정할 수 없습니다.")));

			bIsValid = false;
		}
		else if (bHasAbility)
		{
			// 조건부 패시브는 실제로 지급 가능한 Ability를 사용해야 한다.
			if (AbilityClass->HasAnyClassFlags(CLASS_Abstract))
			{
				Context.AddError(FText::FromString(TEXT("AbilityClass: 추상 GameplayAbility는 지정할 수 없습니다.")));

				bIsValid = false;
			}
		}
		else if (bHasEffect)
		{
			// GameplayEffect가 지정된 패시브만 GE 설정을 검증한다.
			// 순수 무기 개조 패시브는 이 검증을 수행하지 않는다.
			const UGameplayEffect* EffectCDO = EffectClass.GetDefaultObject();

			if (!IsValid(EffectCDO))
			{
				Context.AddError(FText::FromString(TEXT("EffectClass: GameplayEffect 기본 객체를 조회할 수 없습니다.")));

				bIsValid = false;
			}
			else if (EffectCDO->DurationPolicy != EGameplayEffectDurationType::Infinite)
			{
				// 성장 시스템이 직접 관리하는 패시브 효과는
				// 강화 단계 갱신을 위해 지속형 효과여야 한다.
				Context.AddError(FText::FromString(TEXT("EffectClass: 지속형 패시브는 Infinite GameplayEffect여야 합니다.")));

				bIsValid = false;
			}

			// 지속형 패시브는 강화 단계별 수치를
			// SetByCaller 방식으로 GameplayEffect에 전달한다.
			if (!MagnitudeTag.IsValid())
			{
				Context.AddError(FText::FromString(TEXT("MagnitudeTag: 지속형 패시브에는 SetByCaller 태그가 필요합니다.")));

				bIsValid = false;
			}
			else if (IsValid(EffectCDO))
			{
				// 데이터테이블에 지정된 태그를 사용하는
				// SetByCaller Modifier가 실제 GE에 존재하는지 확인한다.
				const bool bHasMatchingModifier = EffectCDO->Modifiers.ContainsByPredicate([this](const FGameplayModifierInfo& Modifier)
						{
							const FGameplayEffectModifierMagnitude& ModifierMagnitude = Modifier.ModifierMagnitude;

							// SetByCaller 방식이 아닌 Modifier는 검사 대상에서 제외한다.
							if (ModifierMagnitude.GetMagnitudeCalculationType() != EGameplayEffectMagnitudeCalculation::SetByCaller)
							{
								return false;
							}

							// GameplayEffect와 증강 데이터의 태그가 일치해야 한다.
							return ModifierMagnitude.GetSetByCallerFloat().DataTag == MagnitudeTag;
						});

				if (!bHasMatchingModifier)
				{
					Context.AddError(FText::FromString(TEXT("MagnitudeTag: GameplayEffect의 SetByCaller 태그와 일치하지 않습니다.")));

					bIsValid = false;
				}
			}
		}
	}

	//SetByCaller 태그 지정시 해당 수치를 전달받을 GameplayEffect 필요
	if (MagnitudeTag.IsValid() && !EffectClass)
	{
		Context.AddError(FText::FromString(TEXT("MagnitudeTag: 수치를 전달할 GameplayEffect가 없습니다.")));

		bIsValid = false;
	}

	// 일회성 보상의 지급 설정 검증.
	if (Kind == EAugmentKind::Reward)
	{
		// 일회성 보상은 강화 단계를 누적하지 않는다.
		// 기존 데이터 구조와의 호환을 위해 MaxRank를 1로 고정한다.
		if (MaxRank != 1)
		{
			Context.AddError(FText::FromString(TEXT("MaxRank: 일회성 보상의 최대 단계는 1이어야 합니다.")));

			bIsValid = false;
		}

		// 일회성 보상은 플레이어에게 GameplayAbility를 부여하지 않는다.
		if (AbilityClass)
		{
			Context.AddError(FText::FromString(TEXT("AbilityClass: 일회성 보상에는 Ability를 지정할 수 없습니다.")));

			bIsValid = false;
		}

		// 지급 방식에 따라 필요한 데이터가 다르므로 개별적으로 검사한다.
		switch (RewardType)
		{
		case ERewardType::Effect:
			{
				// GAS 기반 보상에는 GameplayEffect가 필요하다.
				if (!EffectClass)
				{
					Context.AddError(FText::FromString(TEXT("EffectClass: 효과 보상에는 GameplayEffect가 필요합니다.")));

					bIsValid = false;
				}
				else
				{
					// GE 인스턴스를 생성하지 않고 클래스 기본 설정을 조회한다.
					const UGameplayEffect* EffectCDO = EffectClass.GetDefaultObject();

					// 일회성 보상에는 즉시 적용 또는 기간제 효과만 허용한다.
					if (!IsValid(EffectCDO) || EffectCDO->DurationPolicy == EGameplayEffectDurationType::Infinite)
					{
						Context.AddError(FText::FromString(TEXT("EffectClass: 보상에는 Instant 또는 Duration 효과가 필요합니다.")));

						bIsValid = false;
					}
				}

				// 데이터테이블의 수치를 GE에 전달할 태그가 필요하다.
				if (!MagnitudeTag.IsValid())
				{
					Context.AddError(FText::FromString(TEXT("MagnitudeTag: 효과 보상에는 SetByCaller 태그가 필요합니다.")));

					bIsValid = false;
				}

				break;
			}

		case ERewardType::Currency:
			{
				// 재화 보상은 게임 결과 정산 시스템에서 처리한다.
				// GameplayEffect를 통한 능력치 변경과 혼용하지 않는다.
				if (EffectClass || MagnitudeTag.IsValid())
				{
					Context.AddError(FText::FromString(TEXT("Currency: 재화 보상에는 GE와 MagnitudeTag를 지정할 수 없습니다.")));

					bIsValid = false;
				}

				break;
			}

		default:
			{
				// 지급 방식이 지정되지 않은 보상을 차단한다.
				Context.AddError(FText::FromString(TEXT("RewardType: 보상 지급 방식을 지정해야 합니다.")));

				bIsValid = false;

				break;
			}
		}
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

	// 일회성 보상의 실제 지급 수치를 검증한다.
	if (Kind == EAugmentKind::Reward)
	{
		float RewardValue = 0.0f;
		const FRealCurve* EvaluatedCurve = nullptr;

		// 보상은 강화 단계가 없으므로 항상 1단계 기준으로 평가한다.
		// 고정값과 CurveTable 기반 설정을 모두 지원한다.
		const bool bEvaluated = Magnitude.EvaluateCurveAtLevel(RewardValue, EvaluatedCurve, 1.0f,
		                                                       TEXT("FAugmentRow::IsDataValid"),
		                                                       false);

		// 수치 조회 실패, NaN, 무한대 및 0 이하 보상을 차단한다.
		if (!bEvaluated || !FMath::IsFinite(RewardValue) || RewardValue <= 0.0f)
		{
			Context.AddError(FText::FromString(TEXT("Magnitude: 보상 수치는 유효한 양수여야 합니다.")));

			bIsValid = false;
		}
		else if (RewardType == ERewardType::Currency)
		{
			// 재화는 정수 단위로 지급하므로 소수점 입력을 허용하지 않는다.
			if (RewardValue != FMath::FloorToFloat(RewardValue))
			{
				Context.AddError(FText::FromString(TEXT("Magnitude: 재화 지급량은 정수여야 합니다.")));

				bIsValid = false;
			}
			// 재화 지급량이 int64의 표현 범위를 초과하는 것을 방지한다.
			// float 변환 과정에서 MAX_int64가 2^63으로 반올림되므로
			// 해당 경계값 이상을 차단한다.
			if (RewardValue >= static_cast<float>(MAX_int64))
			{
				Context.AddError(FText::FromString(TEXT("Magnitude: 재화 지급량이 허용 범위를 초과했습니다.")));

				bIsValid = false;
			}
		}
	}

	//모든 검증 결과 종합 후 반환
	return bIsValid ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
}
#endif
