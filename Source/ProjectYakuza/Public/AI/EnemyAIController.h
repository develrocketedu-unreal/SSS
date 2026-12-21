#pragma once

#include "CoreMinimal.h"
#include "AIController.h"
#include "TimerManager.h"
#include "EnemyAIController.generated.h"

UCLASS(Blueprintable)
class PROJECTYAKUZA_API AEnemyAIController : public AAIController
{
	GENERATED_BODY()

public:
	void StopChasing();

protected:
	virtual void OnPossess(APawn* InPawn) override;
	virtual void OnUnPossess() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	
private:
	void RefreshChase();

	UPROPERTY(EditDefaultsOnly, Category = "AI|Chase", meta = (ClampMin = "0.0"))
	float AcceptanceRadius = 30.0f;

	UPROPERTY(EditDefaultsOnly, Category = "AI|Chase", meta = (ClampMin = "0.1"))
	float ChaseRefreshInterval = 0.35f;

	FTimerHandle ChaseTimerHandle;
	TWeakObjectPtr<APawn> ChaseTarget;
};
