#include "Growth/WeaponModTypes.h"

#if WITH_EDITOR

#include "Misc/DataValidation.h"
#include "Curves/RealCurve.h"

namespace
{
	/**
	 * 무기 개조 필드별 수치 검증 규칙.
	 * 에디터의 데이터 유효성 검사에서만 사용한다.
	 */
	enum class EWeaponValueRule : uint8
	{
		// 추가 탄환 수 및 관통 횟수
		NonNegativeInteger,

		// 피해량, 탄속, 사거리 및 충돌 반경 배율
		PositiveMultiplier,

		// 전체 탄환 확산각
		SpreadAngle
	};

	/**
	 * 무기 개조 수치가 필드별 허용 조건을 만족하는지 확인한다.
	 *
	 * @param Value 검증할 최종 계산 수치
	 * @param Rule 해당 필드의 검증 규칙
	 */
	bool IsValidWeaponValue(float Value, EWeaponValueRule Rule)
	{
		// NaN 및 무한대가 실제 공격 계산에 전달되는 것을 방지한다.
		if (!FMath::IsFinite(Value))
		{
			return false;
		}

		switch (Rule)
		{
		case EWeaponValueRule::NonNegativeInteger:
			// 탄환 수와 관통 횟수는 int32로 변환 가능한
			// 0 이상의 정수만 허용한다.
			return Value >= 0.0f && static_cast<double>(Value) <= static_cast<double>(MAX_int32) && Value == FMath::FloorToFloat(Value);

		case EWeaponValueRule::PositiveMultiplier:
			// 배율이 0 이하가 되면 정상적인 투사체 생성 및
			// 공격 수치 계산이 불가능하므로 차단한다.
			return Value > 0.0f;

		case EWeaponValueRule::SpreadAngle:
			// 직선 사격부터 전방위 사격까지 허용한다.
			return Value >= 0.0f && Value <= 360.0f;

		default:
			// 정의되지 않은 검증 규칙은 허용하지 않는다.
			return false;
		}
	}

	/**
	 * 무기 개조 필드의 기본값과 CurveTable 참조를 검증하고,
	 * 최초 강화 단계의 실제 계산 결과를 확인한다.
	 *
	 * @param Context 에디터 데이터 유효성 검사 결과
	 * @param FieldName 오류가 발생한 필드 이름
	 * @param Field 검증할 무기 개조 수치
	 * @param Rule 필드별 허용 조건
	 */
	bool ValidateWeaponField(FDataValidationContext& Context, const TCHAR* FieldName, const FScalableFloat& Field, EWeaponValueRule Rule)
	{
		// 기본 배율 또는 고정 수치에 비정상적인 값이 있는지 확인한다.
		if (!FMath::IsFinite(Field.Value))
		{
			Context.AddError(FText::FromString(FString::Printf(TEXT("%s: 기본 수치는 유한한 값이어야 합니다."), FieldName)));

			return false;
		}

		// CurveTable과 DataRegistry가 모두 지정되지 않았는데
		// 행 이름만 남아 있는 잘못된 참조를 차단한다.
		if (!Field.Curve.CurveTable && !Field.RegistryType.IsValid() && !Field.Curve.RowName.IsNone())
		{
			Context.AddError(FText::FromString(FString::Printf(TEXT("%s: CurveTable 없이 행 이름만 지정되어 있습니다."), FieldName)));

			return false;
		}

		// 엔진의 기본 검증 기능을 재사용하여
		// CurveTable 행 누락 및 잘못된 참조를 검사한다.
		const EDataValidationResult CurveResult = Field.IsDataValid(Context, FieldName);

		if (CurveResult == EDataValidationResult::Invalid)
		{
			return false;
		}

		float Value = 0.0f;
		const FRealCurve* EvaluatedCurve = nullptr;

		// 고정값과 CurveTable 기반 수치를 동일한 방식으로 계산한다.
		// 최초 강화 단계는 1단계로 설정한다.
		const bool bEvaluated = Field.EvaluateCurveAtLevel(Value, EvaluatedCurve,1.0f, FieldName, false);

		if (!bEvaluated)
		{
			Context.AddError(FText::FromString(FString::Printf(TEXT("%s: 1단계 수치를 계산할 수 없습니다."), FieldName)));

			return false;
		}

		// 커브 계산이 완료된 실제 적용 수치를 검증한다.
		if (!IsValidWeaponValue(Value, Rule))
		{
			const TCHAR* RuleDescription = TEXT("");

			switch (Rule)
			{
			case EWeaponValueRule::NonNegativeInteger:
				RuleDescription = TEXT("0 이상의 int32 범위 정수");
				break;

			case EWeaponValueRule::PositiveMultiplier:
				RuleDescription = TEXT("0보다 큰 유한한 수");
				break;

			case EWeaponValueRule::SpreadAngle:
				RuleDescription = TEXT("0도 이상 360도 이하의 유한한 수");
				break;

			default:
				RuleDescription = TEXT("유효한 수치");
				break;
			}

			Context.AddError(FText::FromString(FString::Printf(TEXT("%s: %s여야 합니다. 현재 값 = %g"), FieldName, RuleDescription, Value)));

			return false;
		}

		return true;
	}
}

EDataValidationResult FWeaponModRow::IsDataValid(FDataValidationContext& Context) const
{
	// 하나의 필드에서 오류가 발생하더라도 나머지 필드를 검사하여
	// 잘못된 설정을 한 번에 확인할 수 있도록 한다.
	bool bIsValid = true;

	// 추가 탄환 수는 0 이상의 정수만 허용한다.
	bIsValid &= ValidateWeaponField(Context, TEXT("ExtraProjectiles"), ExtraProjectiles, EWeaponValueRule::NonNegativeInteger);

	// 전체 탄환 확산각을 검증한다.
	bIsValid &= ValidateWeaponField(Context, TEXT("SpreadAngle"), SpreadAngle, EWeaponValueRule::SpreadAngle);

	// 기본 투사체 피해량 배율을 검증한다.
	bIsValid &= ValidateWeaponField(Context, TEXT("DamageMultiplier"), DamageMultiplier, EWeaponValueRule::PositiveMultiplier);

	// 탄환 이동 속도 배율을 검증한다.
	bIsValid &= ValidateWeaponField(Context, TEXT("SpeedMultiplier"), SpeedMultiplier, EWeaponValueRule::PositiveMultiplier);

	// 최대 이동 거리 배율을 검증한다.
	bIsValid &= ValidateWeaponField(Context, TEXT("RangeMultiplier"), RangeMultiplier, EWeaponValueRule::PositiveMultiplier);

	// 충돌 반경 배율을 검증한다.
	bIsValid &= ValidateWeaponField(Context, TEXT("RadiusMultiplier"), RadiusMultiplier, EWeaponValueRule::PositiveMultiplier);

	// 관통 횟수는 0 이상의 정수만 허용한다.
	bIsValid &= ValidateWeaponField(Context, TEXT("PierceCount"), PierceCount, EWeaponValueRule::NonNegativeInteger);

	return bIsValid ? EDataValidationResult::Valid : EDataValidationResult::Invalid;
}

#endif // WITH_EDITOR