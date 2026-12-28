#pragma once

#include "Combat/Enemy/EnemySpawner.h"
#include "Combat/Wave/StageWaveData.h"

namespace WaveSpawn
{
	inline int32 NormalCap(const FWaveDefinition& Wave, int32 ReservedSlots)
	{
		// 일반 적이 가득 차도 보스를 생성할 수 있도록 스테이지 전체 보스 수만큼 자리를 비운다.
		return FMath::Min(Wave.MaxAliveEnemies, AEnemySpawner::HardMaxAliveEnemies - ReservedSlots);
	}

	inline double Accumulate(const FWaveDefinition& Wave, double Budget, double Limit, double Elapsed, double Delta)
	{
		// 웨이브 전환 직후에는 새 웨이브에서 지난 시간만 예산에 반영한다.
		const double WaveDelta = FMath::Min(Delta, Elapsed - Wave.StartTime);
		return FMath::Min(Limit, Budget + Wave.SpawnRate * WaveDelta);
	}
}
