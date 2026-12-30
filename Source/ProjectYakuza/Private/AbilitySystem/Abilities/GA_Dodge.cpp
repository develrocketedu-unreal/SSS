#include "AbilitySystem/Abilities/GA_Dodge.h"

#include "Abilities/Tasks/AbilityTask_ApplyRootMotionConstantForce.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "AbilitySystem/ProjectGameplayTags.h"
#include "Character/ProjectYakuzaCharacter.h"
#include "Combat/Enemy/EnemyRank.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/RootMotionSource.h"
#include "ProjectYakuza.h"

UGA_Dodge::UGA_Dodge()
{
	InstancingPolicy = EGameplayAbilityInstancingPolicy::InstancedPerActor;
	NetExecutionPolicy = EGameplayAbilityNetExecutionPolicy::LocalOnly;
	SetAssetTags(FGameplayTagContainer(ProjectGameplayTags::Ability_Dodge));
	ActivationOwnedTags.AddTag(ProjectGameplayTags::State_Dodging);
	ActivationOwnedTags.AddTag(ProjectGameplayTags::State_Invulnerable);
	ActivationBlockedTags.AddTag(ProjectGameplayTags::State_Dodging);
	ActivationBlockedTags.AddTag(ProjectGameplayTags::State_Dead);
	ActivationBlockedTags.AddTag(ProjectGameplayTags::State_Stunned);
}

void UGA_Dodge::ActivateAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, const FGameplayEventData* TriggerEventData)
{
	AProjectYakuzaCharacter* Character = Cast<AProjectYakuzaCharacter>(ActorInfo->AvatarActor.Get());
	APlayerController* PC = ActorInfo->PlayerController.Get();
	FVector Origin, Ray;
	if (!Character || !PC || PC->GetPawn() != Character || PC->IsMoveInputIgnored()
		|| Character->GetBaseAttributeSet()->GetHealth() <= 0.f
		|| !Character->GetCharacterMovement()->IsMovingOnGround()
		|| !PC->DeprojectMousePositionToWorld(Origin, Ray) || FMath::IsNearlyZero(Ray.Z))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}

	// 발 높이의 평면에 한 번만 투영해 적이나 벽의 높이가 입력 방향에 영향을 주지 않게 한다.
	const FVector Feet = Character->GetCharacterMovement()->GetActorFeetLocation();
	const double T = (Feet.Z - Origin.Z) / Ray.Z;
	const FVector Direction = (Origin + T * Ray - Feet).GetSafeNormal2D();
	const FGameplayTagContainer* CooldownTags = GetCooldownTags();
	if (!FMath::IsFinite(Distance) || Distance <= 0.f || !FMath::IsFinite(Duration) || Duration <= 0.f
		|| !CooldownTags || !CooldownTags->HasTagExact(ProjectGameplayTags::Cooldown_Dodge))
	{
		UE_LOG(LogProjectYakuza, Error, TEXT("%s requires positive distance, duration and a Cooldown.Dodge effect."), *GetName());
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}
	if (T <= 0. || Direction.IsNearlyZero() || !CommitAbility(Handle, ActorInfo, ActivationInfo))
	{
		EndAbility(Handle, ActorInfo, ActivationInfo, false, true);
		return;
	}

	// 이동 취소가 속도를 초기화하기 전에 기존 모션을 보존한다.
	Character->DodgeAnimationInput.Emplace(Character->GetCombatMoveSpeed(), Character->GetCombatMoveDirection());
	PC->StopMovement();
	Character->ConsumeMovementInputVector();
	// Pawn 채널 전체를 끄지 않고 플레이어 이동 쿼리에서 일반 적만 제외한다.
	UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
	const auto Mask = Capsule->GetMoveIgnoreMask();
	bAddedPassMask = (Mask & EnemyCollision::DodgePassMask) == 0;
	Capsule->SetMoveIgnoreMask(Mask | EnemyCollision::DodgePassMask);

	static const FName ForceName(TEXT("PlayerDodge"));
	auto* Task = UAbilityTask_ApplyRootMotionConstantForce::ApplyRootMotionConstantForce(
		this, ForceName, Direction, Distance / Duration, Duration, false, nullptr,
		ERootMotionFinishVelocityMode::SetVelocity, FVector::ZeroVector, 0.f, true);
	// ConstantForce는 기본적으로 마지막 프레임 전체를 이동한다. 짧은 회피는 남은 시간만 사용한다.
	if (const TSharedPtr<FRootMotionSource> Force = Character->GetCharacterMovement()->GetRootMotionSource(ForceName))
	{
		Force->Settings.UnSetFlag(ERootMotionSourceSettingsFlags::DisablePartialEndTick);
	}
	if (Afterimages.Material && Afterimages.Count > 0 && Character->GetNetMode() != NM_DedicatedServer)
	{
		ActiveTrail = NewObject<UDodgeTrailComponent>(Character);
		ActiveTrail->RegisterComponent();
		ActiveTrail->StartTrail(Character->GetMesh(), Afterimages, Distance);
	}
	Task->OnFinish.AddDynamic(this, &UGA_Dodge::FinishDodge);
	Task->ReadyForActivation();
}

void UGA_Dodge::FinishDodge()
{
	EndAbility(CurrentSpecHandle, CurrentActorInfo, CurrentActivationInfo, false, false);
}

void UGA_Dodge::EndAbility(FGameplayAbilitySpecHandle Handle, const FGameplayAbilityActorInfo* ActorInfo,
	FGameplayAbilityActivationInfo ActivationInfo, bool bReplicateEndAbility, bool bWasCancelled)
{
	if (ActiveTrail.IsValid())
	{
		ActiveTrail->StopTrail();
		ActiveTrail.Reset();
	}
	if (AProjectYakuzaCharacter* Character = Cast<AProjectYakuzaCharacter>(ActorInfo->AvatarActor.Get()))
	{
		if (bAddedPassMask)
		{
			UCapsuleComponent* Capsule = Character->GetCapsuleComponent();
			Capsule->SetMoveIgnoreMask(Capsule->GetMoveIgnoreMask() & ~EnemyCollision::DodgePassMask);
			bAddedPassMask = false;
		}
		if (Character->DodgeAnimationInput.IsSet())
		{
			// 엔진의 종료 속도 적용은 다음 이동 틱이므로 이번 프레임의 AnimBP에도 잔여 속도를 노출하지 않는다.
			UCharacterMovementComponent* Movement = Character->GetCharacterMovement();
			Movement->Velocity.X = 0.;
			Movement->Velocity.Y = 0.;
			Character->DodgeAnimationInput.Reset();
		}
	}
	Super::EndAbility(Handle, ActorInfo, ActivationInfo, bReplicateEndAbility, bWasCancelled);
}
