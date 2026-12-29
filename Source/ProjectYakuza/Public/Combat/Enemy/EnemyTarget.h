#pragma once

#include "CoreMinimal.h"
#include "Mass/EntityHandle.h"

class AEnemyCharacter;

// Actor는 약한 참조로, Mass는 월드와 일련번호가 포함된 핸들로 식별한다. 사용 직전에 생존 여부를 확인한다.
struct FEnemyTarget
{
	TWeakObjectPtr<AEnemyCharacter> Actor;
	TWeakObjectPtr<UWorld> World;
	FMassEntityHandle Entity;

	bool IsSet() const { return Actor.IsValid() || (World.IsValid() && Entity.IsSet()); }
	bool operator==(const FEnemyTarget&) const = default;
};
