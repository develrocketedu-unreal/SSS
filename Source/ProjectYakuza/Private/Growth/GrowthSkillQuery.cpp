#include "Growth/GrowthComponent.h"

FGameplayAbilitySpecHandle UGrowthComponent::GetEquippedSkillHandle(int32 Index, int32& OutRank) const
{
	// 액티브 슬롯이 없는 기준 브랜치에서도 빌드한다. 통합 후에는 기존 슬롯과 지급 핸들만 읽는다.
	OutRank = 0;
	return [&OutRank]<typename T>(const T& Growth, int32 Slot) -> FGameplayAbilitySpecHandle
	{
		if constexpr (requires { Growth.GetActiveSlot(Slot); Growth.GrantedAbilities; })
		{
			const FName Id = Growth.GetActiveSlot(Slot);
			if (!Id.IsNone())
			{
				OutRank = Growth.GetAugmentRank(Id);
				return Growth.GrantedAbilities.FindRef(Id);
			}
		}
		return FGameplayAbilitySpecHandle();
	}(*this, Index);
}
