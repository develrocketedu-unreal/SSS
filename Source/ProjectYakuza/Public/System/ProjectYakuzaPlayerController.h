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
	void Dodge();
	uint32 DodgeBindingHandle = 0;

	UPROPERTY(EditDefaultsOnly, Category = "Input")
	TObjectPtr<UInputAction> DodgeAction;

	// 액티브 스킬 입력 액션.
	// 실제 장착 스킬은 GrowthComponent의 슬롯 상태에 따라 결정된다.
	UPROPERTY(EditDefaultsOnly, Category = "Input|Active Skills")
	TObjectPtr<UInputAction> SkillQAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Active Skills")
	TObjectPtr<UInputAction> SkillWAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Active Skills")
	TObjectPtr<UInputAction> SkillEAction;

	UPROPERTY(EditDefaultsOnly, Category = "Input|Active Skills")
	TObjectPtr<UInputAction> SkillRAction;

	// 현재 조준 중인 액티브 스킬의 확정 입력.
	// 기존 기본 공격 및 이동 액션과 독립적으로 설정한다.
	UPROPERTY(EditDefaultsOnly, Category = "Input|Active Skills")
	TObjectPtr<UInputAction> SkillConfirmAction;

	// QWER 4개와 조준 확정 입력 1개의 바인딩을 보관한다.
	TArray<uint32, TInlineAllocator<5>> ActiveSkillBindingHandles;

	// 입력된 슬롯 인덱스를 성장 시스템에 전달한다.
	void OnActiveSkillPressed(int32 SlotIndex);

	// 좌클릭 입력을 현재 조준 중인 스킬에 전달한다.
	void OnSkillConfirmPressed();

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


