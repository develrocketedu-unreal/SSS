#include "Growth/WeaponModTypes.h"
#include "Combat/Projectile/ProjectileTypes.h"
#include "Curves/RealCurve.h"

#if WITH_EDITOR

#include "Misc/DataValidation.h"

#endif

namespace
{
	/**
	 * 음수가 아닌 두 횟수를 안전하게 합산한다.
	 *
	 * 추가 탄환 수와 관통 횟수 계산에 공통으로 사용한다.
	 * 계산에 실패하면 기존 출력값을 유지한다.
	 */
	bool CombineCount(int32 Current, int32 Incoming, int32& OutValue)
	{
		// 탄환 수와 관통 횟수는 음수가 될 수 없다.
		if (Current < 0 || Incoming < 0)
		{
			return false;
		}

		// int32 덧셈 과정에서 발생할 수 있는 오버플로를 방지한다.
		const int64 Combined = static_cast<int64>(Current) + static_cast<int64>(Incoming);

		// 최종 결과가 int32의 표현 범위를 초과하면 실패한다.
		if (Combined > static_cast<int64>(MAX_int32))
		{
			return false;
		}

		// 모든 검증을 통과한 경우에만 결과를 반영한다.
		OutValue = static_cast<int32>(Combined);

		return true;
	}

	// 단일 공격에서 생성 가능한 최대 투사체 수.
	// 비정상적인 데이터로 인한 과도한 메모리 할당과
	// 대량 투사체 생성을 방지한다.
	constexpr int32 MaxProjectilesPerShot = 64;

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

	// 추가 탄환 피해 배율은 유한한 양수만 허용한다.
	// 1보다 작은 값은 피해 감소, 1보다 큰 값은 피해 증가를 의미한다.
	bIsValid &= ValidateWeaponField(Context,TEXT("ExtraDamageMultiplier"),ExtraDamageMultiplier,EWeaponValueRule::PositiveMultiplier);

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

