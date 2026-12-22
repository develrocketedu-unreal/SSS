// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Optional.h"
#include "ProjectYakuzaPlayerController.generated.h"

class UEnhancedInputComponent;
class UEnhancedInputLocalPlayerSubsystem;
class UInputAction;
class UInputMappingContext;
class UPathFollowingComponent;
struct FInputActionValue;

/** Player controller for top-down click-to-move. */
UCLASS(abstract)
class AProjectYakuzaPlayerController : public APlayerController
{
	GENERATED_BODY()

protected:
	virtual void SetupInputComponent() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	// move input functions
	void OnMoveStarted();
	void Move(const FInputActionValue& Value);
	void SmoothPathSteering(UPathFollowingComponent* PathFollowing, FVector& MoveInput);
	void RemoveMovementInput();

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputMappingContext> DefaultMappingContext;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> MoveAction;

	TWeakObjectPtr<UEnhancedInputComponent> MovementInputComponent;
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> MovementInputSubsystem;
	uint32 MovementStartBindingHandle = 0;
	uint32 MovementBindingHandle = 0;
	double NextMoveUpdateTime = 0.0;
	TOptional<double> PathSteeringYaw;
	bool bSmoothPathTurn = false;
};


