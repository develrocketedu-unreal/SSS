// Fill out your copyright notice in the Description page of Project Settings.


#include "Growth/GrowthTypes.h"

#if WITH_EDITOR
#include "Misc/DataValidation.h"
#include "Character/EnemyCharacter.h"

EDataValidationResult FLevelData::IsDataValid(FDataValidationContext& Context) const
{
	if (RequiredXP <= 0)
	{
		Context.AddError(FText::FromString(TEXT("RequiredXP must be greater than zero.")));
		return EDataValidationResult::Invalid;
	}

	return EDataValidationResult::Valid;
}

EDataValidationResult FXPDropData::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = EDataValidationResult::Valid;

	// 경험치 지급 대상 몬스터 클래스가 설정되어 있는지 확인한다.
	if (EnemyClass.IsNull())
	{
		Context.AddError(FText::FromString(TEXT("EnemyClass must be assigned.")));

		Result = EDataValidationResult::Invalid;
	}
	else
	{
		// 에디터 데이터 검증 과정에서 실제 클래스 참조를 확인한다.
		// CSV 경로 오타 및 삭제된 에셋 참조를 검출한다.
		UClass* LoadedClass = EnemyClass.LoadSynchronous();

		if (!IsValid(LoadedClass))
		{
			Context.AddError(FText::FromString(TEXT("EnemyClass could not be loaded.")));

			Result = EDataValidationResult::Invalid;
		}
		else if (!LoadedClass->IsChildOf(AEnemyCharacter::StaticClass()))
		{
			// 몬스터 클래스 이외의 잘못된 참조를 차단한다.
			Context.AddError(FText::FromString(TEXT("EnemyClass must inherit from EnemyCharacter.")));

			Result = EDataValidationResult::Invalid;
		}
		else if (LoadedClass->HasAnyClassFlags(CLASS_Abstract))
		{
			// 실제 몬스터로 생성할 수 없는 추상 클래스 등록을 차단한다.
			Context.AddError(FText::FromString(TEXT("EnemyClass must not be abstract.")));

			Result = EDataValidationResult::Invalid;
		}
	}

	// 경험치 지급량은 반드시 1 이상이어야 한다.
	if (XPAmount <= 0)
	{
		Context.AddError(FText::FromString(TEXT("XPAmount must be greater than zero.")));

		Result = EDataValidationResult::Invalid;
	}

	return Result;
}
#endif
