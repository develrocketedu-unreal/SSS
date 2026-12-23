// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "CoreMinimal.h"
#include "Character/BaseCharacter.h"
#include "ProjectYakuzaCharacter.generated.h"

class UCameraComponent;
class USpringArmComponent;
class UTargetingComponent;

/**
 *  A controllable top-down perspective character
 */
UCLASS(abstract)
class AProjectYakuzaCharacter : public ABaseCharacter
{
	GENERATED_BODY()

public:
	/** Constructor */
	AProjectYakuzaCharacter();

	/** Initialization */
	virtual void BeginPlay() override;

	/** Update */
	virtual void Tick(float DeltaSeconds) override;

	/** Returns the camera component **/
	UCameraComponent* GetTopDownCameraComponent() const { return TopDownCameraComponent.Get(); }

	/** Returns the Camera Boom component **/
	USpringArmComponent* GetCameraBoom() const { return CameraBoom.Get(); }
	
	UFUNCTION(BlueprintCallable, Category = "Combat")
	bool StartAutoAttack();

	UFUNCTION(BlueprintCallable, Category = "Combat")
	void StopAutoAttack();

	virtual void NotifyControllerChanged() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
	UTargetingComponent* GetTargetingComponent() const
	{
		return TargetingComponent.Get();
	}

	UFUNCTION(BlueprintPure, Category = "Combat|Animation")
	AActor* GetCombatTarget() const;

	UFUNCTION(BlueprintPure, Category = "Combat|Animation")
	bool IsCombatAiming() const;

	UFUNCTION(BlueprintPure, Category = "Combat|Animation")
	float GetCombatMoveSpeed() const;

	UFUNCTION(BlueprintPure, Category = "Combat|Animation")
	float GetCombatMoveDirection() const;

	UFUNCTION(BlueprintPure, Category = "Combat|Animation")
	float GetCombatAimYawOffset() const;
	
private:
	/** Top down camera */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UCameraComponent> TopDownCameraComponent;

	/** Camera boom positioning the camera above the character */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<USpringArmComponent> CameraBoom;
	
	UPROPERTY(EditDefaultsOnly, Category = "Combat|Test")
	bool bAutoStartAttackForTesting = false;

	bool bAutoAttackReady = false;

	void TryStartTestAutoAttack();
	
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Components", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UTargetingComponent> TargetingComponent;

	UPROPERTY(EditDefaultsOnly, Category = "Combat|Rotation", meta = (ClampMin = "1.0"))
	float CombatRotationSpeed = 720.0f;

	void UpdateCombatRotation(float DeltaSeconds);
	void EnterCombatRotation();
	void RestoreMovementRotation();

	bool bCombatRotationActive = false;

	bool bSavedOrientRotationToMovement = true;
	bool bSavedUseControllerDesiredRotation = false;
	bool bSavedUseControllerRotationYaw = false;
};

