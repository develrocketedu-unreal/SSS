#pragma once

#include "NativeGameplayTags.h"

namespace ProjectGameplayTags
{
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dead);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Stunned);

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Effect_Damage);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Effect_Heal);

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Damage);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Data_Heal);

	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Test_SelfDamage);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Test_Heal);
	UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_Test_SelfDamage);
}
