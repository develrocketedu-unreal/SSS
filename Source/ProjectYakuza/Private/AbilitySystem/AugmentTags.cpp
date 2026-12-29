// Fill out your copyright notice in the Description page of Project Settings.


#include "AbilitySystem/AugmentTags.h"


namespace AugmentTags
{
	//공격속도 증강 GameplayEffect에 적용 배율 등록
	UE_DEFINE_GAMEPLAY_TAG_COMMENT
	(AttackSpeedMultiplier,"SetByCaller.Augment.AttackSpeedMultiplier","Attack speed multiplier for augments. 1.2 means a 20% increase");

	// 최대 체력 증가 증강의 추가 체력량.
	// GameplayEffect의 Add 연산에 사용한다.
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(MaxHealthBonus,"SetByCaller.Augment.MaxHealthBonus","Additional maximum health granted by an augment.");

	// 체력 재생 증강의 주기당 회복량.
	// 주기 실행 GameplayEffect의 Add 연산에 사용한다.
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(HealthRegen,"SetByCaller.Augment.HealthRegen","Health restored per periodic augment execution.");

	// 즉시 회복형 보상에 전달할 최종 체력 회복량.
	// GameplayEffect의 Health 속성 Add 연산에 사용한다.
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(HealAmount,"SetByCaller.Augment.HealAmount","Final health recovery amount granted by an instant augment.");
}
