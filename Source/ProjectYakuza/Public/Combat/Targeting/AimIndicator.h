// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Combat/Targeting/SkillAimTypes.h"
#include "AimIndicator.generated.h"

class USceneComponent;
class UDecalComponent;
class UMaterialInstanceDynamic;

struct FAimDecalPlacement;

/**
 * 조준 범위의 표시 목적.
 *
 * 동일한 범위 형태라도 일반 공격과 액티브 스킬은
 * 서로 다른 표시 방식을 사용할 수 있다.
 */
UENUM(BlueprintType)
enum class EAimPurpose : uint8
{
	// 현재 표시 요청이 없는 상태.
	None,

	// 액티브 스킬의 시전 범위 및 효과 영역.
	Skill,

	// 일반 공격의 최대 공격 가능 거리.
	BasicAttack
};

/**
 * 액티브 스킬 및 일반 공격의 조준 범위를 표시하는 공통 Actor.
 *
 * 기존 SkillAim에서 계산한 범위 수치와 조준 결과를 사용한다.
 * 대상 탐색, 피해 계산 및 스킬 실행은 담당하지 않는다.
 *
 * 로컬 플레이어가 하나의 인스턴스를 지속적으로 재사용한다.
 */
UCLASS(Blueprintable, NotPlaceable)
class PROJECTYAKUZA_API AAimIndicator : public AActor
{
	GENERATED_BODY()

public:
	AAimIndicator();

	/**
	 * 새로운 조준 범위 표시 요청을 시작한다.
	 *
	 * 정상적인 요청이면 이전 표시 요청을 교체하고
	 * 새로운 요청 식별자를 반환한다.
	 *
	 * 잘못된 요청은 기존 표시 상태를 변경하지 않는다.
	 */
	FGuid BeginAim(EAimPurpose Purpose, const FSkillAimValues& Values);

	/**
	 * 현재 요청에 해당하는 조준 결과를 갱신한다.
	 *
	 * 이전 요청에서 지연되어 전달된 결과는 무시한다.
	 */
	bool UpdateAim(const FGuid& RequestId, const FSkillAimResult& Result);

	/**
	 * 현재 조준 결과를 일시적으로 무효화한다.
	 *
	 * 표시 요청은 유지하므로 다음 정상 결과가 전달되면
	 * 기존 범위 설정을 그대로 재사용할 수 있다.
	 */
	bool InvalidateAim(const FGuid& RequestId);

	/**
	 * 현재 조준 표시 요청을 종료한다.
	 *
	 * 이전 요청에 의한 종료 호출은 무시한다.
	 */
	bool EndAim(const FGuid& RequestId);

	/**
	 * 현재 활성화된 표시 요청이 존재하는지 확인한다.
	 */
	bool HasActiveAim() const;

	/**
	 * 현재 요청에 표시 가능한 조준 결과가 존재하는지 확인한다.
	 */
	bool HasValidAim() const;

	/**
	 * 전달받은 식별자가 현재 표시 요청과 일치하는지 확인한다.
	 */
	bool IsCurrentRequest(const FGuid& RequestId) const;

	/**
	 * 현재 조준 범위의 표시 목적을 반환한다.
	 */
	EAimPurpose GetAimPurpose() const { return CurrentPurpose; }

	/**
	 * 표시 가능한 최신 범위 수치와 조준 결과를 조회한다.
	 *
	 * 조회 실패 시 기존 출력값을 유지한다.
	 */
	bool TryGetAimData(FSkillAimValues& OutValues, FSkillAimResult& OutResult) const;

private:
	// 데칼별 동적 머티리얼과 마지막 파라미터 적용 요청을 관리한다.
	struct FDecalMaterialState
	{
		// 실제 MID의 소유권은 DecalComponent가 유지한다.
		TWeakObjectPtr<UMaterialInstanceDynamic> MID;

		// 동일한 조준 요청에서 파라미터를 반복 설정하지 않도록 한다.
		FGuid AppliedRequestId;
	};

