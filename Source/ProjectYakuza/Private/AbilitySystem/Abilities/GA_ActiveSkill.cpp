// Fill out your copyright notice in the Description page of Project Settings.


#include "AbilitySystem/Abilities/GA_ActiveSkill.h"

#include "AbilitySystem/ProjectGameplayTags.h"
#include "Combat/Targeting/SkillAim.h"
#include "AbilitySystemComponent.h"

#include "AbilitySystem/Tasks/AbilityTask_AimSkill.h"
#include "GameFramework/Actor.h"
#include "Kismet/GameplayStatics.h"

#include "Combat/Targeting/AimIndicator.h"
#include "System/ProjectYakuzaPlayerController.h"

UGA_ActiveSkill::UGA_ActiveSkill()
{
	// ASC마다 독립적인 Ability 인스턴스를 유지한다.
	// 조준 진행 상태 및 AbilityTask를 스킬별로 관리하기 위함이다.
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;

	// 기존 GA_Dodge와 동일하게 로컬 플레이어의
	// 마우스 입력을 사용하는 실행 정책을 적용한다.
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;

	// 조준 중 동일 Ability를 다시 활성화하여
	// 기존 조준 상태가 초기화되는 것을 방지한다.
	bRetriggerInstancedAbility = false;

	// 기존 프로젝트의 상태 태그를 재사용한다.
	// 사망 및 기절 상태에서는 신규 스킬 발동을 차단한다.
	ActivationBlockedTags.AddTag(ProjectGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ProjectGameplayTags::State_Stunned);
}

bool UGA_ActiveSkill::UsesAim() const
{
	// 조준 형태가 지정된 스킬만 범위 계산을 수행한다.
	return AimConfig.Shape != ESkillAimShape::None;
}

bool UGA_ActiveSkill::TryEvaluateAimValues(FGameplayAbilitySpecHandle Handle,
	const FGameplayAbilityActorInfo* ActorInfo, FSkillAimValues& OutValues) const
{
	// 조준이 필요하지 않은 스킬은 계산을 생략한다.
	if (!UsesAim())
	{
		return false;
	}

	// 유효하지 않은 핸들과 ActorInfo 접근을 차단한다.
	if (!Handle.IsValid() || !ActorInfo)
	{
		return false;
	}

	// 현재 Ability가 등록된 ASC를 조회한다.
	UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get();

	if (!IsValid(ASC))
	{
		return false;
	}

	// 핸들에 대응하는 실제 AbilitySpec을 조회한다.
	// 제거된 Ability는 유효한 핸들 값이 남아 있을 수 있다.
	const FGameplayAbilitySpec* Spec = ASC->FindAbilitySpecFromHandle(Handle);

	// 존재하지 않거나 제거 예정인 Ability는 사용하지 않는다.
	if (!Spec || !IsValid(Spec->Ability) || Spec->PendingRemove || Spec->RemoveAfterActivation)
	{
		return false;
	}

	// 다른 스킬의 핸들을 전달하여 해당 스킬의
	// 강화 단계가 잘못 적용되는 것을 방지한다.
	if (Spec->GetPrimaryInstance() != this)
	{
		return false;
	}

	// 이미 조회한 AbilitySpec의 강화 단계를 재사용한다.
	// GetAbilityLevel을 다시 호출하여 중복 조회하지 않는다.
	const int32 Rank = Spec->Level;

	if (Rank < 1)
	{
		return false;
	}

	// 기존 조준 수학 모듈에서 CurveTable 평가와
	// 범위 유효성 검사 및 실패 시 결과 보존을 처리한다.
	return SkillAim::TryEvaluate(AimConfig, Rank, OutValues);
}

void UGA_ActiveSkill::ActivateAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	// InstancedPerActor 정책으로 동일 인스턴스를 재사용하므로
	// 이전 실행에서 보관한 조준 상태를 초기화한다.
	ResetAimState();

	if (!ActorInfo || !ActorInfo->AvatarActor.IsValid())
	{
		FinishSkill(true);
		return;
	}

	// 조준이 필요하지 않은 스킬은 즉시 실행 절차로 진입한다.
	if (!UsesAim())
	{
		const AActor* Avatar = ActorInfo->AvatarActor.Get();

		FSkillAimResult Result{};

		Result.CasterLocation = Avatar->GetActorLocation();
		Result.Origin = Result.CasterLocation;
		Result.TargetLocation = Result.CasterLocation;
		Result.Direction = Avatar->GetActorForwardVector();

		ResolveSkill(Result);
		return;
	}

	// 현재 AbilitySpec의 강화 단계에 맞는 조준 수치를 평가한다.
	FSkillAimValues AimValues{};

	if (!TryEvaluateAimValues(Handle, ActorInfo, AimValues))
	{
		FinishSkill(true);
		return;
	}

	// 기존 실시간 조준 Task를 생성한다.
	UAbilityTask_AimSkill* Task = UAbilityTask_AimSkill::CreateAimTask(this, AimValues);

	if (!IsValid(Task))
	{
		FinishSkill(true);
		return;
	}

	AimTask = Task;

	// 최초 활성화 시점부터 이벤트를 받을 수 있도록
	// Task 실행 전에 모든 델리게이트를 연결한다.
	Task->OnAimUpdated.AddUObject(this, &UGA_ActiveSkill::HandleAimUpdated);

	Task->OnAimInvalidated.AddUObject(this, &UGA_ActiveSkill::HandleAimInvalidated);

	Task->OnAimConfirmed.AddUObject(this, &UGA_ActiveSkill::HandleAimConfirmed);

	Task->OnAimCancelled.AddUObject(this, &UGA_ActiveSkill::HandleAimCancelled);

	// 최초 Task 실행에서 발생하는 조준 결과를 놓치지 않도록
	// 활성화 전에 표시 요청을 시작한다.
	BeginAimIndicator(ActorInfo, AimValues);

	// GAS의 기존 Task 활성화 절차를 사용한다.
	Task->ReadyForActivation();

	// 최초 조준 계산 도중 Ability가 종료된 경우를 방어한다.
	if (!IsActive() && IsValid(Task) && Task->IsActive())
	{
		Task->EndTask();
	}
}

