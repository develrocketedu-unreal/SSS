// Fill out your copyright notice in the Description page of Project Settings.


#include "AbilitySystem/AugmentTags.h"


namespace AugmentTags
{
	//공격속도 증강 GameplayEffect에 적용 배율 등록
	UE_DEFINE_GAMEPLAY_TAG_COMMENT
	(AttackSpeedMultiplier,"SetByCaller.Augment.AttackSpeedMultiplier","Attack speed multiplier for augments. 1.2 means a 20% increase");
	
	
}
