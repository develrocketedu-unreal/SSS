#include "Combat/Wave/StageWaveData.h"

#include "Character/EnemyCharacter.h"
#include "Combat/Enemy/EnemySpawner.h"

#include "Growth/XPOrb.h"
#include "Engine/SkeletalMesh.h"
#include "Animation/AnimSequenceTransformProviderData.h"
#include "Animation/AnimSequence.h"
#include "Animation/BlendSpace.h"

int32 FMassEnemyDefinition::FindAttackSequence() const
{
	if (!AttackAnimation || !MovementProvider || MovementProvider->GetNumLayers() <= AttackLayer)
	{
		return INDEX_NONE;
	}
	return MovementProvider->GetSequences().IndexOfByPredicate([this](const auto& Entry)
	{
		return Entry.Sequence == AttackAnimation;
	});
}

bool FMassEnemyDefinition::IsConfigured() const
{
	if (AttackAnimation && (FindAttackSequence() == INDEX_NONE || AttackAnimation->GetPlayLength() <= 0.f
		|| !FMath::IsFinite(AttackBlendTime) || AttackBlendTime < 0.f))
	{
		return false;
	}
	// 인스턴스 메시와 재생 데이터가 맞아야 기본 시퀀스와 이동 레이어를 함께 사용할 수 있다.
	if (MovementProvider && (MovementProvider->GetSkinnedAsset() != Mesh.Get()
		|| !FMath::IsWithinInclusive(AnimationMinScreenSize, -1.f, 1.f)
		|| MovementProvider->GetNumLayers() < 2
		|| MovementProvider->GetSequences().IsEmpty() || !MovementProvider->GetSequences()[0].Sequence
		|| MovementProvider->GetBlendSpaces().IsEmpty() || !MovementProvider->GetBlendSpaces()[0].BlendSpace))
	{
		return false;
	}
	return IsValid(Mesh) && MeshOffset.IsValid()
		&& FMath::IsFinite(MaxHealth) && MaxHealth > 0
		&& FMath::IsFinite(AttackPower) && AttackPower >= 0
		&& FMath::IsFinite(AttackRange) && AttackRange >= 0
		&& FMath::IsFinite(AttackInterval) && AttackInterval >= 0.01f
		&& (!bCanAttack || AttackRange >= AcceptanceRadius)
		&& FMath::IsFinite(Speed) && Speed > 0
		&& FMath::IsFinite(AcceptanceRadius) && AcceptanceRadius >= 0
		&& FMath::IsFinite(Radius) && Radius > 0
		&& FMath::IsFinite(HalfHeight) && HalfHeight >= Radius
		&& FMath::IsWithinInclusive(WalkableFloorZ, 0.f, 1.f)
		&& (OrbClass ? XP > 0 && !OrbClass->HasAnyClassFlags(CLASS_Abstract) : XP == 0);
}

int32 FWaveDefinition::SelectEntry(double Roll) const
{
	double Total = 0.0;
	for (const FEnemySpawnEntry& Entry : EnemyEntries)
	{
		Total += Entry.SpawnWeight;
	}

	// 난수를 전체 가중치 범위로 환산한 뒤 각 항목의 구간을 차례로 뺀다.
	double Remaining = Roll * Total;
	int32 Last = INDEX_NONE;
	for (int32 Index = 0; Index < EnemyEntries.Num(); ++Index)
	{
		const float Weight = EnemyEntries[Index].SpawnWeight;
		if (Weight > 0.f)
		{
			Last = Index;
			if (Remaining < Weight)
			{
				return Index;
			}
			Remaining -= Weight;
		}
	}
	return Last;
}