bool UGA_ActiveSkill::IsAiming() const
{
	// Ability와 Task가 모두 실행 중인 경우에만
	// 외부 입력을 통한 조준 제어를 허용한다.
	return IsActive() && !bResolvingSkill && AimTask.IsValid() && AimTask->IsActive();
}

void UGA_ActiveSkill::ConfirmAim()
{
	if (!IsAiming())
	{
		return;
	}

	// 마지막 Tick 결과에 의존하지 않고
	// 클릭 시점의 최신 커서 위치를 다시 계산한다.
	AimTask->ExternalConfirm(true);
}

void UGA_ActiveSkill::CancelAim()
{
	if (!IsAiming())
	{
		return;
	}

	// 기존 Task의 취소 이벤트를 통해 종료 절차를 진행한다.
	AimTask->ExternalCancel();
}

bool UGA_ActiveSkill::TryGetAimPreview(FSkillAimResult& OutResult) const
{
	// 유효한 조준 결과가 없는 경우 기존 출력값을 유지한다.
	if (!IsAiming() || !bHasValidAim)
	{
		return false;
	}

	OutResult = CachedAimResult;

	return true;
}

void UGA_ActiveSkill::HandleAimUpdated(const FSkillAimResult& AimResult)
{
	if (!IsAiming())
	{
		return;
	}

	// 기존 스킬 미리보기 조회 기능을 유지한다.
	CachedAimResult = AimResult;
	bHasValidAim = true;

	// 조준 Task가 계산한 결과를 표시 Actor에 전달한다.
	// 별도의 커서 추적이나 범위 계산은 수행하지 않는다.
	if (AAimIndicator* Indicator = AimIndicator.Get())
	{
		Indicator->UpdateAim(AimRequestId, AimResult);
	}
}

void UGA_ActiveSkill::HandleAimInvalidated()
{
	// 이전 정상 위치가 계속 표시되지 않도록 무효화한다.
	// 조준 자체는 유지한다.
	bHasValidAim = false;

	// 마지막 정상 위치에 범위가 남아 있지 않도록 숨긴다.
	// 표시 요청 자체는 유지하므로 정상 좌표가 들어오면 복구된다.
	if (AAimIndicator* Indicator = AimIndicator.Get())
	{
		Indicator->InvalidateAim(AimRequestId);
	}
}

void UGA_ActiveSkill::HandleAimConfirmed(const FSkillAimResult& AimResult)
{
	if (!IsAiming())
	{
		return;
	}

	// Task가 클릭 시점에 다시 계산한 결과로 스킬을 실행한다.
	ResolveSkill(AimResult);
}

void UGA_ActiveSkill::HandleAimCancelled()
{
	if (!IsActive() || bResolvingSkill)
	{
		return;
	}

	// 비용 및 쿨다운을 적용하지 않고 종료한다.
	FinishSkill(true);
}

