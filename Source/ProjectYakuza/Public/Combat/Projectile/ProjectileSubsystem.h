#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Combat/Projectile/ProjectileTypes.h"
#include "ProjectileSubsystem.generated.h"

struct FHitResult;

UCLASS()
class PROJECTYAKUZA_API UProjectileSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;

	virtual TStatId GetStatId() const override;

	bool SpawnProjectile(const FProjectileSpawnParams& Params);

	int32 GetActiveProjectileCount() const { return ActiveProjectiles.Num(); }

protected:
	virtual bool DoesSupportWorldType(EWorldType::Type WorldType) const override;

private:
	void ApplyProjectileDamage(const FProjectileData& Projectile, const FHitResult& HitResult);

	TArray<FProjectileData> ActiveProjectiles;
};