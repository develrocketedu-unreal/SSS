#pragma once

#include "CoreMinimal.h"
#include "MassEntityQuery.h"
#include "MassProcessor.h"
#include "EnemyAttackProcessor.generated.h"

struct FEnemySimulationFragment;

namespace EnemyAttack
{
	bool TryAttack(FEnemySimulationFragment& Enemy, float DeltaTime, const FVector& Target,
		float Radius, float HalfHeight, TFunctionRef<bool()> TryQueue);
}

UCLASS()
class UEnemyAttackProcessor : public UMassProcessor
{
	GENERATED_BODY()
public:
	UEnemyAttackProcessor();
private:
	virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager) override;
	virtual void Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context) override;
	FMassEntityQuery Query;
};