void UGA_ActiveSkill::ResolveSkill(const FSkillAimResult& AimResult)
{
	// 중복 입력 및 이벤트 재진입에 의한 중복 발동을 차단한다.
	if (!IsActive() || bResolvingSkill)
	{
		return;
	}

	bResolvingSkill = true;

	const FGameplayAbilityActorInfo* ActorInfo = GetCurrentActorInfo();

	if (!ActorInfo || !ActorInfo->AvatarActor.IsValid())
	{
		FinishSkill(true);
		return;
	}

	UAbilitySystemComponent* ASC = ActorInfo->AbilitySystemComponent.Get();

	if (!IsValid(ASC))
	{
		FinishSkill(true);
		return;
	}

	// 조준을 시작한 이후 사망하거나 기절했을 수 있으므로
	// 실제 스킬 발동 직전에 상태를 다시 검사한다.
	if (ASC->HasAnyMatchingGameplayTags(ActivationBlockedTags) || UGameplayStatics::IsGamePaused(this))
	{
		FinishSkill(true);
		return;
	}

	// 개별 스킬의 필수 데이터 및 실행 가능 여부를 확인한다.
	if (!CanExecuteSkill(AimResult))
	{
		FinishSkill(true);
		return;
	}

	// 기존 GAS의 비용 및 쿨다운 검사와 적용 기능을 사용한다.
	if (!CommitAbility(CurrentSpecHandle, ActorInfo, CurrentActivationInfo))
	{
		FinishSkill(true);
		return;
	}

	// 비용 또는 쿨다운 적용 과정에서 외부 이벤트에 의해
	// Ability가 종료되었을 가능성을 확인한다.
	if (!IsActive())
	{
		return;
	}

	// 개별 액티브 스킬의 실제 효과를 실행한다.
	ExecuteSkill(AimResult);

	// 현재 단계에서는 단발성 스킬 실행을 기준으로 종료한다.
	if (IsActive())
	{
		FinishSkill(false);
	}
}

bool UGA_ActiveSkill::CanExecuteSkill(const FSkillAimResult& AimResult) const
{
	// 실제 스킬 로직이 구현되지 않은 경우
	// 비용과 쿨다운이 적용되지 않도록 기본적으로 차단한다.
	return false;
}

void UGA_ActiveSkill::ExecuteSkill(const FSkillAimResult& AimResult)
{
	// 실제 효과는 개별 액티브 스킬에서 재정의한다.
}

void UGA_ActiveSkill::FinishSkill(bool bWasCancelled)
{
	if (!IsActive())
	{
		return;
	}

	// 기존 LocalOnly 실행 정책에 맞춰 Ability를 종료한다.
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, bWasCancelled);
}

void UGA_ActiveSkill::EndAbility(const FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	const FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	// 이미 종료된 Ability에 대한 중복 종료 요청을 방어한다.
	if (!IsEndAbilityValid(Handle, ActorInfo))
	{
		return;
	}

	// 다음 실행에서 기존 조준 결과가 재사용되지 않도록 초기화한다.
	ResetAimState();

	// GAS에서 등록된 활성 AbilityTask를 정리한다.
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}

void UGA_ActiveSkill::BeginAimIndicator(const FGameplayAbilityActorInfo* ActorInfo, const FSkillAimValues& AimValues)
{
	// 이전 실행에서 남아 있을 수 있는 표시 요청을 정리한다.
	EndAimIndicator();

	if (!ActorInfo)
	{
		return;
	}

	// GAS에서 이미 관리하는 PlayerController 정보를 재사용한다.
	AProjectYakuzaPlayerController* PC = Cast<AProjectYakuzaPlayerController>(ActorInfo->PlayerController.Get());

	if (!IsValid(PC))
	{
		return;
	}

	// 다른 Pawn으로 교체된 이후 이전 Ability가
	// 새 캐릭터의 표시 Actor를 사용하는 것을 차단한다.
	if (PC->GetPawn() != ActorInfo->AvatarActor.Get())
	{
		return;
	}

	// 기존 표시 Actor를 재사용하거나 최초 요청 시 생성한다.
	AAimIndicator* Indicator = PC->GetOrCreateAimIndicator();

	if (!IsValid(Indicator))
	{
		return;
	}

	// 강화 단계 평가가 완료된 범위 수치를 그대로 전달한다.
	const FGuid RequestId = Indicator->BeginAim(EAimPurpose::Skill, AimValues);

	// 표시 요청에 성공했을 때만 참조와 식별자를 저장한다.
	if (!RequestId.IsValid())
	{
		return;
	}

	AimIndicator = Indicator;
	AimRequestId = RequestId;
}

void UGA_ActiveSkill::EndAimIndicator()
{
	// 현재 Ability가 보관한 요청 정보만 가져온다.
	AAimIndicator* Indicator = AimIndicator.Get();
	const FGuid RequestId = AimRequestId;

	// 중복 종료 및 재진입에 대비하여 먼저 초기화한다.
	AimIndicator.Reset();
	AimRequestId.Invalidate();

	if (!IsValid(Indicator) || !RequestId.IsValid())
	{
		return;
	}

	// Indicator에서 요청 식별자를 검사하므로
	// 이미 시작된 다른 스킬의 표시는 종료되지 않는다.
	Indicator->EndAim(RequestId);
}

void UGA_ActiveSkill::ResetAimState()
{
	// 현재 Ability가 시작한 표시 요청만 종료한다.
	EndAimIndicator();

	// Task 소유권은 GAS가 관리하므로 참조만 초기화한다.
	AimTask.Reset();

	// 이전 실행의 조준 결과가 재사용되지 않도록 초기화한다.
	CachedAimResult = FSkillAimResult{};

	bHasValidAim = false;
	bResolvingSkill = false;
}