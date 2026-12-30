#include "Combat/Enemy/MassEnemyData.h"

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
		&& FMath::IsWithinInclusive(AttackHitTimeRatio, 0.f, 1.f)
		&& FMath::IsWithinInclusive(AttackHalfAngle, 0.f, 180.f)
		&& FMath::IsFinite(UnanimatedAttackDuration) && UnanimatedAttackDuration >= 0.f
		&& (!bCanAttack || AttackRange >= AcceptanceRadius)
		&& FMath::IsFinite(Speed) && Speed > 0
		&& FMath::IsFinite(AcceptanceRadius) && AcceptanceRadius >= 0
		&& FMath::IsFinite(Radius) && Radius > 0
		&& FMath::IsFinite(HalfHeight) && HalfHeight >= Radius
		&& FMath::IsWithinInclusive(WalkableFloorZ, 0.f, 1.f)
		&& (OrbClass ? XP > 0 && !OrbClass->HasAnyClassFlags(CLASS_Abstract) : XP == 0);
}
