#include "Character/BaseCharacter.h"

#include "Abilities/GameplayAbility.h"
#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "AbilitySystemComponent.h"
#include "GameplayAbilitySpec.h"

ABaseCharacter::ABaseCharacter(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryActorTick.bCanEverTick = false;

	AbilitySystemComponent = CreateDefaultSubobject<UAbilitySystemComponent>(TEXT("AbilitySystemComponent"));
	AbilitySystemComponent->SetIsReplicated(true);
	AbilitySystemComponent->SetReplicationMode(EGameplayEffectReplicationMode::Full);

	// The ASC discovers attribute sets owned by the character during component initialization.
	BaseAttributeSet = CreateDefaultSubobject<UBaseAttributeSet>(TEXT("BaseAttributeSet"));
}

UAbilitySystemComponent* ABaseCharacter::GetAbilitySystemComponent() const
{
	return AbilitySystemComponent;
}

UBaseAttributeSet* ABaseCharacter::GetBaseAttributeSet() const
{
	return BaseAttributeSet;
}

void ABaseCharacter::BeginPlay()
{
	if (HasAuthority())
	{
		for (const TSubclassOf<UGameplayAbility>& Ability : StartupAbilities)
		{
			if (Ability && !AbilitySystemComponent->FindAbilitySpecFromClass(Ability))
			{
				AbilitySystemComponent->GiveAbility(FGameplayAbilitySpec(Ability, 1, INDEX_NONE, this));
			}
		}
	}

	Super::BeginPlay();
}

void ABaseCharacter::NotifyControllerChanged()
{
	if (AbilitySystemComponent->HasBeenInitialized())
	{
		// Owner and Avatar stay on this character. Refresh the controller that GAS caches.
		AbilitySystemComponent->RefreshAbilityActorInfo();
	}

	Super::NotifyControllerChanged();
}
