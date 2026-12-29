#pragma once

#include "AbilitySystemInterface.h"
#include "GameFramework/Character.h"
#include "Templates/SubclassOf.h"
#include "BaseCharacter.generated.h"

class UAbilitySystemComponent;
class UBaseAttributeSet;
class UGameplayAbility;

UCLASS(Abstract)
class PROJECTYAKUZA_API ABaseCharacter : public ACharacter, public IAbilitySystemInterface
{
	GENERATED_BODY()

public:
	// 파생 캐릭터가 기본 이동 컴포넌트의 이름을 유지하면서 구현 클래스만 교체할 수 있게 전달한다.
	ABaseCharacter(const FObjectInitializer& ObjectInitializer = FObjectInitializer::Get());

	virtual UAbilitySystemComponent* GetAbilitySystemComponent() const override;

	UFUNCTION(BlueprintPure, Category = "Ability System")
	UBaseAttributeSet* GetBaseAttributeSet() const;

protected:
	virtual void BeginPlay() override;
	virtual void NotifyControllerChanged() override;

private:
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ability System", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UAbilitySystemComponent> AbilitySystemComponent;

	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Ability System", meta = (AllowPrivateAccess = "true"))
	TObjectPtr<UBaseAttributeSet> BaseAttributeSet;

	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "Ability System|Startup", meta = (AllowPrivateAccess = "true"))
	TArray<TSubclassOf<UGameplayAbility>> StartupAbilities;
};
