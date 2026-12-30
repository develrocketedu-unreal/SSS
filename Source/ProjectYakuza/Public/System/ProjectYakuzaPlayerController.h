// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Optional.h"
#include "ProjectYakuzaPlayerController.generated.h"

class UPlayerVitalsWidget;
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

public:
	AProjectYakuzaPlayerController();

protected:
	virtual void BeginPlay() override;

	// 캐릭터 교체는 위젯이 처리하고 레벨 이동 시 컨트롤러가 정리한다.
	UPROPERTY(Transient)
	TObjectPtr<UPlayerVitalsWidget> PlayerVitals;

	UPROPERTY(EditDefaultsOnly, Category="UI")
	TSubclassOf<UPlayerVitalsWidget> VitalsWidgetClass;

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

	/** 우클릭을 유지하는 동안 경로 요청 사이의 최소 시간. 0이면 매 입력마다 검사한다. */
	UPROPERTY(EditDefaultsOnly, Category="Movement|Path Following", meta=(ClampMin="0", Units="s"))
	double MoveUpdateIntervalSeconds = 0.10;

	UPROPERTY(EditDefaultsOnly, Category="Movement|Path Following", meta=(ClampMin="0", Units="cm"))
	double MoveDestinationToleranceCm = 10.0;

	/** 경로 교체 시 회전 방향을 부드럽게 바꾸는 시간 상수. 0이면 즉시 전환한다. */
	UPROPERTY(EditDefaultsOnly, Category="Movement|Path Following", meta=(ClampMin="0", Units="s"))
	double PathTurnSmoothingSeconds = 0.14;

	UPROPERTY(EditDefaultsOnly, Category="Movement|Path Following", meta=(ClampMin="0", ClampMax="180", Units="deg"))
	double PathTurnToleranceDegrees = 1.0;

	TWeakObjectPtr<UEnhancedInputComponent> MovementInputComponent;
	TWeakObjectPtr<UEnhancedInputLocalPlayerSubsystem> MovementInputSubsystem;
	uint32 MovementStartBindingHandle = 0;
	uint32 MovementBindingHandle = 0;
	double NextMoveUpdateTime = 0.0;
	TOptional<double> PathSteeringYaw;
	bool bSmoothPathTurn = false;
};


