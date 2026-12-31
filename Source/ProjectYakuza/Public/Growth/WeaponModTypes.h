#pragma once

#include "CoreMinimal.h"
#include "Engine/DataTable.h"
#include "ScalableFloat.h"
#include "WeaponModTypes.generated.h"

struct FProjectileSpawnParams;

/**
 * 플레이어가 보유한 무기 개조 증강의 최종 계산 결과.
 *
 * 증강 획득, 강화, 제거 및 진화 시 다시 계산한다.
 * 기본 공격 발사 시에는 계산된 결과를 재사용한다.
 *
 * 모든 기본값은 기존 무기의 성능을 변경하지 않도록 구성한다.
 */
USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FWeaponMods
{
	GENERATED_BODY()

	// 기본 투사체에 추가로 발사할 탄환 수.
	// 기본 공격의 탄환 수는 포함하지 않는다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fire")
	int32 ExtraProjectiles = 0;

	// 전체 투사체가 분포할 좌우 확산각(도).
	// 60도인 경우 기본 조준 방향을 기준으로 -30도~+30도에 분포한다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Fire")
	float SpreadAngle = 0.0f;

	// 기본 투사체 피해량에 적용할 배율.
	// 다중 발사에 따른 개별 탄환 피해 보정은 별도로 계산한다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	float DamageMultiplier = 1.0f;

	// 중앙 탄환을 제외한 추가 탄환에만 적용하는 피해 배율.
	// 기본값 1.0은 추가적인 피해량 변경이 없음을 의미한다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	float ExtraDamageMultiplier = 1.0f;

	// 기본 투사체 이동 속도에 적용할 배율.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	float SpeedMultiplier = 1.0f;

	// 기본 투사체의 최대 이동 거리에 적용할 배율.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	float RangeMultiplier = 1.0f;

	// 기본 투사체 충돌 반경에 적용할 배율.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	float RadiusMultiplier = 1.0f;

	// 최초 명중 이후 추가로 관통할 수 있는 적의 수.
	// 0이면 기존과 동일하게 최초 충돌 시 관통하지 않는다.
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Projectile")
	int32 PierceCount = 0;

	/**
	 * 다른 무기 개조 수치를 현재 결과에 결합한다.
	 *
	 * 추가 탄환 수 및 관통 횟수는 합산하고,
	 * 확산각은 합산 후 최대 360도로 제한한다.
	 * 피해량, 탄속, 사거리 및 충돌 반경 배율은 곱연산한다.
	 *
	 * 입력값 또는 결합 결과가 유효하지 않은 경우
	 * 기존 무기 개조 수치를 변경하지 않는다.
	 *
	 * @param Other 결합할 무기 개조 수치
	 * @return 모든 수치의 결합 성공 여부
	 */
	bool TryCombine(const FWeaponMods& Other);

	/**
	 * 기본 사거리에 무기 개조 사거리 배율을 적용한다.
	 *
	 * 투사체 최대 이동 거리와 기본 공격 대상 탐색 거리,
	 * 조준 범위 표시에서 동일한 계산 규칙을 사용한다.
	 *
	 * 계산에 실패하면 기존 출력값을 유지한다.
	 */
	bool TryCalculateRange(float BaseRange, float& OutRange) const;

	/**
	 * 기본 투사체 발사 데이터에 현재 무기 개조 수치를 적용한다.
	 *
	 * 피해량, 탄속, 사거리 및 충돌 반경 배율을 반영한다.
	 * 탄속과 사거리 효과가 독립적으로 동작하도록
	 * 최종 이동 거리를 기준으로 투사체 수명을 다시 계산한다.
	 *
	 * 발사 위치, 방향, 발사 주체 및 GameplayEffect 설정은 유지한다.
	 * 계산에 실패하면 기존 출력 데이터를 변경하지 않는다.
	 *
	 * @param BaseParams 무기 개조 적용 전 기본 발사 데이터
	 * @param OutParams 무기 개조 적용이 완료된 발사 데이터
	 * @return 투사체 수치 계산 성공 여부
	 */
	bool TryApplyToProjectile(const FProjectileSpawnParams& BaseParams, FProjectileSpawnParams& OutParams) const;

	/**
	 * 기본 조준 방향을 기준으로 각 투사체의 발사 방향을 계산한다.
	 *
	 * 기본 탄환 1발에 추가 탄환 수를 합산하고,
	 * 전체 확산각을 기준으로 좌우 대칭으로 균등하게 분배한다.
	 *
	 * 확산각이 360도인 경우 시작 방향과 마지막 방향이
	 * 중복되지 않도록 원형으로 균등하게 분배한다.
	 *
	 * 계산에 실패하면 기존 출력 배열을 변경하지 않는다.
	 *
	 * @param BaseDirection 기본 공격의 조준 방향
	 * @param OutDirections 계산된 투사체별 발사 방향 배열
	 * @return 발사 방향 계산 성공 여부
	 */
	bool TryBuildFireDirections(const FVector& BaseDirection, TArray<FVector>& OutDirections) const;

	/**
	 * 발사 방향 배열의 인덱스를 기준으로 탄환별 최종 피해량을 계산한다.
	 *
	 * 단일 탄환과 기본 조준 방향의 탄환은 공통 피해량을 유지하고,
	 * 나머지 탄환에는 추가 탄환 피해 배율을 적용한다.
	 *
	 * 일반 짝수 발사는 중앙 두 탄환에 피해량을 균등하게 배분한다.
	 * 계산에 실패하면 기존 출력값을 변경하지 않는다.
	 *
	 * @param ProjectileIndex 발사 방향 배열의 인덱스
	 * @param CommonDamage 전체 무기 개조 피해 배율이 적용된 공통 피해량
	 * @param OutDamage 계산된 개별 탄환의 최종 피해량
	 * @return 탄환별 피해량 계산 성공 여부
	 */
	bool TryGetProjectileDamage(int32 ProjectileIndex,float CommonDamage,float& OutDamage) const;
};

