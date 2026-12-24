// Fill out your copyright notice in the Description page of Project Settings.


#include "Growth/GrowthTypes.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"

EDataValidationResult FLevelData::IsDataValid(FDataValidationContext& Context) const
{
	if (RequiredXP <= 0)
	{
		Context.AddError(FText::FromString(TEXT("RequiredXP must be greater than zero.")));
		return EDataValidationResult::Invalid;
	}
	
	return EDataValidationResult::Valid;
}

#endif
