#pragma once

#include "CoreMinimal.h"
#include "BaseCharacter.h"
#include "Combat/Wave/EnemyStatScaling.h"
#include "EnemyCharacter.generated.h"

struct FOnAttributeChangeData;
class AEnemyCharacter;
DECLARE_EVENT_OneParam(AEnemyCharacter, FOnEnemyDeath, AEnemyCharacter*);

UCLASS(Abstract, Blueprintable)
class PROJECTYAKUZA_API AEnemyCharacter : public ABaseCharacter
{
	GENERATED_BODY()

public:
	AEnemyCharacter();
	
	UFUNCTION(BlueprintPure, Category = "Enemy")
	bool IsDead() const;

	bool CanApplySpawnScaling(const FEnemyStatScaling& Scaling) const;

	// 보스 처치 판정 등 C++ 구독자에게 사망 확정을 알린다.
	FOnEnemyDeath& OnEnemyDeath() { return EnemyDeath; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void HandleDeath();

	//사망 확정 이후 추가 처리용 블루프린트 이벤트.
	UFUNCTION(BlueprintImplementableEvent, Category = "Enemy")
	void OnDeath();

private:
	friend class AEnemySpawner;

	// 적 종류별 기본값. 전투 중 공격력은 ASC의 AttackPower를 조회한다.
	UPROPERTY(EditDefaultsOnly, Category="Enemy|Stats", meta=(ClampMin="0"))
	float BaseAttackPower = 10.f;

	FEnemyStatScaling SpawnScaling;

	void OnHealthChanged(const FOnAttributeChangeData& ChangeData);

	FDelegateHandle HealthChangedHandle;
	FOnEnemyDeath EnemyDeath;

	bool bDeathHandled = false;
};
