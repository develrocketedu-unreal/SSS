// Fill out your copyright notice in the Description page of Project Settings.


#include "AbilitySystem/Tasks/AbilityTask_AimSkill.h"

#include "Abilities/GameplayAbility.h"
#include "Combat/Targeting/SkillAim.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Templates/UnrealTemplate.h"

UAbilityTask_AimSkill::UAbilityTask_AimSkill(const FObjectInitializer& ObjectInitializer) : Super(ObjectInitializer)
{
	// 활성화된 Task에 한해서만 TickTask를 실행한다.
	bTickingTask = true;
}

UAbilityTask_AimSkill* UAbilityTask_AimSkill::CreateAimTask(UGameplayAbility* OwningAbility, const FSkillAimValues& InAimValues)
{
	// 실제 실행 중인 GameplayAbility에서만 생성한다.
	if (!IsValid(OwningAbility) || !OwningAbility->IsActive())
	{
		return nullptr;
	}

	// 조준이 필요하지 않은 스킬은 Task를 생성하지 않는다.
	if (InAimValues.Shape == ESkillAimShape::None)
	{
		return nullptr;
	}

	// GAS의 기존 Task 생성 및 소유자 초기화 기능을 사용한다.
	UAbilityTask_AimSkill* Task = NewAbilityTask<UAbilityTask_AimSkill>(OwningAbility);

	if (!IsValid(Task))
	{
		return nullptr;
	}

	// 사전에 평가한 조준 수치를 보관한다.
	Task->AimValues = InAimValues;

	return Task;
}

void UAbilityTask_AimSkill::Activate()
{
	// 최초 프레임을 기다리지 않고
	// 조준 시작 즉시 결과를 계산한다.
	UpdateAim();
}

void UAbilityTask_AimSkill::TickTask(float DeltaTime)
{
	Super::TickTask(DeltaTime);

	// 이미 종료되었거나 입력 이벤트를 처리 중인 경우
	// 추가 조준 계산을 수행하지 않는다.
	if (!IsActive() || bProcessingInput)
	{
		return;
	}

	UpdateAim();
}

UAbilityTask_AimSkill::EAimUpdateResult
UAbilityTask_AimSkill::CalculateAim(FSkillAimResult& OutResult) const
{
	// 소유 Ability가 종료된 상태에서는 조준을 유지할 수 없다.
	if (!IsValid(Ability) || !Ability->IsActive())
	{
		return EAimUpdateResult::OwnerLost;
	}

	// GAS에 등록된 현재 시전자 정보를 조회한다.
	const FGameplayAbilityActorInfo* ActorInfo = Ability->GetCurrentActorInfo();

	if (!ActorInfo || !ActorInfo->AbilitySystemComponent.IsValid())
	{
		return EAimUpdateResult::OwnerLost;
	}

	ACharacter* Character = Cast<ACharacter>(ActorInfo->AvatarActor.Get());

	APlayerController* PC = ActorInfo->PlayerController.Get();

	// 캐릭터 교체, 사망 후 제거 및 Possess 변경을 방어한다.
	if (!IsValid(Character) || !IsValid(PC) || !PC->IsLocalController() || PC->GetPawn() != Character)
	{
		return EAimUpdateResult::OwnerLost;
	}

	const UCharacterMovementComponent* Movement = Character->GetCharacterMovement();

	if (!IsValid(Movement))
	{
		return EAimUpdateResult::OwnerLost;
	}

	// 기존 GA_Dodge와 동일하게 캐릭터 발 위치를 기준으로 한다.
	const FVector Feet = Movement->GetActorFeetLocation();

	if (Feet.ContainsNaN())
	{
		return EAimUpdateResult::Invalid;
	}

	// 자기 중심 원형 및 도넛형 스킬은
	// 마우스 위치를 조회할 필요가 없다.
	const bool bSelfCentered = AimValues.Origin == ESkillAimOrigin::Caster &&
		(AimValues.Shape == ESkillAimShape::Circle || AimValues.Shape == ESkillAimShape::Ring);

	FVector CursorLocation = Feet;

	if (!bSelfCentered)
	{
		FVector RayOrigin;
		FVector RayDirection;

		// 화면상의 마우스 위치를 월드 광선으로 변환한다.
		if (!PC->DeprojectMousePositionToWorld(RayOrigin, RayDirection))
		{
			return EAimUpdateResult::Invalid;
		}

		// 캐릭터 발 높이의 수평 평면에 마우스 광선을 투영한다.
		// 적이나 구조물의 높이가 조준 방향에 영향을 주지 않는다.
		if (!SkillAim::TryProjectToPlane(RayOrigin, RayDirection, Feet.Z, CursorLocation))
		{
			return EAimUpdateResult::Invalid;
		}
	}

	// 기존 조준 수학 모듈에서 방향, 사거리 제한,
	// 범위 중심 및 최종 목표 위치를 계산한다.
	if (!SkillAim::TryResolveAim(AimValues, Feet, CursorLocation, OutResult))
	{
		return EAimUpdateResult::Invalid;
	}

	return EAimUpdateResult::Valid;
}

