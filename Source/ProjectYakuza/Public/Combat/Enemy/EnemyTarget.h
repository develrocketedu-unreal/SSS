#pragma once

#include "CoreMinimal.h"
#include "Mass/EntityHandle.h"

class AEnemyCharacter;

// Entity indices are local to a world. Never resolve an index without its serial.
struct FEnemyTarget
{
	TWeakObjectPtr<AEnemyCharacter> Actor;
	TWeakObjectPtr<UWorld> World;
	FMassEntityHandle Entity;

	bool IsSet() const { return Actor.IsValid() || (World.IsValid() && Entity.IsSet()); }
	bool operator==(const FEnemyTarget&) const = default;
};