	// 실제 스킬 효과 범위를 표시하는 머티리얼 상태
	FDecalMaterialState EffectMaterialState;

	// 최대 시전 사거리를 표시하는 머티리얼 상태
	FDecalMaterialState RangeMaterialState;

	/**
	 * 조준 표시 Actor의 기준 컴포넌트.
	 *
	 * 실제 효과 범위와 최대 시전 사거리 범위를
	 * 서로 독립적인 월드 위치에 배치하기 위해 사용한다.
	 */
	UPROPERTY(VisibleAnywhere, Category = "Aim|Components")
	TObjectPtr<USceneComponent> SceneRoot;

	/**
	 * 실제 스킬 효과가 적용되는 범위.
	 *
	 * 원형, 도넛형, 직선형, 부채꼴 및
	 * 일반 공격 사거리 표시를 공통으로 처리한다.
	 */
	UPROPERTY(VisibleAnywhere, Category = "Aim|Components")
	TObjectPtr<UDecalComponent> EffectDecal;

	/**
	 * 커서 지정형 스킬의 최대 시전 사거리.
	 *
	 * 실제 효과 위치와 별도로 시전자 중심의
	 * 최대 시전 가능 범위를 표시한다.
	 */
	UPROPERTY(VisibleAnywhere, Category = "Aim|Components")
	TObjectPtr<UDecalComponent> RangeDecal;

	/**
	 * 지면을 기준으로 위아래에 적용할 Decal 투영 반경(cm).
	 *
	 * 실제 스킬 사거리 및 공격 판정에는 영향을 주지 않는다.
	 * 지형의 높이 차이와 불필요한 벽면 투영을 고려하여 조절한다.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Aim|Rendering", meta = (ClampMin = "1.0", Units = "cm"))
	float DecalHalfDepth = 100.0f;

	// 현재 표시 요청을 식별한다.
	// 이전 요청에서 발생한 지연 이벤트를 차단하는 데 사용한다.
	FGuid CurrentRequestId;

	// 현재 표시 목적. 스킬 또는 일반 공격을 구분한다.
	EAimPurpose CurrentPurpose = EAimPurpose::None;

	// 기존 SkillAim에서 강화 단계까지 평가한 최종 범위 수치.
	FSkillAimValues CachedValues{};

	// 기존 조준 Task에서 계산한 최신 위치와 방향.
	FSkillAimResult CachedResult{};

	// 현재 표시할 수 있는 정상 조준 결과가 존재하는지 나타낸다.
	bool bHasValidResult = false;

	// 표시 목적과 범위 형태의 호환성을 검사한다.
	bool IsValidAimRequest(EAimPurpose Purpose, const FSkillAimValues& Values) const;

	// 표시 데이터에 비정상적인 좌표가 포함되었는지 검사한다.
	bool IsValidAimResult(const FSkillAimResult& Result) const;

	// 모든 표시 상태를 초기화한다.
	void ResetAimState();

	/**
	 * 기존 SkillAim 계산 결과를 사용하여
	 * 효과 범위와 최대 시전 사거리 표시를 갱신한다.
	 */
	void RefreshDecals();

	/**
	 * 계산된 위치, 회전 및 투영 크기를
	 * 지정된 DecalComponent에 적용한다.
	 */
	void ApplyDecalPlacement(UDecalComponent* Decal, const FAimDecalPlacement& Placement);

	// 기존 MID를 재사용하거나 필요한 경우에만 새로 생성한다.
	UMaterialInstanceDynamic* ResolveDecalMID(UDecalComponent* Decal, FDecalMaterialState& State);

	// 현재 조준 요청의 범위 정보를 머티리얼에 전달한다.
	void ApplyMaterialParameters(UMaterialInstanceDynamic* MID, const FAimDecalPlacement& Placement, bool bRangeDecal) const;

	/**
	 * 생성된 컴포넌트는 유지하면서
	 * 모든 조준 범위 표시를 숨긴다.
	 */
	void HideDecals();

};