/**
 * DT_WeaponMod의 개별 무기 개조 증강 설정.
 *
 * RowName은 DT_Augment의 증강 ID와 동일하게 관리한다.
 * 각 수치는 고정값 또는 CurveTable 기반 강화 단계별 값을 지원한다.
 *
 * 증강 등급, 등장 확률, 최대 강화 단계 등 공통 정보는
 * 기존 FAugmentRow에서 관리한다.
 */
USTRUCT(BlueprintType)
struct PROJECTYAKUZA_API FWeaponModRow : public FTableRowBase
{
	GENERATED_BODY()

	// 기본 투사체에 추가할 탄환 수.
	// 강화 단계별 계산 결과는 0 이상의 정수여야 한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fire")
	FScalableFloat ExtraProjectiles = FScalableFloat(0.0f);

	// 전체 투사체의 좌우 확산각(도).
	// 기본 조준 방향을 중심으로 균등하게 분포한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Fire")
	FScalableFloat SpreadAngle = FScalableFloat(0.0f);

	// 기본 투사체 피해량에 적용할 배율.
	// 예를 들어 1.7은 기본 피해량의 170%를 의미한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile")
	FScalableFloat DamageMultiplier = FScalableFloat(1.0f);

	// 추가 탄환의 피해량을 강화 단계별로 조정한다.
	// 전체 피해 배율이 적용된 이후 추가 탄환에만 곱해진다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile")
	FScalableFloat ExtraDamageMultiplier = FScalableFloat(1.0f);

	// 기본 투사체 이동 속도에 적용할 배율.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile")
	FScalableFloat SpeedMultiplier = FScalableFloat(1.0f);

	// 기본 투사체 최대 이동 거리에 적용할 배율.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile")
	FScalableFloat RangeMultiplier = FScalableFloat(1.0f);

	// 기본 투사체 충돌 반경에 적용할 배율.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile")
	FScalableFloat RadiusMultiplier = FScalableFloat(1.0f);

	// 최초 명중 이후 추가로 관통할 수 있는 적의 수.
	// 강화 단계별 계산 결과는 0 이상의 정수여야 한다.
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Projectile")
	FScalableFloat PierceCount = FScalableFloat(0.0f);

	/**
	 * 지정된 강화 단계의 무기 개조 수치를 계산한다.
	 *
	 * 고정값과 CurveTable 기반 수치를 모두 지원한다.
	 * 모든 필드의 계산 및 검증에 성공한 경우에만
	 * 출력 데이터에 최종 결과를 반영한다.
	 *
	 * @param Rank 계산할 증강 강화 단계. 1 이상이어야 한다.
	 * @param OutMods 계산에 성공한 무기 개조 결과
	 * @return 모든 무기 개조 수치의 계산 및 검증 성공 여부
	 */
	bool Evaluate(int32 Rank, FWeaponMods& OutMods) const;

#if WITH_EDITOR
	/**
	 * 무기 개조 데이터의 기본값과 CurveTable 참조를 검증한다.
	 * 최초 강화 단계에서 계산된 수치의 유효성을 함께 확인한다.
	 */
	virtual EDataValidationResult IsDataValid(FDataValidationContext& Context) const override;
#endif

};