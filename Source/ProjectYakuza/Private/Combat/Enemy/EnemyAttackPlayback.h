#pragma once

#include "CoreMinimal.h"

// 표시와 판정이 공격 프로세서에서 확정한 경과 시간을 공유한다.
struct FEnemyAttackPlayback
{
	int32 SequenceIndex = INDEX_NONE;
	float Length = 0.f;
	float BlendTime = 0.f;

	bool Sample(float Elapsed, float Duration, float& Position, float& Weight) const
	{
		if (SequenceIndex == INDEX_NONE || Duration <= 0.f || Elapsed < 0.f || Elapsed >= Duration)
		{
			return false;
		}
		Position = Length * (Elapsed / Duration);
		const float Fade = FMath::Min(BlendTime, Duration * 0.5f);
		Weight = Fade > 0.f ? FMath::SmoothStep(0.f, Fade, FMath::Min(Elapsed, Duration - Elapsed)) : 1.f;
		return true;
	}
};