void UAbilityTask_AimSkill::UpdateAim()
{
	if (!IsActive())
	{
		return;
	}

	FSkillAimResult Result;

	const EAimUpdateResult Status = CalculateAim(Result);

	// 시전자 또는 입력 소유자가 사라지면 조준을 취소한다.
	if (Status == EAimUpdateResult::OwnerLost)
	{
		ExternalCancel();
		return;
	}

	if (Status == EAimUpdateResult::Invalid)
	{
		// 무효 상태가 지속되는 동안 동일한 이벤트가
		// 매 프레임 반복 발생하지 않도록 한다.
		const bool bNotifyInvalid = !bHasEvaluatedAim || bHadValidAim;

		bHasEvaluatedAim = true;
		bHadValidAim = false;

		if (bNotifyInvalid && ShouldBroadcastAbilityTaskDelegates())
		{
			OnAimInvalidated.Broadcast();
		}

		return;
	}

	// 정상적인 조준 결과를 범위 표시 담당자에게 전달한다.
	bHasEvaluatedAim = true;
	bHadValidAim = true;

	if (ShouldBroadcastAbilityTaskDelegates())
	{
		OnAimUpdated.Broadcast(Result);
	}
}

void UAbilityTask_AimSkill::ExternalConfirm(bool bEndTask)
{
	// 종료된 Task 및 중복 확정 요청을 차단한다.
	if (!IsActive() || bProcessingInput)
	{
		return;
	}

	FSkillAimResult Result;

	// 마지막 Tick의 조준 결과를 그대로 사용하지 않고
	// 실제 클릭 시점의 최신 위치를 다시 계산한다.
	const EAimUpdateResult Status = CalculateAim(Result);

	if (Status == EAimUpdateResult::OwnerLost)
	{
		ExternalCancel();
		return;
	}

	TGuardValue<bool> InputGuard(bProcessingInput, true);

	// 유효하지 않은 위치에서는 발사를 확정하지 않는다.
	// 조준 상태는 유지하여 다시 위치를 지정할 수 있도록 한다.
	if (Status == EAimUpdateResult::Invalid)
	{
		const bool bNotifyInvalid = !bHasEvaluatedAim || bHadValidAim;

		bHasEvaluatedAim = true;
		bHadValidAim = false;

		if (bNotifyInvalid && ShouldBroadcastAbilityTaskDelegates())
		{
			OnAimInvalidated.Broadcast();
		}

		return;
	}

	bHasEvaluatedAim = true;
	bHadValidAim = true;

	// 최종 확정된 조준 결과를 소유 Ability에 전달한다.
	if (ShouldBroadcastAbilityTaskDelegates())
	{
		OnAimConfirmed.Broadcast(Result);
	}

	// 이벤트 수신 과정에서 Ability가 종료될 수 있으므로
	// Task가 여전히 활성 상태인지 다시 확인한다.
	if (IsActive())
	{
		Super::ExternalConfirm(bEndTask);
	}
}

void UAbilityTask_AimSkill::ExternalCancel()
{
	// 이미 종료된 Task 또는 중복 취소 요청은 무시한다.
	if (!IsActive() || bProcessingInput)
	{
		return;
	}

	TGuardValue<bool> InputGuard(bProcessingInput, true);

	// 소유 Ability가 활성화된 상태에서만 취소 이벤트를 전달한다.
	if (ShouldBroadcastAbilityTaskDelegates())
	{
		OnAimCancelled.Broadcast();
	}

	// 취소 이벤트 처리 중 Ability가 먼저 종료될 수 있다.
	if (IsActive())
	{
		Super::ExternalCancel();
	}
}

void UAbilityTask_AimSkill::OnDestroy(bool bInOwnerFinished)
{
	// Task 종료 이후 기존 수신자에게 이벤트가 전달되지 않도록
	// 등록된 델리게이트를 모두 정리한다.
	OnAimUpdated.Clear();
	OnAimConfirmed.Clear();
	OnAimInvalidated.Clear();
	OnAimCancelled.Clear();

	// GAS의 기존 Task 종료 및 소유자 정리 처리를 수행한다.
	// 부모 클래스의 종료 처리는 마지막에 호출한다.
	Super::OnDestroy(bInOwnerFinished);
}