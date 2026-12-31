#pragma once

#include "CoreMinimal.h"
#include "MassEntityQuery.h"
#include "MassProcessor.h"
#include "EnemyAttackProcessor.generated.h"

struct FEnemySimulationFragment;

namespace EnemyAttack
{
	// true는 이번 프레임에 실제 피해 요청을 보낼 수 있다는 뜻이다.
	bool TryAttack(FEnemySimulationFragment& Enemy, float DeltaTime, const FVector& Target,
		float Radius, float HalfHeight, TFunctionRef<bool()> HasLineOfSight, bool bHasTarget = true);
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
