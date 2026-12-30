#include "Lobby/LobbyPermanentUpgrades.h"

#include "AbilitySystem/Attribute/BaseAttributeSet.h"
#include "AbilitySystem/ProjectGameplayTags.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AbilitySystemComponent.h"
#include "Engine/GameInstance.h"
#include "GameFramework/Pawn.h"
#include "Lobby/LobbyShopService.h"
#include "Lobby/LobbyUpgradeDataAsset.h"
#include "Misc/Optional.h"
#include "ProjectYakuza.h"
#include "System/ProjectYakuzaProfileSubsystem.h"

namespace
{
	TOptional<float> CalculateUpgradedBase(const ULobbyUpgradeDataAsset& Catalog, const FGameplayTag& Tag,
		int32 Level, float BaseValue)
	{
		if (Level == 0)
		{
			return BaseValue;
		}

		const FLobbyUpgradeRow* const Row = FLobbyShopService::FindUniqueUpgrade(Catalog, Tag);
		if (!Row || Level < 1 || !Row->Levels.IsValidIndex(Level - 1))
		{
			UE_LOG(LogProjectYakuza, Warning, TEXT("No lobby upgrade bonus for '%s' at level %d."), *Tag.ToString(), Level);
			return {};
		}

		const float Bonus = Row->Levels[Level - 1].Bonus;
		const bool bPercentOfBase = Row->ModifierType == ELobbyUpgradeModifierType::PercentOfBase;
		const float Value = BaseValue + (bPercentOfBase ? BaseValue * Bonus : Bonus);
		if ((!bPercentOfBase && Row->ModifierType != ELobbyUpgradeModifierType::Flat)
			|| !FMath::IsFinite(Bonus) || Bonus < 0.f || !FMath::IsFinite(Value))
		{
			UE_LOG(LogProjectYakuza, Warning, TEXT("Invalid lobby upgrade bonus for '%s' at level %d."), *Tag.ToString(), Level);
			return {};
		}
		return Value;
	}

	void SetUpgradedHealth(UAbilitySystemComponent& ASC, float NewMaxHealth)
	{
		const FGameplayAttribute MaxHealth = UBaseAttributeSet::GetMaxHealthAttribute();
		const FGameplayAttribute Health = UBaseAttributeSet::GetHealthAttribute();
		const float InitialHealth = ASC.GetNumericAttributeBase(Health);
		const float InitialMaxHealth = ASC.GetNumericAttribute(MaxHealth);
		ASC.SetNumericAttributeBase(MaxHealth, NewMaxHealth);
		const float AddedMaxHealth = ASC.GetNumericAttribute(MaxHealth) - InitialMaxHealth;
		if (InitialHealth > 0.f && AddedMaxHealth > 0.f)
		{
			// 최대 체력과 현재 체력의 기존 차이를 유지한다.
			ASC.SetNumericAttributeBase(Health, InitialHealth + AddedMaxHealth);
		}
	}
}

LobbyPermanentUpgrades::EApplyResult LobbyPermanentUpgrades::ApplyToPlayer(APawn& Player)
{
	if (!Player.HasAuthority())
	{
		return EApplyResult::NoAuthority;
	}

	const UProjectYakuzaProfileSubsystem* const Profile =
		UGameInstance::GetSubsystem<UProjectYakuzaProfileSubsystem>(Player.GetGameInstance());
	const FGameplayTag SpeedTag = ProjectGameplayTags::Upgrade_Lobby_AttackSpeed;
	const FGameplayTag HealthTag = ProjectGameplayTags::Upgrade_Lobby_MaxHealth;
	int32 SpeedLevel = 0;
	int32 HealthLevel = 0;
	if (!Profile || !Profile->TryGetPermanentUpgradeLevel(SpeedTag, SpeedLevel)
		|| !Profile->TryGetPermanentUpgradeLevel(HealthTag, HealthLevel))
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Could not read permanent upgrade levels from the lobby profile."));
		return EApplyResult::DataUnavailable;
	}
	if (SpeedLevel == 0 && HealthLevel == 0)
	{
		return EApplyResult::NoUpgrades;
	}

	UAbilitySystemComponent* const ASC = UAbilitySystemBlueprintLibrary::GetAbilitySystemComponent(&Player);
	if (!Player.HasActorBegunPlay() || !IsValid(ASC) || !ASC->HasBeenInitialized() || ASC->GetAvatarActor() != &Player)
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Player '%s' was not ready for lobby upgrades."), *Player.GetName());
		return EApplyResult::PlayerNotReady;
	}
	if (!ASC->GetSet<UBaseAttributeSet>())
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Player '%s' has no BaseAttributeSet for lobby upgrades."), *Player.GetName());
		return EApplyResult::PlayerNotReady;
	}

	const ULobbyUpgradeDataAsset* const Catalog = FLobbyShopService::GetCatalog();
	if (!Catalog)
	{
		UE_LOG(LogProjectYakuza, Warning, TEXT("Could not load the lobby upgrade catalog."));
		return EApplyResult::DataUnavailable;
	}

	const FGameplayAttribute AttackSpeed = UBaseAttributeSet::GetAttackSpeedAttribute();
	const FGameplayAttribute MaxHealth = UBaseAttributeSet::GetMaxHealthAttribute();
	const TOptional<float> NewSpeed = CalculateUpgradedBase(*Catalog, SpeedTag, SpeedLevel, ASC->GetNumericAttributeBase(AttackSpeed));
	const TOptional<float> NewMaxHealth = CalculateUpgradedBase(*Catalog, HealthTag, HealthLevel, ASC->GetNumericAttributeBase(MaxHealth));
	if (!NewSpeed.IsSet() || !NewMaxHealth.IsSet())
	{
		return EApplyResult::DataUnavailable;
	}

	// 보유한 강화 수치를 모두 검증한 뒤 능력치를 바꾼다.
	if (SpeedLevel > 0)
	{
		ASC->SetNumericAttributeBase(AttackSpeed, NewSpeed.GetValue());
	}
	if (HealthLevel > 0)
	{
		SetUpgradedHealth(*ASC, NewMaxHealth.GetValue());
	}
	return EApplyResult::Applied;
}
