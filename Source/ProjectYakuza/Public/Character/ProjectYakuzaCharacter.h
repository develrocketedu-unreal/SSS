// Copyright Epic Games, Inc. All Rights Reserved.
// Use of this file is governed by the Unreal Engine End User License Agreement in LICENSE.txt (https://www.unrealengine.com/eula), unless a custom license from Epic governs your use.

#pragma once

#include "CoreMinimal.h"
#include "Character/BaseCharacter.h"
#include "ProjectYakuzaCharacter.generated.h"

class UCameraComponent;
class UGameplayEffect;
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
	AProjectYakuzaCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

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

	bool CanReceiveEnemyDamage() const;
	void ReceiveEnemyDamage(float Damage);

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
	friend class UGA_Dodge;
	void CancelDodge();
	// 회피 속도가 블렌드 스페이스에 들어가지 않도록 시작 직전의 두 입력만 보존한다.
	TOptional<FVector2f> DodgeAnimationInput;

	UPROPERTY(EditDefaultsOnly, Category="Combat|Damage")
	TSubclassOf<UGameplayEffect> EnemyDamageEffectClass;

	mutable bool bWarnedInvalidDamageEffect = false;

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

	void UpdateCombatRotation();
	void EnterCombatRotation();
	void RestoreMovementRotation();

	bool bCombatRotationActive = false;

	bool bSavedOrientRotationToMovement = true;
	bool bSavedUseControllerDesiredRotation = false;
	bool bSavedUseControllerRotationYaw = false;
};