	// 전체 피해량, 추가 탄환 피해량, 이동 속도,
	// 사거리 및 충돌 반경 배율을 강화 단계에 맞게 계산한다.
	if (!EvaluateValue(DamageMultiplier, EWeaponValueRule::PositiveMultiplier, Result.DamageMultiplier)
		|| !EvaluateValue(ExtraDamageMultiplier, EWeaponValueRule::PositiveMultiplier, Result.ExtraDamageMultiplier)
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

bool FWeaponMods::TryCombine(const FWeaponMods& Other)
{
	// 모든 수치의 결합이 성공하기 전까지
	// 기존 무기 개조 결과를 변경하지 않는다.
	FWeaponMods Result;

	// 추가 탄환 수와 관통 횟수를 각각 합산한다.
	if (!CombineCount(ExtraProjectiles, Other.ExtraProjectiles, Result.ExtraProjectiles)
		|| !CombineCount(PierceCount, Other.PierceCount, Result.PierceCount))
	{
		return false;
	}

	// 기존 확산각 검증 규칙을 재사용하여
	// 각 입력값이 정상적인 범위인지 확인한다.
	if (!IsValidWeaponValue(SpreadAngle, EWeaponValueRule::SpreadAngle)
		|| !IsValidWeaponValue(Other.SpreadAngle, EWeaponValueRule::SpreadAngle))
	{
		return false;
	}

	// 여러 증강의 확산각을 합산하되
	// 전방위 발사 범위인 360도를 초과하지 않도록 제한한다.
	Result.SpreadAngle = FMath::Min(SpreadAngle + Other.SpreadAngle, 360.0f);

	// 피해량, 탄속, 사거리 및 충돌 반경의 배율 결합을 공통 처리한다.
	// 기존 무기 개조 수치 검증 규칙을 재사용한다.
	const auto CombineMultiplier = [](float Current, float Incoming, float& OutValue)
	{
		// 두 입력값 모두 0보다 큰 유한한 수여야 한다.
		if (!IsValidWeaponValue(Current, EWeaponValueRule::PositiveMultiplier)
			|| !IsValidWeaponValue(Incoming, EWeaponValueRule::PositiveMultiplier))
		{
			return false;
		}

		const float Combined = Current * Incoming;

		// 곱연산 결과가 무한대 또는 0이 되는 경우를 차단한다.
		if (!IsValidWeaponValue(Combined, EWeaponValueRule::PositiveMultiplier))
		{
			return false;
		}

		OutValue = Combined;

		return true;
	};

	// 전체 피해 배율과 추가 탄환 피해 배율을 독립적으로 결합한다.
	// 다른 무기 개조와 조합해도 중앙 탄환의 피해량을 유지한다.
	if (!CombineMultiplier(DamageMultiplier, Other.DamageMultiplier, Result.DamageMultiplier)
		|| !CombineMultiplier(ExtraDamageMultiplier, Other.ExtraDamageMultiplier, Result.ExtraDamageMultiplier)
		|| !CombineMultiplier(SpeedMultiplier, Other.SpeedMultiplier, Result.SpeedMultiplier)
		|| !CombineMultiplier(RangeMultiplier, Other.RangeMultiplier, Result.RangeMultiplier)
		|| !CombineMultiplier(RadiusMultiplier, Other.RadiusMultiplier, Result.RadiusMultiplier))
	{
		return false;
	}

	// 모든 결합 및 검증에 성공한 경우에만 결과를 반영한다.
	*this = Result;

	return true;
}

bool FWeaponMods::TryCalculateRange(float BaseRange, float& OutRange) const
{
	// 기본 사거리와 개조 배율은 모두 0보다 큰 유한한 값이어야 한다.
	if (!IsValidWeaponValue(BaseRange, EWeaponValueRule::PositiveMultiplier)
		|| !IsValidWeaponValue(RangeMultiplier, EWeaponValueRule::PositiveMultiplier))
	{
		return false;
	}

	// 탄속 배율과 독립적으로 사거리 배율을 적용한다.
	const float FinalRange = BaseRange * RangeMultiplier;

	// 오버플로 및 유효하지 않은 계산 결과를 차단한다.
	if (!IsValidWeaponValue(FinalRange, EWeaponValueRule::PositiveMultiplier))
	{
		return false;
	}

	// 모든 검증이 성공한 경우에만 출력값을 갱신한다.
	OutRange = FinalRange;
	return true;
}

bool FWeaponMods::TryApplyToProjectile(const FProjectileSpawnParams& BaseParams, FProjectileSpawnParams& OutParams) const
{
	// 기존 무기 개조 수치 검증 규칙을 재사용한다.
	// 기본 발사 수치와 개조 배율은 모두 0보다 큰 유한한 값이어야 한다.
	const auto IsPositiveValue = [](float Value)
	{
		return IsValidWeaponValue(Value, EWeaponValueRule::PositiveMultiplier);
	};

	// 기본 투사체 발사 수치의 유효성을 확인한다.
	if (!IsPositiveValue(BaseParams.Damage) || !IsPositiveValue(BaseParams.Speed)
		|| !IsPositiveValue(BaseParams.LifeTime) || !IsPositiveValue(BaseParams.CollisionRadius))
	{
		return false;
	}

	// 현재 무기 개조 배율의 유효성을 확인한다.
	if (!IsPositiveValue(DamageMultiplier) || !IsPositiveValue(SpeedMultiplier)
		|| !IsPositiveValue(RangeMultiplier) || !IsPositiveValue(RadiusMultiplier))
	{
		return false;
	}

	// 발사 주체, 위치, 방향 및 GameplayEffect 설정을 유지한다.
	// 계산 도중 실패하더라도 기존 출력값이 변경되지 않도록
	// 원본 발사 데이터를 복사하여 임시 결과를 구성한다.
	FProjectileSpawnParams Result = BaseParams;

	// 투사체의 기본 관통 횟수와 무기 개조 관통 횟수를 합산한다.
	// 음수 또는 오버플로 발생 시 기존 발사 수치를 변경하지 않는다.
	if (!CombineCount(BaseParams.PierceCount, PierceCount, Result.PierceCount))
	{
		return false;
	}

	// 피해량, 탄속 및 충돌 반경에 각각의 개조 배율을 적용한다.
	Result.Damage = BaseParams.Damage * DamageMultiplier;
	Result.Speed = BaseParams.Speed * SpeedMultiplier;
	Result.CollisionRadius = BaseParams.CollisionRadius * RadiusMultiplier;

	// 곱연산 결과가 무한대 또는 0이 되는 경우를 차단한다.
	if (!IsPositiveValue(Result.Damage) || !IsPositiveValue(Result.Speed) || !IsPositiveValue(Result.CollisionRadius))
	{
		return false;
	}

	// 기본 투사체의 최대 이동 거리를 계산한다.
	const float BaseRange = BaseParams.Speed * BaseParams.LifeTime;

	// 대상 탐색과 조준 표시에서도 사용하는 공통 사거리 계산을 적용한다.
	float FinalRange = 0.0f;

	if (!TryCalculateRange(BaseRange, FinalRange))
	{
		return false;
	}

	// 탄속과 사거리 배율이 동일하면 기존 수명을 유지한다.
	// 기본 상태에서 불필요한 부동소수점 연산 오차를 방지한다.
	if (SpeedMultiplier != RangeMultiplier)
	{
		Result.LifeTime = FinalRange / Result.Speed;
	}

	// 최종 수명이 유효하지 않으면 발사 데이터를 적용하지 않는다.
	if (!IsPositiveValue(Result.LifeTime))
	{
		return false;
	}

	// 모든 발사 수치가 정상적으로 계산된 경우에만 결과를 전달한다.
	OutParams = Result;

	return true;
}

bool FWeaponMods::TryBuildFireDirections(const FVector& BaseDirection, TArray<FVector>& OutDirections) const
{
	// 기본 탄환 1발을 포함하므로 추가 탄환 수는
	// 최대 발사 가능 수보다 작아야 한다.
	// 합산 전에 검사하여 정수 오버플로도 방지한다.
	if (ExtraProjectiles < 0 || ExtraProjectiles >= MaxProjectilesPerShot)
	{
		return false;
	}

	// 기존 무기 개조 수치 검증 규칙을 재사용한다.
	// NaN, 무한대 및 0~360도 범위를 벗어난 값을 차단한다.
	if (!IsValidWeaponValue(SpreadAngle, EWeaponValueRule::SpreadAngle))
	{
		return false;
	}

	// 비정상적인 조준 방향은 발사에 사용할 수 없다.
	if (BaseDirection.ContainsNaN())
	{
		return false;
	}

	// 입력 벡터의 크기가 발사 방향 계산에 영향을 주지 않도록
	// 기본 조준 방향을 정규화한다.
	const FVector Forward = BaseDirection.GetSafeNormal();

	if (Forward.ContainsNaN() || Forward.IsNearlyZero())
	{
		return false;
	}

	// 기존 기본 공격의 탄환 1발에 추가 탄환 수를 합산한다.
	const int32 ProjectileCount = 1 + ExtraProjectiles;

	// 모든 방향 계산이 성공한 이후에만 출력 배열을 갱신한다.
	// 예상 탄환 수만큼 메모리를 미리 확보한다.
	TArray<FVector> Result;
	Result.Reserve(ProjectileCount);

	// 단일 발사 또는 확산각이 없는 다중 발사는
	// 모든 탄환에 동일한 기본 조준 방향을 사용한다.
	if (ProjectileCount == 1 || SpreadAngle == 0.0f)
	{
		Result.Init(Forward, ProjectileCount);

		OutDirections = MoveTemp(Result);
		return true;
	}

	// 전방위 발사는 시작점과 끝점이 같은 방향이므로
	// 일반적인 부채꼴 발사와 다른 간격 계산을 사용한다.
	const bool bFullCircle = SpreadAngle == 360.0f;

	// 일반 발사는 조준 방향을 중심으로 좌우 대칭 배치한다.
	// 전방위 발사는 기본 조준 방향부터 배치한다.
	const double StartAngle = bFullCircle ? 0.0 : -static_cast<double>(SpreadAngle) * 0.5;

	// 일반 발사는 양 끝 방향을 모두 포함한다.
	// 전방위 발사는 마지막 방향이 시작 방향과 겹치지 않도록 한다.
	const double AngleStep = static_cast<double>(SpreadAngle) / (bFullCircle ? ProjectileCount : ProjectileCount - 1);

	// 각 탄환에 해당하는 회전각을 계산한다.
	for (int32 Index = 0; Index < ProjectileCount; ++Index)
	{
		const double Angle = StartAngle + AngleStep * Index;

		// 월드 Z축을 기준으로 기본 조준 방향을 회전한다.
		// 탑다운 게임의 수평 확산을 구현하면서
		// 기존 조준 방향의 높이 성분은 유지한다.
		const FVector Direction = Forward.RotateAngleAxis(Angle, FVector::UpVector);

		// 비정상적인 방향이 하나라도 존재하면
		// 일부 결과만 적용되는 것을 방지한다.
		if (Direction.ContainsNaN() || Direction.IsNearlyZero())
		{
			return false;
		}

		Result.Add(Direction);
	}

	// 모든 투사체의 방향 계산이 성공한 경우에만
	// 최종 결과를 출력 배열에 전달한다.
	OutDirections = MoveTemp(Result);

	return true;
}

bool FWeaponMods::TryGetProjectileDamage(int32 ProjectileIndex,float CommonDamage,float& OutDamage) const
{
	// 기존 발사 방향 계산과 동일한 최대 탄환 수 제한을 적용한다.
	// 기본 탄환 1발을 합산하기 전에 정수 오버플로를 방지한다.
	if (ExtraProjectiles < 0 || ExtraProjectiles >= MaxProjectilesPerShot)
	{
		return false;
	}

	const int32 ProjectileCount = 1 + ExtraProjectiles;

	// 실제 발사 방향 배열의 유효한 인덱스만 허용한다.
	if (ProjectileIndex < 0 || ProjectileIndex >= ProjectileCount)
	{
		return false;
	}

	// 비정상적인 확산각에 따른 기본 탄환 판정 오류를 방지한다.
	if (!IsValidWeaponValue(SpreadAngle,EWeaponValueRule::SpreadAngle))
	{
		return false;
	}

	// 전체 피해 배율이 적용된 공통 피해량과
	// 추가 탄환 피해 배율은 모두 유한한 양수여야 한다.
	if (!IsValidWeaponValue(CommonDamage,EWeaponValueRule::PositiveMultiplier)
		|| !IsValidWeaponValue(ExtraDamageMultiplier,EWeaponValueRule::PositiveMultiplier))
	{
		return false;
	}

	// 기본적으로 모든 탄환에 추가 탄환 피해 배율을 적용한다.
	// 기본 탄환으로 판정된 경우에만 아래에서 배율을 변경한다.
	float ProjectileMultiplier = ExtraDamageMultiplier;

	// 단일 발사, 직선 다중 발사, 전방위 발사는
	// 첫 번째 탄환이 기본 조준 방향을 담당한다.
	if (ProjectileCount == 1 || SpreadAngle == 0.0f || SpreadAngle == 360.0f)
	{
		if (ProjectileIndex == 0)
		{
			ProjectileMultiplier = 1.0f;
		}
	}
	// 일반 홀수 발사는 중앙 인덱스에
	// 기본 조준 방향의 탄환이 정확히 하나 존재한다.
	else if (ProjectileCount % 2 != 0)
	{
		const int32 CenterIndex = ProjectileCount / 2;

		if (ProjectileIndex == CenterIndex)
		{
			ProjectileMultiplier = 1.0f;
		}
	}
	// 일반 짝수 발사는 정확한 중앙 탄환이 존재하지 않는다.
	// 좌우 중앙 탄환에 기본 탄환과 추가 탄환의 피해를
	// 균등하게 배분하여 대칭성과 총 피해량을 유지한다.
	else
	{
		const int32 RightCenterIndex = ProjectileCount / 2;
		const int32 LeftCenterIndex = RightCenterIndex - 1;

		if (ProjectileIndex == LeftCenterIndex ||
			ProjectileIndex == RightCenterIndex)
		{
			// (1 + 추가 탄환 배율) / 2
			// 각각 절반으로 계산하여 중간 덧셈의 오버플로를 방지한다.
			ProjectileMultiplier =
				0.5f + ExtraDamageMultiplier * 0.5f;
		}
	}

	// 공통 피해량에는 이미 전체 무기 개조 피해 배율이 적용되어 있다.
	// 탄환별 배율만 추가 적용하여 중복 곱연산을 방지한다.
	const float FinalDamage =
		CommonDamage * ProjectileMultiplier;

	// 곱연산 결과의 오버플로, 언더플로 및 비정상 값을 차단한다.
	if (!IsValidWeaponValue(
		FinalDamage,
		EWeaponValueRule::PositiveMultiplier))
	{
		return false;
	}

	// 모든 계산과 검증에 성공한 경우에만 출력값을 변경한다.
	OutDamage = FinalDamage;

	return true;
}