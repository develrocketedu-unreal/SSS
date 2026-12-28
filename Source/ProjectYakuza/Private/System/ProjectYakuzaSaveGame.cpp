#include "System/ProjectYakuzaSaveGame.h"

#include "Serialization/Archive.h"

void UProjectYakuzaSaveGame::Serialize(FArchive& Ar)
{
	Super::Serialize(Ar);

	if (Ar.IsLoading() && Ar.IsPersistent())
	{
		// The slot loader can return an object even after a read error in its properties.
		bDeserializedSuccessfully = !Ar.IsError();
	}
}
