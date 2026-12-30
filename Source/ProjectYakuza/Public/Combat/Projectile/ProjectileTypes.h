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

	// 최초 피격 이후 추가로 관통할 수 있는 적의 수.
	// 기본값이 0이면 기존처럼 첫 번째 피격에서 소멸한다.
	int32 PierceCount = 0;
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

	// 현재 투사체에 남아 있는 관통 횟수.
	// 유효한 대상을 관통할 때마다 1씩 감소한다.
	int32 RemainingPierceCount = 0;
};