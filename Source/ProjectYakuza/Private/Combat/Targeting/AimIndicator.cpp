// Fill out your copyright notice in the Description page of Project Settings.

#include "Combat/Targeting/AimIndicator.h"

#include "Combat/Targeting/AimDecal.h"
#include "Combat/Targeting/SkillAim.h"

#include "Components/DecalComponent.h"
#include "Components/SceneComponent.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"

namespace AimMaterial
{
	// 범위 형태 및 표시 목적
	const FName Shape(TEXT("AimShape"));
	const FName Role(TEXT("AimRole"));

	// 데칼 투영 공간의 실제 크기
	const FName HalfLength(TEXT("AimHalfLength"));
	const FName HalfWidth(TEXT("AimHalfWidth"));
	const FName ForwardOffset(TEXT("AimForwardOffset"));

	// 스킬 범위 수치
	const FName Range(TEXT("AimRange"));
	const FName Radius(TEXT("AimRadius"));
	const FName InnerRadius(TEXT("AimInnerRadius"));
	const FName HalfAngleCos(TEXT("AimHalfAngleCos"));
	const FName HalfLineWidth(TEXT("AimHalfLineWidth"));

	// C++의 범위 형태를 머티리얼에서 사용하는 고정 값으로 변환한다.
	float GetShapeValue(ESkillAimShape ShapeType)
	{
		switch (ShapeType)
		{
		case ESkillAimShape::Circle:
			return 0.0f;

		case ESkillAimShape::Ring:
			return 1.0f;

		case ESkillAimShape::Line:
			return 2.0f;

		case ESkillAimShape::Cone:
			return 3.0f;

		default:
			return -1.0f;
		}
	}
}

AAimIndicator::AAimIndicator()
{
	// 기존 조준 Task에서 전달하는 이벤트를 사용한다.
	// 별도의 Actor Tick은 실행하지 않는다.
	PrimaryActorTick.bCanEverTick = false;

	// 로컬 플레이어의 조준 범위만 표시한다.
	bReplicates = false;

	// 효과 범위와 최대 시전 사거리의 공통 기준점.
	SceneRoot = CreateDefaultSubobject<USceneComponent>(TEXT("SceneRoot"));

	SetRootComponent(SceneRoot);

	SceneRoot->SetMobility(EComponentMobility::Movable);

	// 실제 스킬 효과 범위.
	EffectDecal = CreateDefaultSubobject<UDecalComponent>(TEXT("EffectDecal"));

	// 커서 지정형 스킬의 최대 시전 사거리.
	RangeDecal = CreateDefaultSubobject<UDecalComponent>(TEXT("RangeDecal"));

	// 두 데칼의 기본 재질을 CDO에 연결해 쿠킹 시 참조를 유지한다.
	// 개별 MID는 최초 유효한 조준 요청에서만 생성한다.
	static ConstructorHelpers::FObjectFinder<UMaterialInterface> DefaultAimMaterial(
		TEXT("/Game/Game/Gameplay/Combat/Art/M_AimIndicator.M_AimIndicator"));

	// 두 Decal에 동일한 기본 설정을 적용한다.
	UDecalComponent* const Decals[] =
	{
		EffectDecal.Get(),
		RangeDecal.Get()
	};

	for (UDecalComponent* Decal : Decals)
	{
		Decal->SetupAttachment(SceneRoot);

		if (DefaultAimMaterial.Succeeded())
		{
			Decal->SetDecalMaterial(DefaultAimMaterial.Object);
		}

		Decal->SetMobility(EComponentMobility::Movable);

		// 실제 투영 크기는 Transform의 Scale로 적용한다.
		Decal->DecalSize = FVector::OneVector;

		// 화면 점유율에 따른 자동 페이드 제거.
		Decal->SetFadeScreenSize(0.0f);

		// 유효한 조준 결과가 전달되기 전까지 숨긴다.
		Decal->SetVisibility(false);
	}

	// 조준 표시는 전투 및 이동 충돌에 참여하지 않는다.
	SetActorEnableCollision(false);

	// 최초 표시 요청이 들어오기 전까지 Actor를 숨긴다.
	SetActorHiddenInGame(true);
}

