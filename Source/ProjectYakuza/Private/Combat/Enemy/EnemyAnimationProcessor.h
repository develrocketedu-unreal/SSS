#pragma once

#include "CoreMinimal.h"
#include "MassEntityQuery.h"
#include "MassProcessor.h"
#include "EnemyAnimationProcessor.generated.h"

UCLASS()
class UEnemyAnimationProcessor : public UMassProcessor
{
	GENERATED_BODY()
public:
	UEnemyAnimationProcessor();
private:
	virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager) override;
	virtual void Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context) override;
	FMassEntityQuery Query;
};
