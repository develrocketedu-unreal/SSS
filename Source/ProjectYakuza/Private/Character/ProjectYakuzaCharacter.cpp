// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "Character/ProjectYakuzaCharacter.h"
#include "Character/YakuzaPlayerMovementComponent.h"
#include "Character/EnemyCharacter.h"
#include "UObject/ConstructorHelpers.h"
#include "Camera/CameraComponent.h"
#include "Components/DecalComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/SpringArmComponent.h"
#include "Materials/Material.h"
#include "Engine/World.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ProjectGameplayTags.h"
#include "Combat/Targeting/TargetingComponent.h"

AProjectYakuzaCharacter::AProjectYakuzaCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer.SetDefaultSubobjectClass<UYakuzaPlayerMovementComponent>(CharacterMovementComponentName))
{
	// Set size for player capsule
	GetCapsuleComponent()->InitCapsuleSize(42.f, 96.0f);

	// Don't rotate character to camera direction
	bUseControllerRotationPitch = false;
	bUseControllerRotationYaw = false;
	bUseControllerRotationRoll = false;

	// Configure character movement
	GetCharacterMovement()->bOrientRotationToMovement = true;
	GetCharacterMovement()->RotationRate = FRotator(0.f, 640.f, 0.f);
	GetCharacterMovement()->bConstrainToPlane = true;
	GetCharacterMovement()->bSnapToPlaneAtStart = true;

	// Create the camera boom component
	CameraBoom = CreateDefaultSubobject<USpringArmComponent>(TEXT("CameraBoom"));

	CameraBoom->SetupAttachment(RootComponent);
	CameraBoom->SetUsingAbsoluteRotation(true);
	CameraBoom->TargetArmLength = 800.f;
	CameraBoom->SetRelativeRotation(FRotator(-60.f, 0.f, 0.f));
	CameraBoom->bDoCollisionTest = false;

	// Create the camera component
	TopDownCameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("TopDownCamera"));

	TopDownCameraComponent->SetupAttachment(CameraBoom, USpringArmComponent::SocketName);
	TopDownCameraComponent->bUsePawnControlRotation = false;
	
	// Create the targeting component
	TargetingComponent = CreateDefaultSubobject<UTargetingComponent>(TEXT("TargetingComponent"));

	// Activate ticking in order to update the cursor every frame.
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

void AProjectYakuzaCharacter::BeginPlay()
{
	// 타이머나 발사 직전 재탐색으로 대상이 바뀌면 다음 Tick을 기다리지 않는다.
	TargetingComponent->OnTargetAcquired().AddUObject(this, &AProjectYakuzaCharacter::UpdateCombatRotation);

	Super::BeginPlay();

	bAutoAttackReady = true;
	TryStartTestAutoAttack();
}

void AProjectYakuzaCharacter::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	UpdateCombatRotation();
}

bool AProjectYakuzaCharacter::StartAutoAttack()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
	
	if (!bAutoAttackReady
		|| !IsValid(ASC)
		|| !GetController()
		|| !IsLocallyControlled())
	{
		return false;
	}
	
	FGameplayTagContainer AbilityTags;
	AbilityTags.AddTag(ProjectGameplayTags::Ability_Attack_BasicFire);
	
	return ASC->TryActivateAbilitiesByTag(AbilityTags, false);
}

void AProjectYakuzaCharacter::StopAutoAttack()
{
	UAbilitySystemComponent* ASC = GetAbilitySystemComponent();
	
	if (IsValid(ASC))
	{
		FGameplayTagContainer AbilityTags;
		AbilityTags.AddTag(ProjectGameplayTags::Ability_Attack_BasicFire);

		ASC->CancelAbilities(&AbilityTags);
	}

	RestoreMovementRotation();
}

void AProjectYakuzaCharacter::NotifyControllerChanged()
{
	Super::NotifyControllerChanged();
	
	if (!GetController() || !IsLocallyControlled())
	{
		StopAutoAttack();

		return;
	}

	TryStartTestAutoAttack();
}