bool AAimIndicator::IsValidAimRequest(EAimPurpose Purpose, const FSkillAimValues& Values) const
{
	// 기존 스킬 계산 및 범위 판정에서 사용하는
	// 공통 유효성 검사 규칙을 재사용한다.
	if (!SkillAim::IsValidAimValues(Values))
	{
		return false;
	}

	switch (Purpose)
	{
	case EAimPurpose::Skill:

		// 액티브 스킬은 기존 SkillAim에서 지원하는
		// 모든 정상 조준 범위를 사용할 수 있다.
		return true;

	case EAimPurpose::BasicAttack:

		// 현재 일반 공격은 시전자 중심의
		// 최대 공격 가능 거리를 원형으로 표시한다.
		return Values.Shape == ESkillAimShape::Circle
			&& Values.Origin == ESkillAimOrigin::Caster;

	case EAimPurpose::None:
	default:

		return false;
	}
}

bool AAimIndicator::IsValidAimResult(const FSkillAimResult& Result) const
{
	// 비정상적인 월드 좌표가 Material이나
	// Actor Transform에 전달되는 것을 방지한다.
	if (Result.CasterLocation.ContainsNaN() || Result.Origin.ContainsNaN()
		|| Result.Direction.ContainsNaN() || Result.TargetLocation.ContainsNaN())
	{
		return false;
	}

	// 조준 거리는 유한한 음수 아닌 값이어야 한다.
	if (!FMath::IsFinite(Result.Distance) || Result.Distance < 0.0f)
	{
		return false;
	}

	// 방향이 필요한 스킬에는 유효한 수평 방향이 필요하다.
	const bool bRequiresDirection = CachedValues.Shape == ESkillAimShape::Cone || CachedValues.Shape == ESkillAimShape::Line;

	if (bRequiresDirection && Result.Direction.GetSafeNormal2D().IsNearlyZero())
	{
		return false;
	}

	return true;
}

FGuid AAimIndicator::BeginAim(EAimPurpose Purpose, const FSkillAimValues& Values)
{
	// 잘못된 요청이 기존 정상 조준을 제거하지 않도록
	// 상태 변경 전에 유효성을 먼저 검사한다.
	if (!IsValidAimRequest(Purpose, Values))
	{
		return FGuid{};
	}

	// 새 표시 요청에 사용할 고유 식별자를 생성한다.
	const FGuid NewRequestId = FGuid::NewGuid();

	if (!NewRequestId.IsValid())
	{
		return FGuid{};
	}

	// 기존 조준 결과가 새 요청에 남지 않도록 초기화한다.
	ResetAimState();

	CurrentRequestId = NewRequestId;
	CurrentPurpose = Purpose;

	// 강화 단계 평가가 완료된 범위 수치를 보관한다.
	CachedValues = Values;

	// 최초 정상 조준 결과가 들어오기 전까지는 숨김 상태다.
	return CurrentRequestId;
}

bool AAimIndicator::HasActiveAim() const
{
	// 유효한 요청 식별자와 표시 목적이 모두 존재해야 한다.
	return CurrentRequestId.IsValid()
		&& CurrentPurpose != EAimPurpose::None;
}

bool AAimIndicator::HasValidAim() const
{
	// 활성 요청과 정상 조준 결과를 모두 보유해야 한다.
	return HasActiveAim() && bHasValidResult;
}

bool AAimIndicator::IsCurrentRequest(const FGuid& RequestId) const
{
	// 기본 생성된 무효 식별자끼리 일치하는 상황을 방지한다.
	return HasActiveAim() && RequestId.IsValid() && CurrentRequestId == RequestId;
}

bool AAimIndicator::UpdateAim(const FGuid& RequestId, const FSkillAimResult& Result)
{
	// 이전 조준 요청이나 이미 종료된 요청의 갱신은 무시한다.
	if (!IsCurrentRequest(RequestId))
	{
		return false;
	}

	// 현재 요청에 잘못된 위치가 전달되면
	// 과거 위치가 계속 표시되지 않도록 무효화한다.
	if (!IsValidAimResult(Result))
	{
		InvalidateAim(RequestId);

		return false;
	}

	// 기존 Task에서 계산한 최신 결과를 그대로 사용한다.
	CachedResult = Result;

	bHasValidResult = true;

	// 정상 조준 결과가 전달되었으므로 Actor 표시를 허용한다.
	SetActorHiddenInGame(false);

	// 기존 조준 계산 결과에 맞춰 Decal 위치와 크기를 갱신한다.
	RefreshDecals();

	return true;
}

