#pragma once

#include "CoreMinimal.h"

// 게임플레이의 쿨다운과 독립적인 표시용 시간이다. 짧은 공격 간격에서는 클립을 압축한다.
struct FEnemyAttackPlayback
{
	int32 SequenceIndex = INDEX_NONE;
	float Length = 0.f;
	float Duration = 0.f;
	float BlendTime = 0.f;
	float Elapsed = -1.f;
	float FacingYaw = 0.f;

	void Start()
	{
		if (SequenceIndex != INDEX_NONE && Duration > 0.f)
		{
			Elapsed = 0.f;
		}
	}

	bool Sample(float DeltaTime, float& Position, float& Weight)
	{
		if (Elapsed < 0.f || Elapsed >= Duration)
		{
			Elapsed = -1.f;
			return false;
		}
		Position = Length * (Elapsed / Duration);
		const float Fade = FMath::Min(BlendTime, Duration * 0.5f);
		Weight = Fade > 0.f ? FMath::SmoothStep(0.f, Fade, FMath::Min(Elapsed, Duration - Elapsed)) : 1.f;
		Elapsed += DeltaTime;
		return true;
	}
};
