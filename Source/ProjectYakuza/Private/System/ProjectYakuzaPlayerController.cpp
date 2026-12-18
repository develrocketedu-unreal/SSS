// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#include "System/ProjectYakuzaPlayerController.h"

#include "Engine/LocalPlayer.h"
#include "EnhancedInputComponent.h"
#include "EnhancedInputSubsystems.h"
#include "GameFramework/Pawn.h"
#include "InputAction.h"
#include "InputActionValue.h"
#include "InputMappingContext.h"
#include "Math/RotationMatrix.h"
#include "ProjectYakuza.h"
#include "AbilitySystemInterface.h"
#include "AbilitySystemComponent.h"
#include "AbilitySystem/ProjectGameplayTags.h"

void AProjectYakuzaPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	RemoveMovementInput();

	if (!IsLocalPlayerController())
	{
		return;
	}

	UEnhancedInputComponent* EnhancedInput = Cast<UEnhancedInputComponent>(InputComponent);
	UEnhancedInputLocalPlayerSubsystem* InputSubsystem = ULocalPlayer::GetSubsystem<UEnhancedInputLocalPlayerSubsystem>(GetLocalPlayer());
	
	if (!EnhancedInput || !InputSubsystem)
	{
		UE_LOG(LogProjectYakuza, Error, TEXT("'%s' requires an Enhanced Input component and a local player subsystem for movement."), *GetNameSafe(this));
		return;
	}

	if (!DefaultMappingContext || !MoveAction || MoveAction->ValueType != EInputActionValueType::Axis2D)
	{
		UE_LOG(LogProjectYakuza, Error, TEXT("Set Default Mapping Context and an Axis2D Move Action in the Class Defaults of '%s'."), *GetNameSafe(GetClass()));
		return;
	}

	MovementInputComponent = EnhancedInput;
	MovementBindingHandle = EnhancedInput->BindAction(
		MoveAction, ETriggerEvent::Triggered, this, &AProjectYakuzaPlayerController::Move).GetHandle();

	if (!InputSubsystem->HasMappingContext(DefaultMappingContext))
	{
		InputSubsystem->AddMappingContext(DefaultMappingContext, 0);
		MovementInputSubsystem = InputSubsystem;
	}
}

void AProjectYakuzaPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	RemoveMovementInput();
	Super::EndPlay(EndPlayReason);
}

void AProjectYakuzaPlayerController::Move(const FInputActionValue& Value)
{
	APawn* ControlledPawn = GetPawn();
	if (!ControlledPawn)
	{
		return;
	}

	const FVector2D Axis = Value.Get<FVector2D>();
	FVector ViewLocation;
	FRotator ViewRotation;
	GetPlayerViewPoint(ViewLocation, ViewRotation);

	// Keep movement horizontal even when the top-down camera is pitched.
	const FRotationMatrix ViewYaw(FRotator(0.0, ViewRotation.Yaw, 0.0));
	const FVector CameraRelativeInput = FVector(Axis.Y, Axis.X, 0.0).GetClampedToMaxSize(1.0);
	ControlledPawn->AddMovementInput(ViewYaw.TransformVector(CameraRelativeInput));
}

void AProjectYakuzaPlayerController::RemoveMovementInput()
{
	if (UEnhancedInputComponent* EnhancedInput = MovementInputComponent.Get())
	{
		EnhancedInput->RemoveBindingByHandle(MovementBindingHandle);
	}

	if (UEnhancedInputLocalPlayerSubsystem* InputSubsystem = MovementInputSubsystem.Get())
	{
		InputSubsystem->RemoveMappingContext(DefaultMappingContext);
	}

	MovementInputComponent.Reset();
	MovementInputSubsystem.Reset();
}

void AProjectYakuzaPlayerController::Fire()
{
}
