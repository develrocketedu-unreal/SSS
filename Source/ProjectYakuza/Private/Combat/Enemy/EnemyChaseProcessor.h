#pragma once

#include "CoreMinimal.h"
#include "MassEntityQuery.h"
#include "MassProcessor.h"
#include "EnemyChaseProcessor.generated.h"

UCLASS()
class UEnemyChaseProcessor : public UMassProcessor
{
	GENERATED_BODY()
public:
	UEnemyChaseProcessor();
private:
	virtual void ConfigureQueries(const TSharedRef<FMassEntityManager>& EntityManager) override;
	virtual void Execute(FMassEntityManager& EntityManager, FMassExecutionContext& Context) override;
	FMassEntityQuery Query;
};