void AProjectYakuzaCharacter::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	TargetingComponent->OnTargetAcquired().RemoveAll(this);
	bAutoAttackReady = false;

	StopAutoAttack();
	
	Super::EndPlay(EndPlayReason);
}

// 기존 BP의 Actor 조회를 유지한다. Mass까지 포함한 조준 여부는 IsCombatAiming에서 판단한다.
AActor* AProjectYakuzaCharacter::GetCombatTarget() const
{
	return TargetingComponent ? TargetingComponent->GetCurrentTarget() : nullptr;
}

bool AProjectYakuzaCharacter::IsCombatAiming() const
{
	FVector Point;
	return TargetingComponent && TargetingComponent->GetTargetLocation(Point);
}

float AProjectYakuzaCharacter::GetCombatMoveSpeed() const
{
	return static_cast<float>(GetVelocity().Size2D());
}

float AProjectYakuzaCharacter::GetCombatMoveDirection() const
{
	const FVector Velocity = GetVelocity();

	if (Velocity.SizeSquared2D() <= FMath::Square(1.0))
	{
		return 0.0f;
	}

	const FRotator FacingRotation(0.0f, GetActorRotation().Yaw, 0.0f);
	const FVector LocalVelocity = FacingRotation.UnrotateVector(Velocity);
	
	const double Direction = FMath::RadiansToDegrees(FMath::Atan2(LocalVelocity.Y, LocalVelocity.X));

	return static_cast<float>(Direction);
}

float AProjectYakuzaCharacter::GetCombatAimYawOffset() const
{
	FVector Point;
	if (!TargetingComponent || !TargetingComponent->GetTargetLocation(Point))
	{
		return 0.0f;
	}

	const FVector Direction = (Point - GetActorLocation()).GetSafeNormal2D();

	if (Direction.IsNearlyZero())
	{
		return 0.0f;
	}

	const double ActorYaw = GetActorRotation().Yaw;
	const double TargetYaw = Direction.Rotation().Yaw;

	return static_cast<float>(FMath::FindDeltaAngleDegrees(ActorYaw, TargetYaw));
}

void AProjectYakuzaCharacter::TryStartTestAutoAttack()
{
	if (bAutoStartAttackForTesting && bAutoAttackReady && GetController() && IsLocallyControlled())
	{
		StartAutoAttack();
	}
}

void AProjectYakuzaCharacter::UpdateCombatRotation()
{
	FVector Point;
	if (!TargetingComponent || !TargetingComponent->GetTargetLocation(Point))
	{
		RestoreMovementRotation();

		return;
	}

	const FVector AimDirection = (Point - GetActorLocation()).GetSafeNormal2D();

	if (AimDirection.IsNearlyZero())
	{
		return;
	}

	EnterCombatRotation();

	SetActorRotation(FRotator(0.f, AimDirection.Rotation().Yaw, 0.f));
}

void AProjectYakuzaCharacter::EnterCombatRotation()
{
	if (bCombatRotationActive)
	{
		return;
	}

	UCharacterMovementComponent* Movement = GetCharacterMovement();

	if (!Movement)
	{
		return;
	}

	bSavedOrientRotationToMovement = Movement->bOrientRotationToMovement;
	bSavedUseControllerDesiredRotation = Movement->bUseControllerDesiredRotation;
	bSavedUseControllerRotationYaw = bUseControllerRotationYaw;

	Movement->bOrientRotationToMovement = false;
	Movement->bUseControllerDesiredRotation = false;

	bUseControllerRotationYaw = false;
	bCombatRotationActive = true;
}

void AProjectYakuzaCharacter::RestoreMovementRotation()
{
	if (!bCombatRotationActive)
	{
		return;
	}

	UCharacterMovementComponent* Movement = GetCharacterMovement();

	if (Movement)
	{
		Movement->bOrientRotationToMovement = bSavedOrientRotationToMovement;
		Movement->bUseControllerDesiredRotation = bSavedUseControllerDesiredRotation;
	}

	bUseControllerRotationYaw = bSavedUseControllerRotationYaw;
	bCombatRotationActive = false;
}
