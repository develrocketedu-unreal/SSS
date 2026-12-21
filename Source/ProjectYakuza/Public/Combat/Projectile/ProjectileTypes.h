#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"

class AActor;
class UGameplayEffect;

/**
 * 투사체 발사 요청에 필요한 초기 데이터.
 */
struct FProjectileSpawnParams
{
	AActor* SourceActor = nullptr;

	FVector Position = FVector::ZeroVector;
	FVector Direction = FVector::ZeroVector;

	float Speed = 0.0f;
	float LifeTime = 0.0f;
	float CollisionRadius = 0.0f;
	
	float Damage = 0.0f;
	
	TSubclassOf<UGameplayEffect> DamageEffectClass;
};

/**
 * 활성 투사체의 런타임 상태.
 */
struct FProjectileData
{
	FVector Position = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;

	float RemainingLifeTime = 0.0f;
	float CollisionRadius = 0.0f;
	
	float Damage = 0.0f;

	TWeakObjectPtr<AActor> SourceActor;
	
	TWeakObjectPtr<UClass> DamageEffectClass;
};