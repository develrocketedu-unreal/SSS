#include "AbilitySystem/ProjectGameplayTags.h"

namespace ProjectGameplayTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Dead, "State.Dead", "Character is dead.");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Stunned, "State.Stunned", "Character is stunned.");
	UE_DEFINE_GAMEPLAY_TAG(State_Dodging, "State.Dodging");
	UE_DEFINE_GAMEPLAY_TAG(State_Invulnerable, "State.Invulnerable");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Dodge, "Ability.Dodge");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Dodge, "Cooldown.Dodge");

	UE_DEFINE_GAMEPLAY_TAG(Effect_Damage, "Effect.Damage");
	UE_DEFINE_GAMEPLAY_TAG(Effect_Heal, "Effect.Heal");

	UE_DEFINE_GAMEPLAY_TAG(Data_Damage, "Data.Damage");
	UE_DEFINE_GAMEPLAY_TAG(Data_Heal, "Data.Heal");
	UE_DEFINE_GAMEPLAY_TAG(Data_Cooldown, "Data.Cooldown");

	UE_DEFINE_GAMEPLAY_TAG(Ability_Test_SelfDamage, "Ability.Test.SelfDamage");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Test_Heal, "Ability.Test.Heal");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_Test_SelfDamage, "Cooldown.Test.SelfDamage");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Attack_BasicFire, "Ability.Attack.BasicFire");

	UE_DEFINE_GAMEPLAY_TAG(Upgrade_Lobby_AttackSpeed, "Upgrade.Lobby.AttackSpeed");
	UE_DEFINE_GAMEPLAY_TAG(Upgrade_Lobby_MaxHealth, "Upgrade.Lobby.MaxHealth");
}
