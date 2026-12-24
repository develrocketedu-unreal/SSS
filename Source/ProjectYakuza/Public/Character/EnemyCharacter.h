#pragma once

#include "CoreMinimal.h"
#include "BaseCharacter.h"
#include "EnemyCharacter.generated.h"

struct FOnAttributeChangeData;

UCLASS(Abstract, Blueprintable)
class PROJECTYAKUZA_API AEnemyCharacter : public ABaseCharacter
{
	GENERATED_BODY()

public:
	AEnemyCharacter();
	
	UFUNCTION(BlueprintPure, Category = "Enemy")
	bool IsDead() const;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void HandleDeath();
	
	//사망 확정 이후 추가 처리용 블루프린트 이벤트.
	UFUNCTION(BlueprintImplementableEvent, Category = "Enemy")
	void OnDeath();

private:
	void OnHealthChanged(const FOnAttributeChangeData& ChangeData);

	FDelegateHandle HealthChangedHandle;

	bool bDeathHandled = false;
};
