// Fill out your copyright notice in the Description page of Project Settings.


#include "Combat/Targeting/AimIndicator.h"

#include "Combat/Targeting/SkillAim.h"

AAimIndicator::AAimIndicator()
{
	// 기존 조준 Task의 갱신 이벤트를 사용하므로
	// 별도의 Actor Tick은 실행하지 않는다.
	PrimaryActorTick.bCanEverTick = false;

	// 로컬 플레이어의 조준 정보만 표시한다.
	bReplicates = false;

	// 조준 표시는 전투 및 이동 충돌에 참여하지 않는다.
	SetActorEnableCollision(false);

	// 정상적인 표시 요청과 조준 결과가 전달되기 전까지 숨긴다.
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

	// 다음 단계에서 Decal 위치 및 방향 갱신을 연결한다.
	SetActorHiddenInGame(false);

	return true;
}

bool AAimIndicator::InvalidateAim(const FGuid& RequestId)
{
	// 이전 조준 요청이 현재 표시를 숨기지 못하도록 한다.
	if (!IsCurrentRequest(RequestId))
	{
		return false;
	}

	// 범위 설정과 요청 식별자는 유지한다.
	// 잘못된 위치와 방향만 제거한다.
	CachedResult = FSkillAimResult{};

	bHasValidResult = false;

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

	// 기존 스킬의 범위와 위치 데이터가
	// 다음 요청에 남지 않도록 초기화한다.
	CachedValues = FSkillAimValues{};
	CachedResult = FSkillAimResult{};

	bHasValidResult = false;

	// Actor를 제거하지 않고 다음 요청에서 재사용한다.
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