bool AAimIndicator::InvalidateAim(const FGuid& RequestId)
{
	// 이전 조준 요청이 현재 표시를 숨기지 못하도록 한다.
	if (!IsCurrentRequest(RequestId))
	{
		return false;
	}

	// 현재 좌표 결과만 무효화한다.
	// 표시 요청과 범위 설정은 유지한다.
	CachedResult = FSkillAimResult{};
	bHasValidResult = false;

	// 이전 정상 좌표의 효과 및 사거리 표시를 제거한다.
	HideDecals();

	SetActorHiddenInGame(true);

	return true;
}

bool AAimIndicator::EndAim(const FGuid& RequestId)
{
	// 이미 교체되었거나 종료된 요청은 처리하지 않는다.
	if (!IsCurrentRequest(RequestId))
	{
		return false;
	}

	ResetAimState();

	return true;
}

void AAimIndicator::ResetAimState()
{
	// 기존 요청 식별자를 무효화한다.
	CurrentRequestId.Invalidate();

	CurrentPurpose = EAimPurpose::None;

	// 이전 요청에서 사용한 범위와 좌표를 초기화한다.
	CachedValues = FSkillAimValues{};
	CachedResult = FSkillAimResult{};

	bHasValidResult = false;

	// 표시 컴포넌트는 제거하지 않고 숨겨서 재사용한다.
	HideDecals();

	// 새로운 요청이 들어오기 전까지 Actor를 숨긴다.
	SetActorHiddenInGame(true);
}

bool AAimIndicator::TryGetAimData(FSkillAimValues& OutValues, FSkillAimResult& OutResult) const
{
	// 유효한 표시 데이터가 없는 경우
	// 호출자가 전달한 기존 출력값을 유지한다.
	if (!HasValidAim())
	{
		return false;
	}

	OutValues = CachedValues;
	OutResult = CachedResult;

	return true;
}

UMaterialInstanceDynamic* AAimIndicator::ResolveDecalMID(UDecalComponent* Decal, FDecalMaterialState& State)
{
	if (!IsValid(Decal))
	{
		return nullptr;
	}

	UMaterialInterface* CurrentMaterial = Decal->GetDecalMaterial();

	// 머티리얼이 설정되지 않은 경우 렌더링만 생략한다.
	if (!IsValid(CurrentMaterial))
	{
		State.MID.Reset();
		State.AppliedRequestId.Invalidate();

		return nullptr;
	}

	// 현재 데칼에 적용된 MID가 캐시와 일치하면 재사용한다.
	if (State.MID.IsValid() && State.MID.Get() == CurrentMaterial)
	{
		return State.MID.Get();
	}

	// 최초 설정 또는 부모 머티리얼 교체 시에만 생성한다.
	UMaterialInstanceDynamic* NewMID = Decal->CreateDynamicMaterialInstance();

	// 새로운 MID에는 현재 요청의 파라미터를 다시 설정해야 한다.
	State.AppliedRequestId.Invalidate();
	State.MID = NewMID;

	return NewMID;
}

void AAimIndicator::ApplyMaterialParameters(UMaterialInstanceDynamic* MID, const FAimDecalPlacement& Placement,
	bool bRangeDecal) const
{
	if (!IsValid(MID))
	{
		return;
	}

	// 최대 시전 사거리는 항상 원형으로 표시한다.
	const ESkillAimShape ShapeType = bRangeDecal ? ESkillAimShape::Circle : CachedValues.Shape;

	// 표시 목적을 구분한다.
	// 0 : 액티브 스킬 효과 범위
	// 1 : 기본 공격 범위
	// 2 : 최대 시전 사거리
	const float DisplayRole = bRangeDecal ? 2.0f : (CurrentPurpose == EAimPurpose::BasicAttack ? 1.0f : 0.0f);

	// 최대 사거리 데칼은 스킬 효과 반경 대신 시전 사거리를 사용한다.
	const float Radius = bRangeDecal ? CachedValues.Range : CachedValues.Radius;

	// 부채꼴 판정에 필요한 절반 각도의 코사인을 미리 계산한다.
	const float HalfAngleCos = FMath::Cos(FMath::DegreesToRadians(CachedValues.Angle * 0.5f));

	// 범위 형태 및 표시 목적
	MID->SetScalarParameterValue(AimMaterial::Shape, AimMaterial::GetShapeValue(ShapeType));

	MID->SetScalarParameterValue(AimMaterial::Role, DisplayRole);

	// 기존 AimDecal에서 계산한 투영 크기를 재사용한다.
	MID->SetScalarParameterValue(AimMaterial::HalfLength, static_cast<float>(Placement.DecalSize.Z));

	MID->SetScalarParameterValue(AimMaterial::HalfWidth, static_cast<float>(Placement.DecalSize.Y));

	MID->SetScalarParameterValue(AimMaterial::ForwardOffset, Placement.ForwardOffset);

	// 실제 스킬 판정에 사용하는 범위 값을 전달한다.
	MID->SetScalarParameterValue(AimMaterial::Range, CachedValues.Range);

	MID->SetScalarParameterValue(AimMaterial::Radius, Radius);

	MID->SetScalarParameterValue(AimMaterial::InnerRadius, bRangeDecal ? 0.0f : CachedValues.InnerRadius);

	MID->SetScalarParameterValue(AimMaterial::HalfAngleCos, bRangeDecal ? -1.0f : HalfAngleCos);

	MID->SetScalarParameterValue(AimMaterial::HalfLineWidth, bRangeDecal ? 0.0f : CachedValues.Width * 0.5f);
}