FEnemyStatScaling UStageWaveData::GetSpawnScaling(int32 WaveIndex, double Elapsed) const
{
	const FWaveDefinition& Current = Waves[WaveIndex];
	if (!Waves.IsValidIndex(WaveIndex + 1))
	{
		return Current.StatScaling;
	}

	const FWaveDefinition& Next = Waves[WaveIndex + 1];
	const double Alpha = FMath::Clamp((Elapsed - Current.StartTime) / (Next.StartTime - Current.StartTime), 0., 1.);
	FEnemyStatScaling Result;
	Result.HealthMultiplier = FMath::LerpStable(Current.StatScaling.HealthMultiplier, Next.StatScaling.HealthMultiplier, Alpha);
	Result.AttackPowerMultiplier = FMath::LerpStable(Current.StatScaling.AttackPowerMultiplier, Next.StatScaling.AttackPowerMultiplier, Alpha);
	return Result;
}

FString UStageWaveData::GetValidationError() const
{
	if (!FMath::IsFinite(StageDuration) || StageDuration <= 0.f || Waves.IsEmpty())
	{
		return TEXT("StageDuration must be positive and Waves must contain at least one wave");
	}
	for (int32 Index = 0; Index < Waves.Num(); ++Index)
	{
		const FWaveDefinition& Wave = Waves[Index];
		if (!FMath::IsFinite(Wave.StartTime) || Wave.StartTime >= StageDuration
			|| (Index == 0 ? Wave.StartTime != 0.f : Wave.StartTime <= Waves[Index - 1].StartTime))
		{
			return FString::Printf(TEXT("Waves[%d] invalid StartTime"), Index);
		}
		if (!Wave.StatScaling.IsValid())
		{
			return FString::Printf(TEXT("Waves[%d] requires finite HealthMultiplier > 0 and AttackPowerMultiplier >= 0"), Index);
		}
		if (!FMath::IsFinite(Wave.SpawnRate) || Wave.SpawnRate < 0.f
			|| !FMath::IsWithinInclusive(Wave.MaxAliveEnemies, 0, AEnemySpawner::HardMaxAliveEnemies))
		{
			return FString::Printf(TEXT("Waves[%d] invalid SpawnRate or MaxAliveEnemies"), Index);
		}
		// 일반 적 스폰이 꺼진 구간은 후보가 없어도 허용한다.
		bool bHasCandidate = false;
		for (int32 EntryIndex = 0; EntryIndex < Wave.EnemyEntries.Num(); ++EntryIndex)
		{
			const FEnemySpawnEntry& Entry = Wave.EnemyEntries[EntryIndex];
			if (!FMath::IsFinite(Entry.SpawnWeight) || Entry.SpawnWeight < 0.f
				|| (Entry.SpawnWeight > 0.f && (Entry.bUseMass ? !Entry.MassEnemy.IsConfigured()
					: !IsValid(Entry.EnemyClass.Get()) || Entry.EnemyClass->HasAnyClassFlags(CLASS_Abstract))))
			{
				return FString::Printf(TEXT("Waves[%d].EnemyEntries[%d] invalid SpawnWeight or enemy definition"), Index, EntryIndex);
			}
			bHasCandidate |= Entry.SpawnWeight > 0.f;
		}
		if (Wave.MaxAliveEnemies > 0 && Wave.SpawnRate > 0.f && !bHasCandidate)
		{
			return FString::Printf(TEXT("Waves[%d] missing positive weight enemy"), Index);
		}
	}
	if (BossEvents.Num() >= AEnemySpawner::HardMaxAliveEnemies)
	{
		return TEXT("Too many BossEvents");
	}
	for (int32 Index = 0; Index < BossEvents.Num(); ++Index)
	{
		const FBossSpawnEvent& Event = BossEvents[Index];
		if (!FMath::IsFinite(Event.SpawnTime) || Event.SpawnTime < 0.f
			|| (Index > 0 && Event.SpawnTime <= BossEvents[Index - 1].SpawnTime)
			|| (Event.bIsFinalBoss ? Event.SpawnTime != StageDuration || Index != BossEvents.Num() - 1
				: Event.SpawnTime >= StageDuration)
			|| !IsValid(Event.BossClass.Get()) || Event.BossClass->HasAnyClassFlags(CLASS_Abstract))
		{
			return FString::Printf(TEXT("BossEvents[%d] invalid SpawnTime, final flag or BossClass"), Index);
		}
	}
	return {};
}
