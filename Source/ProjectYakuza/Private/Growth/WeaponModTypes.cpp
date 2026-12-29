#include "Growth/WeaponModTypes.h"
#include "Curves/RealCurve.h"

#if WITH_EDITOR

#include "Misc/DataValidation.h"

#endif

namespace
{
	/**
	 * 무기 개조 필드별 수치 검증 규칙.
	 * 에디터 데이터 검증과 런타임 수치 계산에서 공통으로 사용한다.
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
	 * 고정값 또는 CurveTable에서 지정된 강화 단계의 수치를 계산한다.
	 * 필드별 허용 범위 검사는 호출하는 쪽에서 수행한다.
	 */
	bool EvaluateWeaponField(const FScalableFloat& Field, int32 Rank, float& OutValue)
	{
		// 강화 단계와 기본값의 유효성을 확인한다.
		if (Rank < 1 || !FMath::IsFinite(Field.Value))
		{
			return false;
		}

		// 고정값과 불완전한 커브 참조를 구분한다.
		const bool bHasCurveSource = Field.Curve.CurveTable != nullptr || Field.RegistryType.IsValid();

		const bool bHasRowName = !Field.Curve.RowName.IsNone();

		if (bHasCurveSource != bHasRowName)
		{
			return false;
		}

		float Value = 0.0f;
		const FRealCurve* EvaluatedCurve = nullptr;

		// FScalableFloat의 기존 강화 단계별 계산을 재사용한다.
		if (!Field.EvaluateCurveAtLevel(Value, EvaluatedCurve, static_cast<float>(Rank),
			TEXT("FWeaponModRow::Evaluate"), false))
		{
			return false;
		}

		OutValue = Value;

		return true;
	}

#if WITH_EDITOR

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

		// 런타임과 동일한 계산 함수를 사용하여
		// 최초 강화 단계의 무기 개조 수치를 계산한다.
		float Value = 0.0f;

		if (!EvaluateWeaponField(Field, 1, Value))
		{
			Context.AddError(FText::FromString(FString::Printf(TEXT("%s: 1단계 수치를 계산할 수 없습니다."), FieldName)));

			return false;
		}

		// 계산된 실제 수치가 필드별 허용 범위를 만족하는지 검증한다.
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
#endif // WITH_EDITOR
}

#if WITH_EDITOR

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

bool FWeaponModRow::Evaluate(int32 Rank, FWeaponMods& OutMods) const
{
	// 무기 개조 강화 단계는 1부터 시작한다.
	if (Rank < 1)
	{
		return false;
	}

	// 일부 필드의 계산이 실패하더라도 기존 출력 데이터가
	// 변경되지 않도록 임시 결과에 저장한다.
	FWeaponMods Result;

	// 강화 단계별 수치 계산과 필드별 유효성 검사를 수행한다.
	const auto EvaluateValue = [Rank](const FScalableFloat& Field, EWeaponValueRule Rule, float& OutValue)
	{
		return EvaluateWeaponField(Field, Rank, OutValue) && IsValidWeaponValue(OutValue, Rule);
	};

	// 추가 탄환 수와 관통 횟수는 정수 변환 전에
	// 소수점 및 int32 허용 범위를 검증한다.
	float ExtraProjectileValue = 0.0f;
	float PierceValue = 0.0f;

	if (!EvaluateValue(ExtraProjectiles, EWeaponValueRule::NonNegativeInteger, ExtraProjectileValue)
		|| !EvaluateValue(PierceCount, EWeaponValueRule::NonNegativeInteger, PierceValue))
	{
		return false;
	}

	Result.ExtraProjectiles = static_cast<int32>(ExtraProjectileValue);
	Result.PierceCount = static_cast<int32>(PierceValue);

	// 전체 탄환 확산각을 계산한다.
	if (!EvaluateValue(SpreadAngle, EWeaponValueRule::SpreadAngle, Result.SpreadAngle))
	{
		return false;
	}

	// 투사체 피해량, 이동 속도, 사거리 및 충돌 반경 배율을 계산한다.
	if (!EvaluateValue(DamageMultiplier, EWeaponValueRule::PositiveMultiplier, Result.DamageMultiplier)
		|| !EvaluateValue(SpeedMultiplier, EWeaponValueRule::PositiveMultiplier, Result.SpeedMultiplier)
		|| !EvaluateValue(RangeMultiplier, EWeaponValueRule::PositiveMultiplier, Result.RangeMultiplier)
		|| !EvaluateValue(RadiusMultiplier, EWeaponValueRule::PositiveMultiplier, Result.RadiusMultiplier))
	{
		return false;
	}

	// 모든 필드의 계산 및 검증에 성공한 경우에만 결과를 반영한다.
	OutMods = Result;

	return true;
}