#pragma once

#include "NativeGameplayTags.h"

namespace ProjectGameplayTags
{
	// Character State
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dead);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Stunned);
	
	// Effects
	// Test Effects
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Effect_Damage);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Effect_Heal);

	// Data
	// Test Data
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Heal);

	// Abilities
	// Test Abilities
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Test_SelfDamage);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Test_Heal);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Test_SelfDamage);
	// Basic Abilities
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Attack_BasicFire);

	// Persistent lobby upgrade identifiers
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Upgrade_Lobby_AttackSpeed);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Upgrade_Lobby_MaxHealth);
}