void AAimIndicator::ApplyDecalPlacement(UDecalComponent* Decal, const FAimDecalPlacement& Placement)
{
	if (!IsValid(Decal))
	{
		return;
	}

	// 기존 AimDecal에서 계산 및 검증이 완료된
	// 회전, 위치, 투영 크기를 하나의 Transform으로 구성한다.
	const FTransform DecalTransform(Placement.Rotation, Placement.Location, Placement.DecalSize);

	// 이전 조준과 동일한 배치라면
	// 불필요한 Transform 갱신을 생략한다.
	if (!Decal->GetComponentTransform().Equals(DecalTransform))
	{
		Decal->SetWorldTransform(DecalTransform);
	}

	// 효과 범위와 최대 사거리는 독립적인 MID를 사용한다.
	const bool bRangeDecal = Decal == RangeDecal.Get();

	FDecalMaterialState& MaterialState = bRangeDecal ? RangeMaterialState : EffectMaterialState;

	// 기존 MID를 재사용하거나 필요한 경우에만 생성한다.
	UMaterialInstanceDynamic* MID = ResolveDecalMID(Decal, MaterialState);

	// 머티리얼 생성 실패가 조준이나 스킬 발동에 영향을 주지 않도록 한다.
	if (!IsValid(MID))
	{
		Decal->SetVisibility(false);
		return;
	}

	// 동일한 조준 요청에서는 범위 파라미터를 반복 설정하지 않는다.
	if (MaterialState.AppliedRequestId != CurrentRequestId)
	{
		ApplyMaterialParameters(MID, Placement, bRangeDecal);

		MaterialState.AppliedRequestId = CurrentRequestId;
	}

	Decal->SetVisibility(true);
}

void AAimIndicator::HideDecals()
{
	// 컴포넌트를 제거하지 않고 표시 상태만 변경한다.
	if (IsValid(EffectDecal.Get()))
	{
		EffectDecal->SetVisibility(false);
	}

	if (IsValid(RangeDecal.Get()))
	{
		RangeDecal->SetVisibility(false);
	}
}

void AAimIndicator::RefreshDecals()
{
	// 유효한 표시 요청과 조준 결과가 모두 있어야 한다.
	if (!HasValidAim())
	{
		HideDecals();
		return;
	}

	// 실제 스킬 효과 범위의 배치 정보를 계산한다.
	FAimDecalPlacement EffectPlacement{};

	if (!AimDecal::TryBuildEffect(CachedValues, CachedResult, DecalHalfDepth, EffectPlacement))
	{
		// 현재 효과 범위를 계산할 수 없다면
		// 이전 조준 위치가 화면에 남지 않도록 숨긴다.
		HideDecals();
		return;
	}

	// 실제 효과 범위 배치를 적용한다.
	ApplyDecalPlacement(EffectDecal.Get(), EffectPlacement);

	// 커서 지정형 스킬에 필요한
	// 최대 시전 거리 표시 정보를 계산한다.
	FAimDecalPlacement RangePlacement{};

	if (AimDecal::TryBuildRange(CachedValues, CachedResult, DecalHalfDepth, RangePlacement))
	{
		ApplyDecalPlacement(RangeDecal.Get(), RangePlacement);
	}
	else if (IsValid(RangeDecal.Get()))
	{
		// 이전 스킬에서 사용한 보조 사거리 표시가
		// 다음 스킬에 남아 있지 않도록 숨긴다.
		RangeDecal->SetVisibility(false);
	}
}